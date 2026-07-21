/*
 * Copyright (c) 2011-2015 BlackBerry Limited.
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 */

#include "applicationui.hpp"

#include <bb/cascades/AbstractPane>
#include <bb/cascades/Application>
#include <bb/platform/Notification>
#include <bb/system/Clipboard>
#include <bb/system/InvokeManager>
#include <bb/system/InvokeRequest>

#include <bb/cascades/ArrayDataModel>
#include <bb/cascades/LocaleHandler>
#include <bb/cascades/QmlDocument>
#include <bb/pim/contacts/Contact>
#include <bb/pim/contacts/ContactAttribute>
#include <bb/pim/contacts/ContactListFilters>
#include <bb/pim/contacts/ContactService>

#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QCryptographicHash>
#include <QList>
#include <QMap>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QProcess>
#include <QRect>
#include <QSettings>
#include <QStringList>
#include <QTextStream>
#include <QThread>
#include <QTime>
#include <QTimer>
#include <QUrl>
#include <QVariant>
#include <QVariantMap>

#include <QtDeclarative/QDeclarativeError>
#include <openssl/hmac.h>
#include <openssl/evp.h>

#include <QtGui/QImage>
#include <QtGui/QDesktopServices>
#include <QtGui/QPainter>
#include <QtGui/QPainterPath>

#include <signal.h>
#include <unistd.h>

#include "app_internal.hpp"

using namespace bb::cascades;

namespace {
const char *kAppPidFilePath = "/accounts/1000/shared/misc/TGXBB10/tgxbb10_app.pid";

const char *kWrapperPidFilePath = "/accounts/1000/shared/misc/TGXBB10/tdlib_wrapper.pid";

const char *kContactSyncPreferencePath = "/accounts/1000/shared/misc/TGXBB10/contact_sync.pref";

const int kBackendPollIdleMs = 1500;

const int kBackendPollBackgroundMs = 5000;

const int kBackendPollIdleThreshold = 10;

void appendMenuItem(ArrayDataModel *model, const char *title, const char *subtitle,
        const char *icon, const char *action)
{
    QVariantMap row;
    row.insert(QString::fromLatin1("title"), QString::fromUtf8(title));
    row.insert(QString::fromLatin1("subtitle"), QString::fromUtf8(subtitle));
    row.insert(QString::fromLatin1("icon"), QString::fromLatin1(icon));
    row.insert(QString::fromLatin1("action"), QString::fromLatin1(action));
    model->append(row);
}

QString readContactSyncPreference()
{
    QFile file(QString::fromLatin1(kContactSyncPreferencePath));
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return QString::fromLatin1("unset");
    }

    const QString value = QString::fromLocal8Bit(file.readAll()).trimmed().toLower();
    if (value == QString::fromLatin1("allow") || value == QString::fromLatin1("deny")) {
        return value;
    }
    return QString::fromLatin1("unset");
}

void writeContactSyncPreference(const QString &preference)
{
    const QString normalized = preference.trimmed().toLower();
    if (normalized != QString::fromLatin1("allow") && normalized != QString::fromLatin1("deny")) {
        return;
    }

    ensureLogDir();
    QFile file(QString::fromLatin1(kContactSyncPreferencePath));
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        appendLog(QString("contact sync preference write failed: %1").arg(file.errorString()));
        return;
    }

    QTextStream stream(&file);
    stream << normalized << "\n";
    stream.flush();
    file.flush();
    appendLog(QString("contact sync preference saved: %1").arg(normalized));
}

qint64 readPidFromFile(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return 0;
    }
    bool ok = false;
    const qint64 pid = QString::fromLatin1(file.readAll()).trimmed().toLongLong(&ok);
    return ok && pid > 1 ? pid : 0;
}

void writePidToFile(const QString &path, qint64 pid)
{
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        return;
    }
    QTextStream stream(&file);
    stream << pid << "\n";
    stream.flush();
}

QString processExecutablePath(qint64 pid)
{
    QFile file(QString::fromLatin1("/proc/%1/exefile").arg(pid));
    if (!file.open(QIODevice::ReadOnly)) {
        return QString();
    }
    return QString::fromLatin1(file.readAll()).trimmed();
}

void reapStaleProcessFromPidFile(const QString &pidFilePath, const QStringList &exeTokens)
{
    const qint64 pid = readPidFromFile(pidFilePath);
    if (pid <= 1 || pid == static_cast<qint64>(getpid())) {
        return;
    }
    if (::kill(static_cast<pid_t>(pid), 0) != 0) {
        QFile::remove(pidFilePath);
        return;
    }

    const QString exePath = processExecutablePath(pid);
    bool matched = false;
    for (int i = 0; i < exeTokens.count(); ++i) {
        if (exePath.contains(exeTokens.at(i))) {
            matched = true;
            break;
        }
    }
    if (!matched) {
        appendLog(QString::fromLatin1("stale pid %1 not reaped, exe mismatch: %2")
                .arg(pid)
                .arg(exePath.isEmpty() ? QString::fromLatin1("(unreadable)") : exePath));
        return;
    }

    appendLog(QString::fromLatin1("reaping stale process pid=%1 exe=%2").arg(pid).arg(exePath));
    ::kill(static_cast<pid_t>(pid), SIGKILL);
    QFile::remove(pidFilePath);
}

QString latestMessageIdInModel(ArrayDataModel *model, const QString &chatId)
{
    if (!model || chatId.isEmpty()) {
        return QString();
    }

    for (int i = model->size() - 1; i >= 0; --i) {
        const QVariantMap row = model->value(i).toMap();
        if (row.value(QString::fromLatin1("chatId")).toString() != chatId) {
            continue;
        }
        const QString messageId = row.value(QString::fromLatin1("messageId")).toString().trimmed();
        if (!messageId.isEmpty() && !messageId.startsWith(QLatin1Char('-'))) {
            return messageId;
        }
    }
    return QString();
}

QString readTextFileFromOffset(const QString &path, qint64 *offset)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return QString();
    }

    if (offset && *offset > 0 && *offset < file.size()) {
        file.seek(*offset);
    } else if (offset && *offset >= file.size()) {
        return QString();
    }

    const QByteArray data = file.readAll();
    if (offset) {
        *offset = file.pos();
    }
    return QString::fromUtf8(data.constData(), data.size());
}

int appendChatRowsFromText(ArrayDataModel *model, const QString &text)
{
    if (!model) {
        return 0;
    }

    QSet<QString> seenIds;
    int count = 0;
    const QStringList lines = text.split(QLatin1Char('\n'));
    for (int i = 0; i < lines.count(); ++i) {
        const QString line = lines.at(i).trimmed();
        if (appendChatRowFromLine(model, line, &seenIds)) {
            ++count;
        }
    }
    return count;
}
}

const int kBackendPollActiveMs = 300;

ApplicationUI::ApplicationUI() :
        QObject(),
        m_chatModel(new ArrayDataModel(this)),
        m_messageModel(new ArrayDataModel(this)),
        m_topicModel(new ArrayDataModel(this)),
        m_mainMenuModel(new ArrayDataModel(this)),
        m_contactModel(new ArrayDataModel(this)),
        m_searchResultModel(new ArrayDataModel(this)),
        m_searchMessageModel(new ArrayDataModel(this)),
        m_sessionModel(new ArrayDataModel(this)),
        m_backend(0),
        m_wakeNetwork(new QNetworkAccessManager(this)),
        m_wakePollReply(0),
        m_backendPollTimer(new QTimer(this)),
        m_autoRefreshTimer(new QTimer(this)),
        m_messageCacheWriteTimer(new QTimer(this)),
        m_peerTyping(false),
        m_typingResetTimer(new QTimer(this)),
        m_wakeHeartbeatTimer(new QTimer(this)),
        m_wakeReconnectTimer(new QTimer(this)),
        m_backendEventsOffset(0),
        m_statusText(QString::fromUtf8("시작 중...")),
        m_smsCodeRequestResult(),
        m_authorized(false),
        m_authStateKnown(false),
        m_backendReady(false),
        m_backendVersionDiagnosticPending(false),
        m_simplePushRegistrationPending(false),
        m_chatsRequested(false),
        m_pendingContactRequest(false),
        m_silentChatRefresh(false),
        m_loadingChats(false),
        m_historyRequested(false),
        m_loadingHistory(false),
        m_smsCodeRequestRunning(false),
        m_wakeStopRequested(false),
        m_appBackgrounded(false),
        m_wakeBackoffIndex(0),
        m_wakeCurrentBackoffSeconds(0),
        m_backendIdlePolls(0),
        m_chatCount(0),
        m_messageCount(0),
        m_messageRevision(0),
        m_uiTick(0),
        m_searchReqCounter(0),
        m_olderLoadPending(false),
        m_olderLoadAnchorCount(0),
        m_olderLoadTick(0),
        m_olderLoadInserted(0)
{
    // a previous app instance (or its backend) still running would hold the
    // TDLib database lock and break every auth request in this instance
    reapStaleProcessFromPidFile(QString::fromLatin1(kAppPidFilePath),
            QStringList() << QString::fromLatin1("TGXBB10"));
    reapStaleProcessFromPidFile(QString::fromLatin1(kWrapperPidFilePath),
            QStringList() << QString::fromLatin1("tdlib_wrapper") << QString::fromLatin1("td_backend"));
    writePidToFile(QString::fromLatin1(kAppPidFilePath), static_cast<qint64>(getpid()));

    // Remove media that older builds left in /accounts/1000/shared/, where the
    // BB10 gallery indexed it; downloads now go to the private sandbox. The DB
    // (which holds TDLib's profile_photos) is moved across too, before any
    // backend starts, so the login is preserved.
    migrateSharedMediaDirs();
    migrateSharedDbDir();

    m_pTranslator = new QTranslator(this);
    m_pLocaleHandler = new LocaleHandler(this);

    bool res = QObject::connect(m_pLocaleHandler, SIGNAL(systemLanguageChanged()), this, SLOT(onSystemLanguageChanged()));
    Q_ASSERT(res);
    Q_UNUSED(res);

    onSystemLanguageChanged();

    m_backendPollTimer->setInterval(kBackendPollActiveMs);
    connect(m_backendPollTimer, SIGNAL(timeout()), this, SLOT(onBackendPoll()));

    m_autoRefreshTimer->setInterval(60000);
    connect(m_autoRefreshTimer, SIGNAL(timeout()), this, SLOT(onAutoRefresh()));
    m_autoRefreshTimer->start();

    m_messageCacheWriteTimer->setSingleShot(true);
    m_messageCacheWriteTimer->setInterval(1500);
    connect(m_messageCacheWriteTimer, SIGNAL(timeout()), this, SLOT(onMessageCacheFlush()));

    m_typingResetTimer->setSingleShot(true);
    m_typingResetTimer->setInterval(6000);
    connect(m_typingResetTimer, SIGNAL(timeout()), this, SLOT(onTypingReset()));

    m_wakeHeartbeatTimer->setSingleShot(true);
    connect(m_wakeHeartbeatTimer, SIGNAL(timeout()), this, SLOT(onWakeHeartbeat()));

    m_wakeReconnectTimer->setSingleShot(true);
    connect(m_wakeReconnectTimer, SIGNAL(timeout()), this, SLOT(onWakeReconnect()));

    connect(Application::instance(), SIGNAL(thumbnail()), this, SLOT(onAppThumbnail()));
    connect(Application::instance(), SIGNAL(fullscreen()), this, SLOT(onAppFullscreen()));

    appendMenuItem(m_mainMenuModel, "새로운 대화", "대화·그룹·채널·비밀 대화", "asset:///icons/new_chat.png", "new_chat");
    appendMenuItem(m_mainMenuModel, "대화", "모든 대화", "asset:///icons/chat.png", "chats");
    appendMenuItem(m_mainMenuModel, "연락처", "텔레그램 연락처", "asset:///icons/contacts.png", "contacts");
    appendMenuItem(m_mainMenuModel, "설정", "알림 및 계정", "asset:///icons/settings.png", "settings");
    appendMenuItem(m_mainMenuModel, "도움말", "도움말과 정보", "asset:///icons/info.png", "help");
    appendMenuItem(m_mainMenuModel, "전화", "통화 목록", "asset:///icons/calls.png", "calls");

    loadAvatarSourceCache(&m_photoFileSources);
    const int cachedChats = loadChatCacheIntoModel(m_chatModel, &m_seenChatIds, &m_chatCacheLines, &m_photoFileSources);
    if (cachedChats > 0) {
        m_chatCount = m_chatModel->size();
        m_statusText = QString("Loaded %1 cached chats.").arg(m_chatCount);
        appendLog(QString("loaded cached chats: %1").arg(cachedChats));
    }

    QmlDocument *qml = QmlDocument::create("asset:///main.qml").parent(this);
    if (!qml) {
        appendLog(QString::fromLatin1("QML_DOCUMENT_CREATE_FAILED asset:///main.qml"));
        return;
    }
    qml->setContextProperty("app", this);
    qml->setContextProperty("chatModel", m_chatModel);
    qml->setContextProperty("messageModel", m_messageModel);
    qml->setContextProperty("topicModel", m_topicModel);
    qml->setContextProperty("mainMenuModel", m_mainMenuModel);
    qml->setContextProperty("contactModel", m_contactModel);
    qml->setContextProperty("searchResultModel", m_searchResultModel);
    qml->setContextProperty("searchMessageModel", m_searchMessageModel);
    qml->setContextProperty("sessionModel", m_sessionModel);

    if (qml->hasErrors()) {
        const QList<QDeclarativeError> errors = qml->errors();
        for (int i = 0; i < errors.size(); ++i) {
            const QDeclarativeError &error = errors.at(i);
            appendLog(QString::fromLatin1("QML_LOAD_ERROR url=%1 line=%2 column=%3 description=%4")
                    .arg(error.url().toString())
                    .arg(error.line())
                    .arg(error.column())
                    .arg(error.description()));
        }
    }

    AbstractPane *root = qml->hasErrors() ? 0 : qml->createRootObject<AbstractPane>();
    if (!root) {
        appendLog(QString::fromLatin1("QML_ROOT_CREATE_FAILED asset:///main.qml hasErrors=%1")
                .arg(qml->hasErrors() ? QString::fromLatin1("yes") : QString::fromLatin1("no")));
        return;
    }
    appendLog(QString::fromLatin1("QML_ROOT_CREATE_OK asset:///main.qml"));
    Application::instance()->setScene(root);
    QTimer::singleShot(500, this, SLOT(onDeferredStartup()));
}

ApplicationUI::~ApplicationUI()
{
    if (m_backendPollTimer) {
        m_backendPollTimer->stop();
    }
    if (m_autoRefreshTimer) {
        m_autoRefreshTimer->stop();
    }
    if (m_wakeHeartbeatTimer) {
        m_wakeHeartbeatTimer->stop();
    }
    if (m_wakeReconnectTimer) {
        m_wakeReconnectTimer->stop();
    }
    if (m_wakePollReply) {
        QNetworkReply *reply = m_wakePollReply;
        m_wakePollReply = 0;
        disconnect(reply, SIGNAL(finished()), this, SLOT(onWakePollFinished()));
        reply->abort();
        reply->deleteLater();
    }
    if (m_backend && m_backend->state() != QProcess::NotRunning) {
        m_backend->write("quit\n");
        m_backend->waitForBytesWritten(500);
        if (!m_backend->waitForFinished(1000)) {
            m_backend->terminate();
            if (!m_backend->waitForFinished(1000)) {
                m_backend->kill();
                m_backend->waitForFinished(1000);
            }
        }
    }

    QFile::remove(QString::fromLatin1(kWrapperPidFilePath));
    QFile::remove(QString::fromLatin1(kAppPidFilePath));
}

void ApplicationUI::onSystemLanguageChanged()
{
    QCoreApplication::instance()->removeTranslator(m_pTranslator);
    QString locale_string = QLocale().name();
    QString file_name = QString("TGXBB10_%1").arg(locale_string);
    if (m_pTranslator->load(file_name, "app/native/qm")) {
        QCoreApplication::instance()->installTranslator(m_pTranslator);
    }
}

bool ApplicationUI::authorized() const
{
    return m_authorized;
}

bool ApplicationUI::authStateKnown() const
{
    return m_authStateKnown;
}

bool ApplicationUI::hasCachedChats() const
{
    return m_chatModel && m_chatModel->size() > 0;
}

void ApplicationUI::onTypingReset()
{
    if (m_peerTyping) {
        m_peerTyping = false;
        m_currentPeerDetail = m_peerBaseDetail;
        emit currentPeerDetailChanged();
    }
}

QString ApplicationUI::selfName() const
{
    return m_selfName;
}

QString ApplicationUI::selfFirstName() const
{
    return m_selfFirstName;
}

QString ApplicationUI::selfLastName() const
{
    return m_selfLastName;
}

QString ApplicationUI::selfBio() const
{
    return m_selfBio;
}

QString ApplicationUI::selfAvatarSource() const
{
    return m_selfAvatarSource;
}

QString ApplicationUI::currentPeerDetail() const
{
    return m_currentPeerDetail;
}

QString ApplicationUI::statusText() const
{
    return m_statusText;
}

int ApplicationUI::messageCount() const
{
    return m_messageCount;
}

int ApplicationUI::messageRevision() const
{
    return m_messageRevision;
}

int ApplicationUI::olderLoadTick() const
{
    return m_olderLoadTick;
}

int ApplicationUI::olderLoadInserted() const
{
    return m_olderLoadInserted;
}

int ApplicationUI::uiTick() const
{
    return m_uiTick;
}

QString ApplicationUI::latestOutgoingMessageId() const
{
    if (!m_messageModel) {
        return QString();
    }

    for (int i = m_messageModel->size() - 1; i >= 0; --i) {
        const QVariantMap row = m_messageModel->value(i).toMap();
        if (row.value(QString::fromLatin1("outgoing")).toBool()) {
            return row.value(QString::fromLatin1("messageId")).toString();
        }
    }

    return QString();
}

QString ApplicationUI::smsCodeRequestResult() const
{
    return m_smsCodeRequestResult;
}

QString ApplicationUI::contactSyncPreference() const
{
    return readContactSyncPreference();
}

void ApplicationUI::setContactSyncPreference(const QString &preference) const
{
    writeContactSyncPreference(preference);
}

void ApplicationUI::setAuthorized(bool authorized)
{
    if (authorized) {
        setAuthStateKnown(true);
    }
    if (m_authorized == authorized) {
        return;
    }

    m_authorized = authorized;
    emit authorizedChanged();
}

void ApplicationUI::setAuthStateKnown(bool known)
{
    if (m_authStateKnown == known) {
        return;
    }

    m_authStateKnown = known;
    emit authStateKnownChanged();
}

void ApplicationUI::setStatusText(const QString &statusText)
{
    if (m_statusText == statusText) {
        return;
    }

    m_statusText = statusText;
    appendLog(QString("UI_STATUS: %1").arg(statusText));
    emit statusTextChanged();
}

void ApplicationUI::startTelegram()
{
    startBackend();
}

void ApplicationUI::requestContacts()
{
    if (!m_backend || m_backend->state() == QProcess::NotRunning) {
        m_pendingContactRequest = true;
        startBackend();
        return;
    }
    if (!m_authorized) {
        m_pendingContactRequest = true;
        return;
    }
    m_pendingContactRequest = false;
    m_backend->write("contacts\n");
    m_backend->waitForBytesWritten(100);
    appendLog("async send command: contacts");
}

namespace {

QString jsonEscapedText(const QString &value)
{
    QString escaped;
    escaped.reserve(value.length() + 8);
    for (int i = 0; i < value.length(); ++i) {
        const QChar ch = value.at(i);
        if (ch == QLatin1Char('\\')) {
            escaped += QString::fromLatin1("\\\\");
        } else if (ch == QLatin1Char('"')) {
            escaped += QString::fromLatin1("\\\"");
        } else if (ch.unicode() < 0x20) {
            escaped += QLatin1Char(' ');
        } else {
            escaped += ch;
        }
    }
    return escaped;
}

}

QString ApplicationUI::importDeviceContacts()
{
    if (!m_backend || m_backend->state() == QProcess::NotRunning) {
        startBackend();
        return QString::fromUtf8("텔레그램에 연결 중입니다. 잠시 후 다시 시도해 주세요.");
    }
    if (!m_authorized) {
        return QString::fromUtf8("로그인이 필요합니다.");
    }

    bb::pim::contacts::ContactService service;
    bb::pim::contacts::ContactListFilters filters;
    const int pageSize = 100;
    filters.setLimit(pageSize);

    QString payload = QString::fromLatin1("[");
    int total = 0;
    QList<bb::pim::contacts::Contact> pageList = service.contacts(filters);
    int guard = 0;
    while (!pageList.isEmpty() && guard < 100) {
        ++guard;
        for (int i = 0; i < pageList.count(); ++i) {
            const bb::pim::contacts::Contact detail = service.contactDetails(pageList.at(i).id());
            const QList<bb::pim::contacts::ContactAttribute> phones = detail.phoneNumbers();
            if (phones.isEmpty()) {
                continue;
            }
            QString firstName = detail.firstName();
            QString lastName = detail.lastName();
            if (firstName.isEmpty() && lastName.isEmpty()) {
                firstName = detail.displayName();
            }
            QString number = phones.at(0).value().trimmed();
            // TDLib matches international format only; normalize Korean
            // domestic numbers (010-1234-5678 → +821012345678).
            QString digits;
            for (int c = 0; c < number.length(); ++c) {
                const QChar ch = number.at(c);
                if (ch.isDigit() || (c == 0 && ch == QLatin1Char('+'))) {
                    digits += ch;
                }
            }
            number = digits;
            if (number.startsWith(QString::fromLatin1("00"))) {
                number = QString::fromLatin1("+") + number.mid(2);
            } else if (number.startsWith(QLatin1Char('0'))) {
                number = QString::fromLatin1("+82") + number.mid(1);
            }
            if (number.length() < 8) {
                continue;
            }
            if (total > 0) {
                payload += QLatin1Char(',');
            }
            payload += QString::fromLatin1("{\"p\":\"%1\",\"f\":\"%2\",\"l\":\"%3\"}")
                    .arg(jsonEscapedText(number), jsonEscapedText(firstName), jsonEscapedText(lastName));
            ++total;
        }
        if (pageList.count() < pageSize) {
            break;
        }
        filters.setAnchorId(pageList.last().id());
        pageList = service.contacts(filters);
    }
    payload += QLatin1Char(']');

    appendLog(QString::fromLatin1("device contacts scanned total=%1").arg(total));
    if (total == 0) {
        return QString::fromUtf8("전화번호가 있는 기기 연락처가 없습니다.");
    }

    const QString command = QString::fromLatin1("import64 %1\n")
            .arg(QString::fromLatin1(payload.toUtf8().toBase64().constData()));
    m_backend->write(command.toLocal8Bit());
    m_backend->waitForBytesWritten(300);
    appendLog(QString::fromLatin1("async send command: import64 contacts=%1").arg(total));
    return QString::fromUtf8("연락처 %1건을 텔레그램에 등록하는 중입니다...").arg(total);
}

int ApplicationUI::searchMessageCount() const
{
    return m_searchMessageModel ? m_searchMessageModel->size() : 0;
}

QString ApplicationUI::pinnedText() const
{
    return m_pinnedText;
}

QString ApplicationUI::pinnedMessageId() const
{
    return m_pinnedMessageId;
}

void ApplicationUI::jumpToMessage(const QString &messageId)
{
    const QString trimmed = messageId.trimmed();
    if (trimmed.isEmpty() || m_currentChatId.isEmpty()
            || !m_backend || m_backend->state() == QProcess::NotRunning) {
        return;
    }
    const QString command = QString::fromLatin1("history_jump %1 %2\n")
            .arg(m_currentChatId, trimmed);
    m_backend->write(command.toLocal8Bit());
    m_backend->waitForBytesWritten(100);
    appendLog(QString::fromLatin1("async send command: history_jump %1 %2")
            .arg(m_currentChatId, trimmed));
}

void ApplicationUI::applyOutboxReadUpTo(qint64 maxId)
{
    if (maxId <= 0 || !m_messageModel) {
        return;
    }
    bool changed = false;
    for (int rowIndex = 0; rowIndex < m_messageModel->size(); ++rowIndex) {
        QVariantMap row = m_messageModel->value(rowIndex).toMap();
        if (!row.value(QString::fromLatin1("outgoing")).toBool()
                || row.value(QString::fromLatin1("readByPeer")).toBool()) {
            continue;
        }
        const qint64 rowId = row.value(QString::fromLatin1("messageId")).toString().toLongLong();
        if (rowId > 0 && rowId <= maxId) {
            row.insert(QString::fromLatin1("readByPeer"), true);
            m_messageModel->replace(rowIndex, QVariant(row));
            changed = true;
        }
    }
    if (changed) {
        ++m_messageRevision;
        emit messageRevisionChanged();
        scheduleMessageCacheWrite();
    }
}

int ApplicationUI::searchResultCount() const
{
    return m_searchResultModel ? m_searchResultModel->size() : 0;
}

void ApplicationUI::searchAccounts(const QString &query)
{
    if (m_searchResultModel && m_searchResultModel->size() > 0) {
        m_searchResultModel->clear();
        emit searchResultsChanged();
    }
    if (m_searchMessageModel && m_searchMessageModel->size() > 0) {
        m_searchMessageModel->clear();
        emit searchResultsChanged();
    }
    const QString trimmed = query.trimmed();
    if (trimmed.isEmpty()) {
        return;
    }
    if (!m_backend || m_backend->state() == QProcess::NotRunning) {
        startBackend();
        return;
    }
    if (!m_authorized) {
        return;
    }
    m_searchReqId = QString::number(++m_searchReqCounter);
    const QString command = QString("search_server64 %1 %2 20\n")
            .arg(m_searchReqId,
                    QString::fromLatin1(trimmed.toUtf8().toBase64().constData()));
    m_backend->write(command.toLocal8Bit());
    m_backend->waitForBytesWritten(100);
    appendLog(QString("async send command: search_server64 req=%1").arg(m_searchReqId));
}

void ApplicationUI::openPrivateChat(const QString &userId)
{
    const QString trimmed = userId.trimmed();
    if (trimmed.isEmpty() || !m_backend || m_backend->state() == QProcess::NotRunning
            || !m_authorized) {
        return;
    }
    const QString command = QString("open_user %1\n").arg(trimmed);
    m_backend->write(command.toLocal8Bit());
    appendLog(QString("async send command: open_user %1").arg(trimmed));
}

QString ApplicationUI::createGroupChat(const QString &title, const QStringList &userIds)
{
    const QString trimmed = title.trimmed();
    if (trimmed.isEmpty()) {
        return QString::fromUtf8("그룹 이름을 입력해 주세요.");
    }
    QStringList cleanIds;
    for (int i = 0; i < userIds.count(); ++i) {
        const QString id = userIds.at(i).trimmed();
        if (!id.isEmpty() && !cleanIds.contains(id)) {
            cleanIds.append(id);
        }
    }
    if (!m_backend || m_backend->state() == QProcess::NotRunning || !m_authorized) {
        return QString::fromUtf8("텔레그램에 연결 중입니다...");
    }
    // No members is fine — the wrapper creates a member-less supergroup then.
    const QString encodedTitle = QString::fromLatin1(trimmed.toUtf8().toBase64().constData());
    const QString command = cleanIds.isEmpty()
            ? QString("create_group64 %1\n").arg(encodedTitle)
            : QString("create_group64 %1 %2\n").arg(encodedTitle, cleanIds.join(QString::fromLatin1(",")));
    m_backend->write(command.toLocal8Bit());
    appendLog(QString("async send command: create_group64 members=%1").arg(cleanIds.count()));
    return QString::fromUtf8("그룹을 만드는 중입니다...");
}

QString ApplicationUI::createChannelChat(const QString &title)
{
    const QString trimmed = title.trimmed();
    if (trimmed.isEmpty()) {
        return QString::fromUtf8("채널 이름을 입력해 주세요.");
    }
    if (!m_backend || m_backend->state() == QProcess::NotRunning || !m_authorized) {
        return QString::fromUtf8("텔레그램에 연결 중입니다...");
    }
    const QString command = QString("create_channel64 %1\n")
            .arg(QString::fromLatin1(trimmed.toUtf8().toBase64().constData()));
    m_backend->write(command.toLocal8Bit());
    appendLog("async send command: create_channel64");
    return QString::fromUtf8("채널을 만드는 중입니다...");
}

QString ApplicationUI::createSecretChat(const QString &userId)
{
    const QString trimmed = userId.trimmed();
    if (trimmed.isEmpty()) {
        return QString::fromUtf8("대화 상대를 선택해 주세요.");
    }
    if (!m_backend || m_backend->state() == QProcess::NotRunning || !m_authorized) {
        return QString::fromUtf8("텔레그램에 연결 중입니다...");
    }
    const QString command = QString("create_secret %1\n").arg(trimmed);
    m_backend->write(command.toLocal8Bit());
    appendLog(QString("async send command: create_secret %1").arg(trimmed));
    return QString::fromUtf8("비밀 대화를 여는 중입니다...");
}

void ApplicationUI::openSavedMessages()
{
    if (!m_backend || m_backend->state() == QProcess::NotRunning || !m_authorized) {
        return;
    }
    m_backend->write("open_saved\n");
    appendLog("async send command: open_saved");
}

QString ApplicationUI::uiPreference(const QString &key, const QString &fallback) const
{
    QSettings settings;
    return settings.value(QString::fromLatin1("ui/") + key, fallback).toString();
}

void ApplicationUI::setUiPreference(const QString &key, const QString &value)
{
    QSettings settings;
    settings.setValue(QString::fromLatin1("ui/") + key, value);
    settings.sync();
}

QString ApplicationUI::updateProfileName(const QString &firstName, const QString &lastName)
{
    const QString first = firstName.trimmed();
    if (first.isEmpty()) {
        return QString::fromUtf8("이름을 입력해 주세요.");
    }
    if (!m_backend || m_backend->state() == QProcess::NotRunning || !m_authorized) {
        return QString::fromUtf8("텔레그램에 연결 중입니다...");
    }
    const QString command = QString("profile_name64 %1 %2\n")
            .arg(QString::fromLatin1(first.toUtf8().toBase64().constData()),
                    QString::fromLatin1(lastName.trimmed().toUtf8().toBase64().constData()));
    m_backend->write(command.toLocal8Bit());
    appendLog("async send command: profile_name64");
    return QString::fromUtf8("이름을 변경했습니다.");
}

QString ApplicationUI::updateProfileBio(const QString &bio)
{
    if (!m_backend || m_backend->state() == QProcess::NotRunning || !m_authorized) {
        return QString::fromUtf8("텔레그램에 연결 중입니다...");
    }
    const QString command = QString("profile_bio64 %1\n")
            .arg(QString::fromLatin1(bio.trimmed().toUtf8().toBase64().constData()));
    m_backend->write(command.toLocal8Bit());
    appendLog("async send command: profile_bio64");
    return QString::fromUtf8("소개를 변경했습니다.");
}

QString ApplicationUI::updateProfilePhoto(const QString &pathOrSource)
{
    const QString path = localPathFromPathOrSource(pathOrSource);
    if (path.trimmed().isEmpty() || !QFileInfo(path).exists()) {
        return QString::fromUtf8("사진 파일을 찾을 수 없습니다.");
    }
    if (!m_backend || m_backend->state() == QProcess::NotRunning || !m_authorized) {
        return QString::fromUtf8("텔레그램에 연결 중입니다...");
    }

    const QString command = QString("profile_photo64 %1\n")
            .arg(QString::fromLatin1(path.toUtf8().toBase64().constData()));
    m_backend->write(command.toLocal8Bit());
    appendLog("async send command: profile_photo64");
    return QString::fromUtf8("프로필 사진 변경을 요청했습니다.");
}

void ApplicationUI::shareInviteText()
{
    static bb::system::InvokeManager invokeManager;
    bb::system::InvokeRequest request;
    request.setAction(QString::fromLatin1("bb.action.SHARE"));
    request.setMimeType(QString::fromLatin1("text/plain"));
    request.setData(QString::fromUtf8("BlackBerry 10에서 텔레그램을 함께 써요! https://telegram.org").toUtf8());
    invokeManager.invoke(request);
    appendLog("invite share invoked");
}

void ApplicationUI::refreshChats()
{
    if (!m_backend || m_backend->state() == QProcess::NotRunning) {
        startBackend();
        return;
    }

    requestChatsFromBackend();
}

void ApplicationUI::openChat(const QString &chatId, const QString &title)
{
    const QString trimmedChatId = chatId.trimmed();
    if (trimmedChatId.isEmpty()) {
        setStatusText(QString::fromLatin1("Chat id is missing."));
        return;
    }

    if (m_messageCacheWriteTimer && m_messageCacheWriteTimer->isActive()) {
        m_messageCacheWriteTimer->stop();
        onMessageCacheFlush();
    }

    m_currentChatId = trimmedChatId;
    m_currentForumTopicId.clear();
    m_currentPeerDetail.clear();
    m_peerBaseDetail.clear();
    if (m_secretChatStateLabels.contains(m_currentChatId)) {
        m_peerBaseDetail = m_secretChatStateLabels.value(m_currentChatId);
        m_currentPeerDetail = m_peerBaseDetail;
    }
    m_peerTyping = false;
    if (m_typingResetTimer) {
        m_typingResetTimer->stop();
    }
    emit currentPeerDetailChanged();
    // for a private chat the chat id equals the peer's user id; ask the
    // backend for bot flag and presence so the header can show them
    if (!trimmedChatId.startsWith(QLatin1Char('-'))
            && m_backend && m_backend->state() != QProcess::NotRunning && m_authorized) {
        const QString command = QString("user_info %1\n").arg(trimmedChatId);
        m_backend->write(command.toLocal8Bit());
    }
    m_messageModel->clear();
    m_seenMessageIds.clear();
    m_messageCount = 0;
    m_messageCount = loadMessageCacheIntoModel(m_messageModel, m_currentChatId, &m_seenMessageIds,
            &m_photoFileSources, &m_mediaFileSources, &m_olderCacheLines, kMessageCacheTailRows);
    emit messageCountChanged();
    ++m_messageRevision;
    emit messageRevisionChanged();
    m_historyRequested = false;
    m_loadingHistory = false;
    m_olderLoadPending = false;
    if (!m_pinnedText.isEmpty() || !m_pinnedMessageId.isEmpty()) {
        m_pinnedText.clear();
        m_pinnedMessageId.clear();
        emit pinnedChanged();
    }
    applyOutboxReadUpTo(m_outboxMaxIds.value(m_currentChatId));
    setStatusText(m_messageCount > 0
            ? QString("Loaded %1 cached messages.").arg(m_messageCount)
            : QString("Opening %1...").arg(title.isEmpty() ? QString::fromLatin1("chat") : title));
#ifndef QT_NO_DEBUG
    appendLog(QString::fromLatin1("MSG_OPEN chat=%1 cached=%2 title=\"%3\"")
            .arg(m_currentChatId)
            .arg(m_messageCount)
            .arg(title.left(80)));
#endif
    requestHistoryFromBackend(m_currentChatId, true);
    markCurrentChatRead();
}

void ApplicationUI::requestChatTopics(const QString &chatId)
{
    const QString trimmedChatId = chatId.trimmed();
    if (trimmedChatId.isEmpty()) {
        return;
    }
    if (m_topicModel) {
        m_topicModel->clear();
    }
    if (!m_backend || m_backend->state() == QProcess::NotRunning) {
        startBackend();
        return;
    }
    if (!m_authorized) {
        return;
    }
    const QString command = QString("topics %1\n").arg(trimmedChatId);
    m_backend->write(command.toLocal8Bit());
    m_backend->waitForBytesWritten(100);
    appendLog(QString("async send command: topics %1").arg(trimmedChatId));
}

void ApplicationUI::openChatTopic(const QString &chatId, const QString &title, const QString &forumTopicId)
{
    const QString trimmedChatId = chatId.trimmed();
    const QString trimmedTopicId = forumTopicId.trimmed();
    if (trimmedChatId.isEmpty() || trimmedTopicId.isEmpty()) {
        setStatusText(QString::fromLatin1("Topic id is missing."));
        return;
    }

    if (m_messageCacheWriteTimer && m_messageCacheWriteTimer->isActive()) {
        m_messageCacheWriteTimer->stop();
        onMessageCacheFlush();
    }

    m_currentChatId = trimmedChatId;
    m_currentForumTopicId = trimmedTopicId;
    m_currentPeerDetail.clear();
    m_peerBaseDetail.clear();
    m_peerTyping = false;
    if (m_typingResetTimer) {
        m_typingResetTimer->stop();
    }
    emit currentPeerDetailChanged();

    m_messageModel->clear();
    m_seenMessageIds.clear();
    m_messageCount = 0;
    m_olderCacheLines.clear();
    emit messageCountChanged();
    ++m_messageRevision;
    emit messageRevisionChanged();
    m_historyRequested = false;
    m_loadingHistory = false;
    m_olderLoadPending = false;
    setStatusText(QString("Opening %1...").arg(title.isEmpty() ? QString::fromLatin1("topic") : title));
    requestHistoryFromBackend(m_currentChatId, true);
}

QString ApplicationUI::loadOlderMessages()
{
    if (m_currentChatId.isEmpty() || m_messageModel->size() <= 0) {
        return QString();
    }
    if (m_olderLoadPending) {
        return QString::fromLatin1("BUSY");
    }

    // Serve queued cache lines first: instant, works offline, and keeps the
    // backend out of the loop until the local scrollback is exhausted.
    if (m_currentForumTopicId.isEmpty() && !m_olderCacheLines.isEmpty()) {
        int inserted = 0;
        while (inserted < kOlderPageRows && !m_olderCacheLines.isEmpty()) {
            const QString line = m_olderCacheLines.takeLast();
            if (appendMessageRowFromLine(m_messageModel, line, m_currentChatId, &m_seenMessageIds,
                    true, &m_photoFileSources, &m_mediaFileSources)) {
                ++inserted;
            }
        }
        if (inserted > 0) {
            m_messageCount += inserted;
            emit messageCountChanged();
            appendLog(QString::fromLatin1("older load from cache chat=%1 inserted=%2 queued_left=%3")
                    .arg(m_currentChatId).arg(inserted).arg(m_olderCacheLines.count()));
            return QString::fromLatin1("CACHED %1").arg(inserted);
        }
    }

    if (!m_backend || m_backend->state() == QProcess::NotRunning || !m_authorized) {
        return QString();
    }
    if (m_loadingHistory) {
        // The initial open history is still streaming; the QML side retries
        // shortly instead of losing the one-shot atBeginning trigger.
        return QString::fromLatin1("BUSY");
    }

    const QVariantMap oldestRow = m_messageModel->value(0).toMap();
    const QString oldestId = oldestRow.value(QString::fromLatin1("messageId")).toString().trimmed();
    if (oldestId.isEmpty()) {
        return QString();
    }

    m_loadingHistory = true;
    m_olderLoadPending = true;
    m_olderLoadAnchorCount = m_messageModel->size();
    const QString command = m_currentForumTopicId.isEmpty()
            ? QString("history_more %1 %2 %3\n").arg(m_currentChatId, oldestId).arg(kOlderPageRows)
            : QString("history_topic_more %1 %2 %3 %4\n").arg(m_currentChatId, m_currentForumTopicId, oldestId).arg(kOlderPageRows);
    m_backend->write(command.toLocal8Bit());
    appendLog(QString("async send command: %1").arg(command.trimmed()));
    return QString::fromLatin1("LOADING");
}

void ApplicationUI::closeCurrentChat()
{
    if (m_messageCacheWriteTimer) {
        m_messageCacheWriteTimer->stop();
    }
    if (!m_currentChatId.isEmpty() && m_backend && m_backend->state() != QProcess::NotRunning) {
        if (m_currentForumTopicId.isEmpty()) {
            writeMessageCacheFromModel(m_messageModel, m_currentChatId, &m_olderCacheLines);
        }
        const QString command = QString("close %1\n").arg(m_currentChatId);
        m_backend->write(command.toLocal8Bit());
        m_backend->waitForBytesWritten(100);
        appendLog(QString("async send command: %1").arg(command.trimmed()));
    }

    m_currentChatId.clear();
    m_currentForumTopicId.clear();
    m_messageModel->clear();
    m_seenMessageIds.clear();
    m_messageCount = 0;
    m_olderCacheLines.clear();
    m_historyRequested = false;
    m_loadingHistory = false;
    m_olderLoadPending = false;
    emit messageCountChanged();
}

void ApplicationUI::refreshCurrentChat()
{
    if (m_currentChatId.isEmpty()) {
        setStatusText(QString::fromLatin1("No chat is open."));
        return;
    }
    if (m_currentForumTopicId.isEmpty()) {
        writeMessageCacheFromModel(m_messageModel, m_currentChatId, &m_olderCacheLines);
    }
    m_messageModel->clear();
    m_seenMessageIds.clear();
    m_messageCount = 0;
    m_olderLoadPending = false;
    emit messageCountChanged();
    m_historyRequested = false;
    requestHistoryFromBackend(m_currentChatId, true);
}

QString ApplicationUI::sendCurrentChatMessage(const QString &text)
{
    const QString body = text.trimmed();
    if (body.isEmpty()) {
        return QString::fromUtf8("메시지를 먼저 입력해 주세요.");
    }
    if (m_currentChatId.isEmpty()) {
        return QString::fromUtf8("열린 대화방이 없습니다.");
    }
    if (!m_backend || m_backend->state() == QProcess::NotRunning) {
        startBackend();
        return QString::fromUtf8("텔레그램에 연결 중입니다...");
    }
    if (!m_authorized) {
        setStatusText(QString::fromUtf8("로그인이 필요합니다."));
        return QString::fromUtf8("로그인이 필요합니다.");
    }

    const QByteArray encoded = body.toUtf8().toBase64();
    const QString command = m_currentForumTopicId.isEmpty()
            ? QString("send64 %1 %2\n")
                    .arg(m_currentChatId)
                    .arg(QString::fromLatin1(encoded.constData()))
            : QString("send64topic %1 %2 %3\n")
                    .arg(m_currentChatId, m_currentForumTopicId, QString::fromLatin1(encoded.constData()));
    m_backend->write(command.toLocal8Bit());
    if (!m_backend->waitForBytesWritten(100)) {
        const QString message = QString::fromUtf8("메시지 전송 실패: %1").arg(m_backend->errorString());
        appendLog(message);
        setStatusText(message);
        return message;
    }

    appendLog(QString("async send command: %1 <text>").arg(m_currentForumTopicId.isEmpty()
            ? QString::fromLatin1("send64 %1").arg(m_currentChatId)
            : QString::fromLatin1("send64topic %1 %2").arg(m_currentChatId, m_currentForumTopicId)));
    return QString::fromLatin1("SEND_QUEUED");
}

QString ApplicationUI::sendCurrentChatReply(const QString &replyToMessageId, const QString &text)
{
    const QString replyId = replyToMessageId.trimmed();
    if (replyId.isEmpty()) {
        return sendCurrentChatMessage(text);
    }
    const QString body = text.trimmed();
    if (body.isEmpty()) {
        return QString::fromUtf8("메시지를 먼저 입력해 주세요.");
    }
    if (m_currentChatId.isEmpty()) {
        return QString::fromUtf8("열린 대화방이 없습니다.");
    }
    if (!m_backend || m_backend->state() == QProcess::NotRunning || !m_authorized) {
        return QString::fromUtf8("텔레그램에 연결 중입니다...");
    }

    const QByteArray encoded = body.toUtf8().toBase64();
    const QString command = m_currentForumTopicId.isEmpty()
            ? QString("send64 %1 %2 %3\n").arg(m_currentChatId, replyId, QString::fromLatin1(encoded.constData()))
            : QString("send64topic %1 %2 %3 %4\n")
                    .arg(m_currentChatId, m_currentForumTopicId, replyId, QString::fromLatin1(encoded.constData()));
    m_backend->write(command.toLocal8Bit());
    appendLog(QString("async send command: %1 reply=%2 <text>").arg(
            m_currentForumTopicId.isEmpty()
                    ? QString::fromLatin1("send64 %1").arg(m_currentChatId)
                    : QString::fromLatin1("send64topic %1 %2").arg(m_currentChatId, m_currentForumTopicId),
            replyId));
    return QString::fromLatin1("SEND_QUEUED");
}

QString ApplicationUI::editChatMessage(const QString &messageId, const QString &text)
{
    const QString body = text.trimmed();
    const QString trimmedId = messageId.trimmed();
    if (body.isEmpty() || trimmedId.isEmpty()) {
        return QString::fromUtf8("수정할 내용을 입력해 주세요.");
    }
    if (m_currentChatId.isEmpty() || !m_backend || m_backend->state() == QProcess::NotRunning
            || !m_authorized) {
        return QString::fromUtf8("텔레그램에 연결 중입니다...");
    }

    const QByteArray encoded = body.toUtf8().toBase64();
    const QString command = QString("edit64 %1 %2 %3\n")
            .arg(m_currentChatId, trimmedId, QString::fromLatin1(encoded.constData()));
    m_backend->write(command.toLocal8Bit());
    appendLog(QString("async send command: edit64 %1 %2 <text>").arg(m_currentChatId, trimmedId));
    return QString::fromLatin1("EDIT_QUEUED");
}

QString ApplicationUI::deleteChatMessage(const QString &messageId, bool forAll)
{
    const QString trimmedId = messageId.trimmed();
    if (trimmedId.isEmpty() || m_currentChatId.isEmpty()
            || !m_backend || m_backend->state() == QProcess::NotRunning || !m_authorized) {
        return QString::fromUtf8("삭제할 수 없습니다.");
    }

    const QString command = QString("delete %1 %2 %3\n")
            .arg(m_currentChatId, forAll ? QString::fromLatin1("all") : QString::fromLatin1("me"), trimmedId);
    m_backend->write(command.toLocal8Bit());
    appendLog(QString("async send command: delete %1 %2").arg(m_currentChatId, trimmedId));
    return QString::fromLatin1("DELETE_QUEUED");
}

QString ApplicationUI::forwardChatMessage(const QString &toChatId, const QString &fromChatId,
        const QString &messageId)
{
    const QString to = toChatId.trimmed();
    const QString from = fromChatId.trimmed();
    const QString trimmedId = messageId.trimmed();
    if (to.isEmpty() || from.isEmpty() || trimmedId.isEmpty()
            || !m_backend || m_backend->state() == QProcess::NotRunning || !m_authorized) {
        return QString::fromUtf8("전달할 수 없습니다.");
    }

    const QString command = QString("forward %1 %2 %3\n").arg(to, from, trimmedId);
    m_backend->write(command.toLocal8Bit());
    appendLog(QString("async send command: forward %1 %2 %3").arg(to, from, trimmedId));
    return QString::fromLatin1("FORWARD_QUEUED");
}

QString ApplicationUI::reactToMessage(const QString &messageId, const QString &emoji)
{
    const QString trimmedId = messageId.trimmed();
    const QString trimmedEmoji = emoji.trimmed();
    if (trimmedId.isEmpty() || trimmedEmoji.isEmpty() || m_currentChatId.isEmpty()
            || !m_backend || m_backend->state() == QProcess::NotRunning || !m_authorized) {
        return QString::fromUtf8("반응을 보낼 수 없습니다.");
    }

    // TDLib matches reactions against canonical emoji: drop the variation
    // selector (U+FE0F) and ship the bytes base64 encoded like other text
    QString cleaned = trimmedEmoji;
    cleaned.remove(QChar(0xFE0F));
    const QString command = QString("react64 %1 %2 %3 add\n")
            .arg(m_currentChatId, trimmedId,
                    QString::fromLatin1(cleaned.toUtf8().toBase64().constData()));
    m_backend->write(command.toLocal8Bit());
    appendLog(QString("async send command: react64 %1 %2").arg(m_currentChatId, trimmedId));
    return QString::fromLatin1("REACT_QUEUED");
}

QString ApplicationUI::tapInlineButton(const QString &messageId, const QString &kind, const QString &data)
{
    const QString trimmedId = messageId.trimmed();
    if (kind == QString::fromLatin1("u") || kind == QString::fromLatin1("s")) {
        // URL / switch-inline: the app opens the link directly. For switch
        // inline we just show the query as a hint (composing isn't wired yet).
        if (kind == QString::fromLatin1("u")) {
            return openExternalUrl(data);
        }
        setStatusText(QString::fromUtf8("인라인 검색: %1").arg(data));
        return QString::fromUtf8("이 버튼은 아직 지원되지 않습니다.");
    }
    if (kind != QString::fromLatin1("c")) {
        return QString::fromUtf8("이 버튼은 아직 지원되지 않습니다.");
    }
    if (trimmedId.isEmpty() || m_currentChatId.isEmpty()
            || !m_backend || m_backend->state() == QProcess::NotRunning || !m_authorized) {
        return QString::fromUtf8("버튼을 사용할 수 없습니다.");
    }
    // data is already the base64 callback payload from the wrapper.
    const QString command = QString("callback64 %1 %2 %3\n").arg(m_currentChatId, trimmedId, data);
    m_backend->write(command.toLocal8Bit());
    appendLog(QString("async send command: callback64 %1 %2").arg(m_currentChatId, trimmedId));
    return QString::fromLatin1("CALLBACK_QUEUED");
}

QString ApplicationUI::openExternalUrl(const QString &url)
{
    const QString trimmed = url.trimmed();
    if (trimmed.isEmpty()) {
        return QString::fromUtf8("열 주소가 없습니다.");
    }
    QString target = trimmed;
    if (!target.contains(QString::fromLatin1("://"))
            && !target.startsWith(QString::fromLatin1("mailto:"))
            && !target.startsWith(QString::fromLatin1("tel:"))) {
        target = QString::fromLatin1("http://") + target;
    }
    const bool opened = QDesktopServices::openUrl(QUrl(target));
    appendLog(QString::fromLatin1("open external url: %1 opened=%2")
            .arg(target).arg(opened ? "yes" : "no"));
    return opened ? QString::fromUtf8("링크를 여는 중입니다...")
                  : QString::fromUtf8("이 링크를 열 수 없습니다.");
}

QString ApplicationUI::pinChatMessage(const QString &messageId, bool pin)
{
    const QString trimmed = messageId.trimmed();
    if (trimmed.isEmpty() || m_currentChatId.isEmpty()
            || !m_backend || m_backend->state() == QProcess::NotRunning || !m_authorized) {
        return QString::fromUtf8("메시지를 고정할 수 없습니다.");
    }
    const QString command = QString::fromLatin1("%1 %2 %3\n")
            .arg(pin ? QString::fromLatin1("pin") : QString::fromLatin1("unpin"),
                    m_currentChatId, trimmed);
    m_backend->write(command.toLocal8Bit());
    appendLog(QString("async send command: %1").arg(command.trimmed()));
    return pin ? QString::fromUtf8("메시지를 고정하는 중입니다...")
               : QString::fromUtf8("고정을 해제하는 중입니다...");
}

QString ApplicationUI::toggleChatPinned(const QString &chatId, bool pinned)
{
    const QString trimmed = chatId.trimmed();
    if (trimmed.isEmpty()
            || !m_backend || m_backend->state() == QProcess::NotRunning || !m_authorized) {
        return QString::fromUtf8("대화방을 고정할 수 없습니다.");
    }
    const QString command = QString::fromLatin1("chat_pin %1 %2\n")
            .arg(trimmed, pinned ? QString::fromLatin1("1") : QString::fromLatin1("0"));
    m_backend->write(command.toLocal8Bit());
    appendLog(QString("async send command: %1").arg(command.trimmed()));
    return pinned ? QString::fromUtf8("대화방을 고정하는 중입니다...")
                  : QString::fromUtf8("고정을 해제하는 중입니다...");
}

void ApplicationUI::requestSessions()
{
    if (!m_backend || m_backend->state() == QProcess::NotRunning || !m_authorized) {
        return;
    }
    m_backend->write("sessions\n");
    m_backend->waitForBytesWritten(100);
    appendLog("async send command: sessions");
}

QString ApplicationUI::terminateSession(const QString &sessionId)
{
    const QString trimmed = sessionId.trimmed();
    if (trimmed.isEmpty()) {
        return QString::fromUtf8("세션 정보가 없습니다.");
    }
    if (!m_backend || m_backend->state() == QProcess::NotRunning || !m_authorized) {
        return QString::fromUtf8("텔레그램에 연결 중입니다...");
    }
    const QString command = QString::fromLatin1("terminate_session %1\n").arg(trimmed);
    m_backend->write(command.toLocal8Bit());
    m_backend->waitForBytesWritten(100);
    appendLog(QString::fromLatin1("async send command: terminate_session"));
    return QString::fromUtf8("세션을 종료하는 중입니다...");
}

QString ApplicationUI::setTwoFactorPassword(const QString &oldPassword, const QString &newPassword)
{
    if (newPassword.trimmed().isEmpty()) {
        return QString::fromUtf8("새 비밀번호를 입력해 주세요.");
    }
    if (!m_backend || m_backend->state() == QProcess::NotRunning || !m_authorized) {
        return QString::fromUtf8("텔레그램에 연결 중입니다...");
    }
    const QString command = QString::fromLatin1("set_password64 %1 %2\n")
            .arg(QString::fromLatin1(oldPassword.toUtf8().toBase64().constData()),
                    QString::fromLatin1(newPassword.toUtf8().toBase64().constData()));
    m_backend->write(command.toLocal8Bit());
    appendLog("async send command: set_password64");
    return QString::fromUtf8("2단계 인증 비밀번호를 설정하는 중입니다...");
}

void ApplicationUI::saveDraft(const QString &chatId, const QString &text)
{
    const QString trimmedChatId = chatId.trimmed();
    if (trimmedChatId.isEmpty()
            || !m_backend || m_backend->state() == QProcess::NotRunning || !m_authorized) {
        return;
    }
    const QString body = text.trimmed();
    QString command;
    if (body.isEmpty()) {
        command = QString::fromLatin1("draft64 %1\n").arg(trimmedChatId);
    } else {
        command = QString::fromLatin1("draft64 %1 %2\n")
                .arg(trimmedChatId, QString::fromLatin1(body.toUtf8().toBase64().constData()));
    }
    m_backend->write(command.toLocal8Bit());
    appendLog(QString::fromLatin1("async send command: draft64 %1 len=%2")
            .arg(trimmedChatId).arg(body.length()));
}

QString ApplicationUI::leaveOrDeleteChat(const QString &chatId, const QString &chatType,
        bool deleteForPeer)
{
    const QString trimmed = chatId.trimmed();
    if (trimmed.isEmpty()) {
        return QString::fromUtf8("대화방 정보가 없습니다.");
    }
    if (!m_backend || m_backend->state() == QProcess::NotRunning || !m_authorized) {
        startBackend();
        return QString::fromUtf8("텔레그램에 연결 중입니다...");
    }

    const QString lowered = chatType.toLower();
    const bool isSecret = lowered.contains(QString::fromLatin1("secret"));
    const bool isGroup = lowered.contains(QString::fromLatin1("group"))
            || lowered.contains(QString::fromLatin1("channel"));

    QString command;
    if (isGroup) {
        // leave also deletes the local copy (see the wrapper's leave handler).
        command = QString::fromLatin1("leave %1\n").arg(trimmed);
    } else if (isSecret) {
        // Pass the secret hint so deletion works even before the wrapper's
        // secret-chat map is populated.
        command = QString::fromLatin1("delete_chat %1 secret\n").arg(trimmed);
    } else if (deleteForPeer) {
        command = QString::fromLatin1("delete_chat %1\n").arg(trimmed);
    } else {
        // "keep": delete only our copy (revoke:false).
        command = QString::fromLatin1("delete_chat %1 keep\n").arg(trimmed);
    }
    m_backend->write(command.toLocal8Bit());
    m_backend->waitForBytesWritten(100);
    appendLog(QString::fromLatin1("async send command: %1").arg(command.trimmed()));

    // Drop it locally right away and clear the message cache so it can't be
    // re-cached; if it was the open chat, close out the chat view state.
    removeChatFromList(trimmed);
    QFile::remove(messageCachePathForChat(trimmed));
    if (trimmed == m_currentChatId) {
        m_currentChatId.clear();
        m_currentForumTopicId.clear();
        m_messageModel->clear();
        m_seenMessageIds.clear();
        m_messageCount = 0;
        m_olderCacheLines.clear();
        m_historyRequested = false;
        m_loadingHistory = false;
        m_olderLoadPending = false;
        emit messageCountChanged();
    }
    return isGroup ? QString::fromUtf8("대화방에서 나갔습니다.")
                   : QString::fromUtf8("대화방을 삭제했습니다.");
}

QString ApplicationUI::copyToClipboard(const QString &text)
{
    if (text.isEmpty()) {
        return QString::fromUtf8("복사할 내용이 없습니다.");
    }
    bb::system::Clipboard clipboard;
    clipboard.clear();
    clipboard.insert(QString::fromLatin1("text/plain"), text.toUtf8());
    return QString::fromUtf8("메시지를 복사했습니다.");
}

void ApplicationUI::logUiEvent(const QString &message)
{
#ifdef QT_NO_DEBUG
    Q_UNUSED(message);
#else
    if (uiTraceEnabled()) {
        appendLog(QString::fromLatin1("UI_EVENT %1").arg(message.left(512)));
    }
#endif
}

void ApplicationUI::requestUiTick(int delayMs)
{
    const int clampedDelay = qBound(10, delayMs, 1000);
    QTimer::singleShot(clampedDelay, this, SLOT(onDeferredUiTick()));
}

void ApplicationUI::onDeferredUiTick()
{
    ++m_uiTick;
    emit uiTickChanged();
}

QString ApplicationUI::runCurrentChatAction(const QString &action)
{
    const QString normalized = action.trimmed().toLower();
    if (m_currentChatId.isEmpty()) {
        return QString::fromUtf8("열린 대화방이 없습니다.");
    }
    if (!m_backend || m_backend->state() == QProcess::NotRunning) {
        startBackend();
        return QString::fromUtf8("텔레그램에 연결 중입니다...");
    }
    if (!m_authorized) {
        setStatusText(QString::fromUtf8("로그인이 필요합니다."));
        return QString::fromUtf8("로그인이 필요합니다.");
    }

    QString command;
    QString message;
    if (normalized == QString::fromLatin1("call")) {
        const QString disabled = QString::fromUtf8("통화 기능은 현재 wrapper에서 제외되었습니다.");
        setStatusText(disabled);
        return disabled;
    } else if (normalized == QString::fromLatin1("mute")) {
        command = QString("mute_toggle %1\n").arg(m_currentChatId);
        message = QString::fromUtf8("알림 설정을 바꾸는 중입니다...");
    } else if (normalized == QString::fromLatin1("clear")) {
        command = QString("clear_history %1\n").arg(m_currentChatId);
        message = QString::fromUtf8("대화 기록을 지우는 중입니다...");
    } else if (normalized == QString::fromLatin1("leave")
            || normalized == QString::fromLatin1("delete")) {
        // Leaving/deleting goes through leaveOrDeleteChat() (the QML side
        // calls it directly with the chat type); this path would miss the
        // secret-chat hint and duplicate the local cleanup.
        return QString::fromUtf8("지원하지 않는 대화방 작업입니다.");
    } else if (normalized == QString::fromLatin1("info")) {
        command = QString("chat_info %1\n").arg(m_currentChatId);
        message = QString::fromUtf8("대화방 정보를 새로고침하는 중입니다...");
    } else {
        return QString::fromUtf8("지원하지 않는 대화방 작업입니다.");
    }

    m_backend->write(command.toLocal8Bit());
    if (!m_backend->waitForBytesWritten(100)) {
        const QString error = QString::fromUtf8("대화방 작업 실패: %1").arg(m_backend->errorString());
        appendLog(error);
        setStatusText(error);
        return error;
    }

    appendLog(QString("async send command: %1").arg(command.trimmed()));
    if (normalized == QString::fromLatin1("clear")) {
        m_messageModel->clear();
        m_seenMessageIds.clear();
        m_messageCount = 0;
        emit messageCountChanged();
    }
    setStatusText(message);
    return message;
}

void ApplicationUI::removeChatFromList(const QString &chatId)
{
    const QString trimmed = chatId.trimmed();
    if (trimmed.isEmpty() || !m_chatModel) {
        return;
    }
    for (int i = m_chatModel->size() - 1; i >= 0; --i) {
        if (m_chatModel->value(i).toMap().value(QString::fromLatin1("chatId")).toString() == trimmed) {
            m_chatModel->removeAt(i);
        }
    }
    m_seenChatIds.remove(trimmed);
    m_chatCacheLines.remove(trimmed);
    writeChatCacheLines(m_chatCacheLines);
    m_chatCount = m_chatModel->size();
    appendLog(QString::fromLatin1("chat removed from list chat=%1").arg(trimmed));
}

void ApplicationUI::onDeferredStartup()
{
    startTelegram();
    if (storedNotificationMode() == QString::fromLatin1("private_vps_push")
            && privatePushPairingStatus() != QString::fromLatin1("unpaired")) {
        startWakeChannel();
    }
    applyPushDaemonState();
}

bool ApplicationUI::pushDaemonAppInstalled() const
{
    // The wake daemon is a separate installed app (com.tgxbb10.pushd.*); VPS
    // push can only work if it is present. /apps is world-readable, so a
    // sandboxed app can check directly.
    const QStringList matches = QDir(QString::fromLatin1("/apps"))
            .entryList(QStringList() << QString::fromLatin1("com.tgxbb10.pushd*"),
                    QDir::Dirs | QDir::NoDotAndDotDot);
    return !matches.isEmpty();
}

void ApplicationUI::applyPushDaemonState()
{
    // The wake daemon lives in its own installed app (com.tgxbb10.pushd) so it
    // survives this UI app being closed — a child process would die with our
    // sandbox. We can't exec or kill another app from here, so control is:
    //   ON  -> config written by startWakeChannel + invoke the daemon app
    //          (the daemon's fcntl lock makes a duplicate invoke a no-op)
    //   OFF -> remove the config; the daemon self-exits on its next poll cycle
    const QString configPath =
            QString::fromLatin1("/accounts/1000/shared/misc/TGXBB10/push_daemon.conf");
    // Without the helper app there is nothing to run; treat as "off".
    const bool wantDaemon =
            pushDaemonAppInstalled()
            && storedNotificationMode() == QString::fromLatin1("private_vps_push")
            && privatePushPairingStatus() != QString::fromLatin1("unpaired");

    if (!wantDaemon) {
        if (QFile::exists(configPath)) {
            QFile::remove(configPath);
            appendLog(QString::fromLatin1("push.daemon disabled: config removed, daemon will self-exit"));
        }
        return;
    }

    if (!QFile::exists(configPath)) {
        appendLog(QString::fromLatin1("push.daemon invoke skipped: config missing (pair first)"));
        return;
    }

    static bb::system::InvokeManager pushInvokeManager;
    bb::system::InvokeRequest request;
    request.setTarget(QString::fromLatin1("com.tgxbb10.pushd"));
    request.setAction(QString::fromLatin1("bb.action.START"));
    request.setMimeType(QString::fromLatin1("application/vnd.tgxbb10.pushd"));
    pushInvokeManager.invoke(request);
    appendLog(QString::fromLatin1("push.daemon invoke sent (com.tgxbb10.pushd)"));
}

void ApplicationUI::probeBackendAuthState()
{
    // Ask the wrapper for its auth state (and nudge parameter setup); the
    // replies come back through handleBackendText/handleBackendEvents.
    if (!m_backend || m_backend->state() == QProcess::NotRunning) {
        return;
    }
    m_backend->write("state\n");
    m_backend->write("params\n");
    m_backend->write("state\n");
    m_backend->waitForBytesWritten(100);
}

void ApplicationUI::setBackendPollInterval(int intervalMs)
{
    if (!m_backendPollTimer || intervalMs <= 0 || m_backendPollTimer->interval() == intervalMs) {
        return;
    }
    m_backendPollTimer->setInterval(intervalMs);
    appendLog(QString::fromLatin1("backend poll interval set: %1ms background=%2 idle=%3")
            .arg(intervalMs)
            .arg(m_appBackgrounded ? "yes" : "no")
            .arg(m_backendIdlePolls));
}

void ApplicationUI::updateBackendPollPace(bool sawEvents)
{
    if (sawEvents) {
        m_backendIdlePolls = 0;
        setBackendPollInterval(kBackendPollActiveMs);
        return;
    }

    if (m_backendIdlePolls < 1000000) {
        ++m_backendIdlePolls;
    }

    if (m_appBackgrounded) {
        setBackendPollInterval(kBackendPollBackgroundMs);
    } else if (m_backendIdlePolls >= kBackendPollIdleThreshold) {
        setBackendPollInterval(kBackendPollIdleMs);
    }
}

void ApplicationUI::onAppThumbnail()
{
    m_appBackgrounded = true;
    m_backendIdlePolls = kBackendPollIdleThreshold;
    setBackendPollInterval(kBackendPollBackgroundMs);
    if (m_autoRefreshTimer && m_autoRefreshTimer->isActive()) {
        m_autoRefreshTimer->stop();
    }
    appendLog(QString::fromLatin1("app lifecycle thumbnail: background polling enabled"));
}

void ApplicationUI::onAppFullscreen()
{
    const bool wasBackgrounded = m_appBackgrounded;
    m_appBackgrounded = false;
    m_backendIdlePolls = 0;
    setBackendPollInterval(kBackendPollActiveMs);
    if (m_autoRefreshTimer && !m_autoRefreshTimer->isActive()) {
        m_autoRefreshTimer->start();
    }
    appendLog(QString::fromLatin1("app lifecycle fullscreen: foreground polling enabled"));
    if (wasBackgrounded) {
        onBackendPoll();
        if (!m_currentChatId.isEmpty()) {
            // Messages that arrived while thumbnailed were deliberately not
            // marked read; the user is looking at the chat again now.
            markCurrentChatRead();
        }
    }
}

void ApplicationUI::startBackend()
{
    if (m_backend && m_backend->state() != QProcess::NotRunning) {
        if (!m_authorized) {
            probeBackendAuthState();
        } else {
            requestChatsFromBackend();
        }
        return;
    }

    resetLogs();
    m_backendEventsOffset = 0;
    m_backendReady = false;
    m_chatsRequested = false;
    m_silentChatRefresh = false;
    m_loadingChats = false;
    m_historyRequested = false;
    m_loadingHistory = false;
    m_chatCount = m_chatModel ? m_chatModel->size() : 0;
    m_seenChatIds.clear();
    m_requestedPhotoFileIds.clear();
    m_requestedMediaFileIds.clear();
    m_photoFileSources.clear();
    m_mediaFileSources.clear();
    m_pendingMediaSavePaths.clear();
    loadAvatarSourceCache(&m_photoFileSources);
    if (!m_authorized) {
        setAuthStateKnown(false);
    }
    setStatusText(m_chatCount > 0
            ? QString("Loaded %1 cached chats.").arg(m_chatCount)
            : QString::fromLatin1("Starting Telegram backend..."));

    QStringList packageReport;
    if (!packageFilesReady(&packageReport)) {
        appendLog(packageReport.join(QString::fromLatin1("\n")));
        setStatusText(QString::fromLatin1("Telegram backend files are missing."));
        return;
    }
    appendLog(packageReport.join(QString::fromLatin1("\n")));

    QString dbDir;
    QString filesDir;
    prepareBackendDataDirs(&dbDir, &filesDir);

    QStringList env = QProcess::systemEnvironment();
    QStringList loadedKeys;
    prepareCommonBackendEnvironment(&env, dbDir, filesDir);
    if (!ensureApiEnvironment(&env, &loadedKeys)) {
        setStatusText(QString::fromLatin1("API config could not be prepared."));
        return;
    }
    appendLog(QString("api env keys loaded: %1").arg(loadedKeys.isEmpty() ? QString::fromLatin1("(none)") : loadedKeys.join(QString::fromLatin1(","))));

    if (m_backend) {
        m_backend->deleteLater();
        m_backend = 0;
    }

    m_backend = new QProcess(this);
    connect(m_backend, SIGNAL(started()), this, SLOT(onBackendStarted()));
    connect(m_backend, SIGNAL(readyRead()), this, SLOT(onBackendReadyRead()));
    connect(m_backend, SIGNAL(finished(int,QProcess::ExitStatus)), this, SLOT(onBackendFinished(int,QProcess::ExitStatus)));
    connect(m_backend, SIGNAL(error(QProcess::ProcessError)), this, SLOT(onBackendError(QProcess::ProcessError)));
    m_backend->setWorkingDirectory(QDir::currentPath());
    m_backend->setEnvironment(env);
    m_backend->setProcessChannelMode(QProcess::MergedChannels);
    const QString backendPath = backendProgramPath();
    appendLog(QString("async backend launch: %1").arg(backendPath));
    m_backend->start(backendPath, backendProgramArguments(backendPath), QIODevice::ReadWrite);
    m_backendIdlePolls = 0;
    setBackendPollInterval(m_appBackgrounded ? kBackendPollBackgroundMs : kBackendPollActiveMs);
    if (m_backendPollTimer && !m_backendPollTimer->isActive()) {
        m_backendPollTimer->start();
    }
}

void ApplicationUI::onBackendStarted()
{
    appendLog("async backend started");
    setStatusText(QString::fromUtf8("텔레그램에 연결 중입니다..."));
    if (!m_backend) {
        return;
    }

    writePidToFile(QString::fromLatin1(kWrapperPidFilePath),
            static_cast<qint64>(m_backend->pid()));

    probeBackendAuthState();
    if (m_backendVersionDiagnosticPending) {
        requestBackendVersionFromActiveProcess();
    }
}

void ApplicationUI::requestBackendVersionFromActiveProcess()
{
    if (!m_backend || m_backend->state() == QProcess::NotRunning) {
        appendLog(QString::fromLatin1("backend version diagnostic: no active td_backend process"));
        return;
    }

    m_backend->write("version\n");
    if (!m_backend->waitForBytesWritten(100)) {
        appendLog(QString("backend version diagnostic write warning: %1").arg(m_backend->errorString()));
    } else {
        appendLog(QString::fromLatin1("backend version diagnostic command sent: version"));
    }
}

void ApplicationUI::requestChatsFromBackend(bool showStatus)
{
    if (!m_backend || m_backend->state() == QProcess::NotRunning) {
        startBackend();
        return;
    }

    if (!m_authorized) {
        if (showStatus) {
            setStatusText(QString::fromLatin1("Login is required."));
        }
        probeBackendAuthState();
        return;
    }

    if (m_chatsRequested) {
        if (showStatus) {
            setStatusText(QString::fromLatin1("Loading chats..."));
        }
        return;
    }

    m_chatsRequested = true;
    m_silentChatRefresh = !showStatus;
    m_loadingChats = true;
    if (showStatus) {
        setStatusText(QString::fromLatin1("Loading chats..."));
    }
    m_backend->write("chats\n");
    if (!m_backend->waitForBytesWritten(100)) {
        appendLog(QString("async chats write warning: %1").arg(m_backend->errorString()));
    } else {
        appendLog("async send command: chats");
    }
}

void ApplicationUI::requestHistoryFromBackend(const QString &chatId, bool clear)
{
    if (chatId.trimmed().isEmpty()) {
        setStatusText(QString::fromLatin1("Chat id is missing."));
        return;
    }

    if (!m_backend || m_backend->state() == QProcess::NotRunning) {
        startBackend();
        return;
    }

    if (!m_authorized) {
        setStatusText(QString::fromLatin1("Login is required."));
        probeBackendAuthState();
        return;
    }

    if (m_historyRequested && m_currentChatId == chatId) {
        setStatusText(QString::fromLatin1("Loading chat history..."));
        return;
    }

    m_historyRequested = true;
    m_loadingHistory = true;
    setStatusText(QString::fromLatin1("Loading chat history..."));

    const QString command = !m_currentForumTopicId.isEmpty() && m_currentChatId == chatId
            ? QString("open_topic %1 %2 50\n").arg(chatId, m_currentForumTopicId)
            : (clear
                    ? QString("open %1\n").arg(chatId)
                    : QString("history %1 50\n").arg(chatId));
    m_backend->write(command.toLocal8Bit());
    if (!m_backend->waitForBytesWritten(100)) {
        appendLog(QString("async history write warning: %1").arg(m_backend->errorString()));
    } else {
        appendLog(QString("async send command: %1").arg(command.trimmed()));
    }
}

void ApplicationUI::markCurrentChatRead()
{
    markCurrentChatReadAtMessage(latestMessageIdInModel(m_messageModel, m_currentChatId));
}

void ApplicationUI::markCurrentChatReadAtMessage(const QString &messageId)
{
    if (m_appBackgrounded) {
        // A chat left open while the app is thumbnailed must not mark newly
        // arriving messages as read — the user isn't looking at them, but the
        // sender would see read receipts. onAppFullscreen() catches up.
        return;
    }
    const QString trimmedMessageId = messageId.trimmed();
    if (m_currentChatId.isEmpty() || trimmedMessageId.isEmpty()
            || trimmedMessageId.startsWith(QLatin1Char('-'))) {
        return;
    }

    // Only zero the chat-list badge for a whole-chat read. Reading one forum
    // topic must not blank the group's badge (other topics may be unread) —
    // that made it flicker to 0 and back when the server's real count arrived.
    if (m_currentForumTopicId.isEmpty()) {
        updateChatUnreadText(m_chatModel, m_currentChatId, QString());
    }
    if (!m_backend || m_backend->state() == QProcess::NotRunning || !m_authorized) {
        return;
    }

    // Forum-topic reads need the forum-topic message source or TDLib keeps
    // the topic (and thus the chat) unread.
    const QString command = m_currentForumTopicId.isEmpty()
            ? QString::fromLatin1("read %1 %2\n").arg(m_currentChatId, trimmedMessageId)
            : QString::fromLatin1("read %1 %2 topic\n").arg(m_currentChatId, trimmedMessageId);
    m_backend->write(command.toLocal8Bit());
    if (!m_backend->waitForBytesWritten(50)) {
        appendLog(QString::fromLatin1("async read write warning: %1").arg(m_backend->errorString()));
    } else {
        appendLog(QString::fromLatin1("async send command: %1").arg(command.trimmed()));
    }
}

void ApplicationUI::onBackendReadyRead()
{
    if (!m_backend) {
        return;
    }

    const QString text = QString::fromLocal8Bit(m_backend->readAll());
    if (!text.isEmpty()) {
        handleBackendText(text);
    }

    onBackendPoll();
}

void ApplicationUI::onBackendPoll()
{
    if (!m_backend || m_backend->state() == QProcess::NotRunning) {
        return;
    }

    const QString eventsText = readTextFileFromOffset(QString::fromLatin1(kBackendEventsPath), &m_backendEventsOffset);
    const bool sawEvents = !eventsText.isEmpty();
    if (sawEvents) {
        handleBackendEvents(eventsText);
    }
    updateBackendPollPace(sawEvents);
}

void ApplicationUI::onAutoRefresh()
{
    if (m_appBackgrounded) {
        return;
    }
    if (!m_authorized) {
        return;
    }
    if (!m_currentChatId.isEmpty()) {
        return;
    }
    if (m_chatsRequested || m_loadingChats) {
        return;
    }

    requestChatsFromBackend(false);
}

void ApplicationUI::onBackendFinished(int exitCode, QProcess::ExitStatus exitStatus)
{
    appendLog(QString("async td_backend finished exitCode=%1 exitStatus=%2")
            .arg(exitCode)
            .arg(exitStatusName(exitStatus)));
    m_backendReady = false;
    m_chatsRequested = false;
    m_silentChatRefresh = false;
    m_loadingChats = false;
    m_historyRequested = false;
    m_loadingHistory = false;
    m_olderLoadPending = false;
    if (m_backendPollTimer) {
        m_backendPollTimer->stop();
    }
    if (exitStatus == QProcess::CrashExit) {
        setAuthStateKnown(true);
        setStatusText(QString::fromLatin1("Telegram backend crashed."));
    } else if (m_authorized && m_chatCount > 0) {
        setStatusText(QString("Loaded %1 chats.").arg(m_chatCount));
    } else if (!m_authorized) {
        setAuthStateKnown(true);
        setStatusText(QString::fromLatin1("Login is required."));
    }
}

void ApplicationUI::onBackendError(QProcess::ProcessError error)
{
    Q_UNUSED(error);
    const QString message = m_backend
            ? QString("Telegram backend error: %1").arg(m_backend->errorString())
            : QString::fromLatin1("Telegram backend error.");
    appendLog(message);
    setAuthStateKnown(true);
    setStatusText(message);
}

QString ApplicationUI::loadChats()
{
    refreshChats();
    return m_statusText;

    resetLogs();
    m_chatModel->clear();

    appendLog("TGXBB10 chat list load");
    appendLog(QString("launcher build: %1 %2").arg(QString::fromLatin1(__DATE__)).arg(QString::fromLatin1(__TIME__)));
    appendLog(QString("cwd: %1").arg(QDir::currentPath()));

    QStringList packageReport;
    if (!packageFilesReady(&packageReport)) {
        appendLog(packageReport.join(QString::fromLatin1("\n")));
        appendLog("RESULT: FAIL_PACKAGE_INCOMPLETE");
        return QString::fromLatin1("Telegram backend files are missing.");
    }
    appendLog(packageReport.join(QString::fromLatin1("\n")));

    QString dbDir;
    QString filesDir;
    prepareBackendDataDirs(&dbDir, &filesDir);
    appendLog(QString("db dir: %1").arg(dbDir));
    appendLog(QString("files dir: %1").arg(filesDir));

    QStringList env = QProcess::systemEnvironment();
    QStringList loadedKeys;
    prepareCommonBackendEnvironment(&env, dbDir, filesDir);
    if (!ensureApiEnvironment(&env, &loadedKeys)) {
        appendLog("RESULT: FAIL_API_CONFIG_WRITE");
        return QString::fromLatin1("API config could not be prepared.");
    }
    appendLog(QString("api env keys loaded: %1").arg(loadedKeys.isEmpty() ? QString::fromLatin1("(none)") : loadedKeys.join(QString::fromLatin1(","))));

    QProcess backend;
    const QString backendPath = backendProgramPath();
    const QString backendName = backendProgramName(backendPath);
    backend.setWorkingDirectory(QDir::currentPath());
    backend.setEnvironment(env);
    backend.setProcessChannelMode(QProcess::MergedChannels);
    backend.start(backendPath, backendProgramArguments(backendPath), QIODevice::ReadWrite);
    if (!backend.waitForStarted(5000)) {
        appendLog(QString("%1 start failed: %2").arg(backendName, backend.errorString()));
        appendLog("RESULT: FAIL_BACKEND_START");
        return QString::fromLatin1("Telegram backend did not start.");
    }

    QByteArray output;
    QTime timer;
    timer.start();
    bool ready = false;
    bool waitingForLogin = false;
    bool failed = false;

    appendLog(QString("%1 started").arg(backendName));
    backend.write("state\n");
    backend.write("params\n");
    backend.write("state\n");
    backend.waitForBytesWritten(3000);

    while (timer.elapsed() < 25000) {
        if (backend.waitForReadyRead(300)) {
            output += backend.readAll();
            const QString text = QString::fromLocal8Bit(output)
                    + QString::fromLatin1("\n")
                    + readTextFile(QString::fromLatin1(kBackendEventsPath));
            if (textHasAuthReady(text)) {
                ready = true;
                break;
            }
            if (textHasAuthWait(text)) {
                waitingForLogin = true;
                break;
            }
            if (textHasBackendFailure(text)) {
                failed = true;
                break;
            }
        }
        if (backend.state() == QProcess::NotRunning) {
            failed = true;
            break;
        }
    }

    appendLog(QString("auth ready before chats: %1").arg(ready ? "yes" : "no"));
    appendLog(QString("auth waiting login before chats: %1").arg(waitingForLogin ? "yes" : "no"));

    bool chatsRequested = false;
    bool chatsEnded = false;
    if (ready && !failed && backend.state() != QProcess::NotRunning) {
        backend.write("chats\n");
        if (backend.waitForBytesWritten(3000)) {
            chatsRequested = true;
            appendLog("send command: chats");
        } else {
            appendLog(QString("chats command write warning: %1").arg(backend.errorString()));
        }
    }

    timer.restart();
    while (chatsRequested && !failed && timer.elapsed() < 45000) {
        if (backend.waitForReadyRead(500)) {
            output += backend.readAll();
        }

        const QString text = QString::fromLocal8Bit(output)
                + QString::fromLatin1("\n")
                + readTextFile(QString::fromLatin1(kBackendEventsPath));
        if (text.contains(QString::fromLatin1("\"type\":\"chats_end\""))
                || text.contains(QString::fromLatin1("\"type\": \"chats_end\""))) {
            chatsEnded = true;
            break;
        }
        if (text.contains(QString::fromLatin1("ERR chats not_ready"))
                || textHasBackendFailure(text)) {
            failed = true;
            break;
        }
        if (backend.state() == QProcess::NotRunning) {
            failed = true;
            break;
        }
    }

    output += backend.readAll();
    stopBackend(&backend);

    const QString backendText = QString::fromLocal8Bit(output);
    const QString eventsText = readTextFile(QString::fromLatin1(kBackendEventsPath));
    const QString combined = backendText + QString::fromLatin1("\n") + eventsText;
    const int chatCount = appendChatRowsFromText(m_chatModel, combined);

    appendLog(QString("chats command requested: %1").arg(chatsRequested ? "yes" : "no"));
    appendLog(QString("chats end signal: %1").arg(chatsEnded ? "yes" : "no"));
    appendLog(QString("chat rows parsed: %1").arg(chatCount));
    appendLog(QString("td_backend exitCode=%1 exitStatus=%2")
            .arg(backend.exitCode())
            .arg(exitStatusName(backend.exitStatus())));
    appendLog("BACKEND_OUTPUT_BEGIN");
    appendLog(backendText.isEmpty() ? QString::fromLatin1("(empty)") : backendText);
    appendLog("BACKEND_OUTPUT_END");
    appendLog("BACKEND_EVENTS_BEGIN");
    appendLog(eventsText.isEmpty() ? QString::fromLatin1("(empty)") : eventsText);
    appendLog("BACKEND_EVENTS_END");

    if (!ready || waitingForLogin) {
        appendLog("RESULT: NEED_LOGIN");
        return QString::fromLatin1("Login is required.");
    }
    if (failed) {
        appendLog("RESULT: FAIL_CHATS");
        return QString::fromLatin1("Could not load chats. Check tdlib_smoke.log.");
    }
    if (!chatsRequested) {
        appendLog("RESULT: FAIL_CHATS_NOT_REQUESTED");
        return QString::fromLatin1("Chats were not requested.");
    }
    if (chatCount <= 0) {
        appendLog("RESULT: CHATS_EMPTY_OR_PENDING");
        return QString::fromLatin1("No chats received yet.");
    }

    appendLog("RESULT: CHATS_LOADED");
    return QString("Loaded %1 chats.").arg(chatCount);
}
