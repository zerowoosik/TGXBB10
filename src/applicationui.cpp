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

using namespace bb::cascades;

namespace {
const char *kLogDir = "/accounts/1000/shared/misc/TGXBB10";
const char *kAppPidFilePath = "/accounts/1000/shared/misc/TGXBB10/tgxbb10_app.pid";
const char *kWrapperPidFilePath = "/accounts/1000/shared/misc/TGXBB10/tdlib_wrapper.pid";
const char *kLogPath = "/accounts/1000/shared/misc/TGXBB10/tdlib_smoke.log";
const char *kExportLogDir = "/accounts/1000/shared/documents";
const char *kExportLogPath = "/accounts/1000/shared/documents/tdlib_smoke.log";
const char *kTdlibWrapperLogPath = "/accounts/1000/shared/misc/TGXBB10/tdlib_wrapper.log";
const char *kTdlibWrapperExportLogPath = "/accounts/1000/shared/documents/tdlib_wrapper.log";
const char *kBackendEventsPath = "/accounts/1000/shared/misc/TGXBB10/backend_events.jsonl";
const char *kChatCachePath = "/accounts/1000/shared/misc/TGXBB10/chat_cache.jsonl";
const char *kAvatarSourceCachePath = "/accounts/1000/shared/misc/TGXBB10/avatar_sources.tsv";
const char *kTdlibLogPath = "/accounts/1000/shared/misc/TGXBB10/tdlib.log";
const char *kTdlibMirrorLogPath = "/accounts/1000/shared/documents/tgxbb10_tdlib.log";
const char *kTdlibInternalLogPath = "/accounts/1000/shared/misc/TGXBB10/tdlib_internal.log";
const char *kTdlibInternalMirrorLogPath = "/accounts/1000/shared/documents/tdlib_internal.log";
const char *kTgxApiEnvPath = "/accounts/1000/shared/misc/TGXBB10/tg_api.env";
const char *kTbbxApiEnvPath = "/accounts/1000/shared/misc/bb10-telegram-client/tg_api.env";
const char *kContactSyncPreferencePath = "/accounts/1000/shared/misc/TGXBB10/contact_sync.pref";
const char *kDefaultApiId = "37717856";
const char *kDefaultApiHash = "60a867a49f1d55632f85afcb24b591e1";
const int kBackendPollActiveMs = 300;
const int kBackendPollIdleMs = 1500;
const int kBackendPollBackgroundMs = 5000;
const int kBackendPollIdleThreshold = 10;
const int kMaxAlbumItems = 10;
const int kMediaThumbSize = 96;
const char *kNotificationSettingsOrg = "TGXBB10";
const char *kNotificationSettingsApp = "TelegramXBB10";
const char *kNotificationModeKey = "notifications/mode";
const char *kPrivatePushVpsUrlKey = "notifications/privatePushVpsUrl";
const char *kPrivatePushDeviceIdKey = "notifications/privatePushDeviceId";
const char *kPrivatePushDeviceSecretKey = "notifications/privatePushDeviceSecret";
const char *kPrivatePushSimplePushEndpointKey = "notifications/simplePushEndpoint";
const char *kPrivatePushWakeWebSocketUrlKey = "notifications/wakeWebSocketUrl";
const char *kPrivatePushTransportKey = "notifications/privatePushTransport";
const char *kPrivatePushHeartbeatSecondsKey = "notifications/privatePushHeartbeatSeconds";
const char *kWakeConnectionStateKey = "notifications/wakeConnectionState";
const char *kWakeLastAckKey = "notifications/wakeLastAck";
const char *kWakeLastErrorKey = "notifications/wakeLastError";
const char *kWakeReconnectBackoffSecondsKey = "notifications/wakeReconnectBackoffSeconds";
const char *kSimplePushRegistrationStatusKey = "notifications/simplePushRegistrationStatus";
const char *kLastWakeTimeKey = "notifications/lastWakeTime";
const char *kLastTelegramSyncTimeKey = "notifications/lastTelegramSyncTime";
const char *kLastNotificationErrorKey = "notifications/lastNotificationError";
const char *kNotificationDedupWindowDaysKey = "notifications/dedupWindowDays";
const char *kNotificationDedupMaxEntriesKey = "notifications/dedupMaxEntries";
const char *kPpsNotifyControlPath = "/pps/services/notify/control";
const char *kPpsNotifyMessage = "msg::notify";
const char *kPpsNotifyTarget = "com.tgxbb10.tdlibtest";
const char *kPpsNotifyTargetAction = "bb.action.OPEN";
const int kDefaultPrivatePushHeartbeatSeconds = 300;
const int kDefaultDedupWindowDays = 14;
const int kDefaultDedupMaxEntries = 2000;
const int kWakeBackoffSeconds[] = { 5, 30, 120, 300 };
const int kAvatarSize = 86;

QString photoThumbSourceKey(int index);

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

QString backendLibraryPath()
{
    return QString::fromLatin1("app/native/gcc9-runtime/tdlib-gcc9/lib:app/native:app/native/gcc9-runtime:app/native/lib:/usr/lib/qt4/lib");
}

QString backendProgramPath()
{
    const QString wrapperPath = QString::fromLatin1("app/native/gcc9-runtime/tdlib_wrapper");
    if (QFile::exists(wrapperPath)) {
        return wrapperPath;
    }
    return QString::fromLatin1("app/native/td_backend");
}

QStringList backendProgramArguments(const QString &programPath)
{
    QStringList args;
    if (programPath.endsWith(QString::fromLatin1("/tdlib_wrapper"))) {
        args << QString::fromLatin1("--backend-lite");
    }
    return args;
}

QString backendProgramName(const QString &programPath)
{
    return programPath.endsWith(QString::fromLatin1("/tdlib_wrapper"))
            ? QString::fromLatin1("tdlib_wrapper")
            : QString::fromLatin1("td_backend");
}

class SmsCodeRequestThread : public QThread
{
public:
    SmsCodeRequestThread(const ApplicationUI *app, const QString &phoneNumber)
        : m_app(app)
        , m_phoneNumber(phoneNumber)
    {
    }

    QString result() const
    {
        return m_result;
    }

protected:
    virtual void run()
    {
        m_result = m_app->requestSmsCode(m_phoneNumber);
    }

private:
    const ApplicationUI *m_app;
    QString m_phoneNumber;
    QString m_result;
};

class ResendAuthCodeThread : public QThread
{
public:
    explicit ResendAuthCodeThread(const ApplicationUI *app)
        : m_app(app)
    {
    }

    QString result() const
    {
        return m_result;
    }

protected:
    virtual void run()
    {
        m_result = m_app->resendAuthCode();
    }

private:
    const ApplicationUI *m_app;
    QString m_result;
};

bool ensureAppDataDir(QString *error)
{
    const QString path = QString::fromLatin1(kLogDir);
    QDir dir;
    if (!dir.mkpath(path)) {
        if (error) {
            *error = QString::fromLatin1("mkpath failed: ") + path;
        }
        return false;
    }

    QFileInfo info(path);
    if (!info.exists() || !info.isDir()) {
        if (error) {
            *error = QString::fromLatin1("not a directory: ") + path;
        }
        return false;
    }

    return true;
}

bool verifyAppDataDirWritable(QString *error)
{
    if (!ensureAppDataDir(error)) {
        return false;
    }

    const QString probePath = QDir(QString::fromLatin1(kLogDir)).absoluteFilePath(QString::fromLatin1(".write_probe"));
    QFile probe(probePath);
    if (!probe.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        if (error) {
            *error = QString::fromLatin1("write probe failed: ") + probe.errorString();
        }
        return false;
    }
    probe.write("ok\n");
    probe.flush();
    probe.close();
    QFile::remove(probePath);
    return true;
}

void ensureLogDir()
{
    QString ignoredError;
    ensureAppDataDir(&ignoredError);
    QDir().mkpath(QString::fromLatin1(kExportLogDir));
}

void appendLogPath(const char *path, const QString &line)
{
    QFile file(QString::fromLatin1(path));
    if (!file.open(QIODevice::Append | QIODevice::Text)) {
        return;
    }

    QTextStream stream(&file);
    stream << line << "\n";
    stream.flush();
    file.flush();
}

void appendLog(const QString &line)
{
    ensureLogDir();
    appendLogPath(kLogPath, line);
    appendLogPath(kExportLogPath, line);
}

void appendTdlibWrapperLog(const QString &line)
{
    ensureLogDir();
    appendLogPath(kTdlibWrapperLogPath, line);
    appendLogPath(kTdlibWrapperExportLogPath, line);
}

void resetLogs()
{
    ensureLogDir();
    QFile::remove(QString::fromLatin1(kLogPath));
    QFile::remove(QString::fromLatin1(kExportLogPath));
    QFile::remove(QString::fromLatin1(kBackendEventsPath));
    QFile::remove(QString::fromLatin1(kTdlibLogPath));
    QFile::remove(QString::fromLatin1(kTdlibMirrorLogPath));
    QFile::remove(QString::fromLatin1(kTdlibInternalLogPath));
    QFile::remove(QString::fromLatin1(kTdlibInternalMirrorLogPath));

    QFile logFile(QString::fromLatin1(kLogPath));
    if (logFile.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        logFile.close();
    }

    QFile exportLogFile(QString::fromLatin1(kExportLogPath));
    if (exportLogFile.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        exportLogFile.close();
    }
}

void resetTdlibWrapperLogs()
{
    ensureLogDir();
    QFile::remove(QString::fromLatin1(kTdlibWrapperLogPath));
    QFile::remove(QString::fromLatin1(kTdlibWrapperExportLogPath));

    QFile logFile(QString::fromLatin1(kTdlibWrapperLogPath));
    if (logFile.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        logFile.close();
    }

    QFile exportLogFile(QString::fromLatin1(kTdlibWrapperExportLogPath));
    if (exportLogFile.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        exportLogFile.close();
    }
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

void setEnvironmentValue(QStringList *env, const QString &key, const QString &value)
{
    const QString prefix = key + "=";
    for (int i = env->count() - 1; i >= 0; --i) {
        if (env->at(i).startsWith(prefix)) {
            env->removeAt(i);
        }
    }
    env->append(prefix + value);
}

QString environmentValue(const QStringList &env, const QString &key)
{
    const QString prefix = key + "=";
    for (int i = 0; i < env.count(); ++i) {
        if (env.at(i).startsWith(prefix)) {
            return env.at(i).mid(prefix.length());
        }
    }
    return QString();
}

QString cleanEnvValue(QString value)
{
    value = value.trimmed();
    if ((value.startsWith('"') && value.endsWith('"'))
            || (value.startsWith('\'') && value.endsWith('\''))) {
        value = value.mid(1, value.length() - 2);
    }
    return value;
}

bool loadEnvFile(QStringList *env, const QString &path, QStringList *loadedKeys)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        appendLog(QString("env file skip: %1").arg(path));
        return false;
    }

    appendLog(QString("env file load: %1").arg(path));
    while (!file.atEnd()) {
        QString line = QString::fromLocal8Bit(file.readLine()).trimmed();
        if (line.isEmpty() || line.startsWith('#')) {
            continue;
        }
        if (line.startsWith(QString::fromLatin1("export "))) {
            line = line.mid(7).trimmed();
        }
        const int eq = line.indexOf('=');
        if (eq <= 0) {
            continue;
        }

        const QString key = line.left(eq).trimmed();
        const QString value = cleanEnvValue(line.mid(eq + 1));
        if (key.isEmpty()) {
            continue;
        }

        setEnvironmentValue(env, key, value);
        if (loadedKeys && !loadedKeys->contains(key)) {
            loadedKeys->append(key);
        }
    }
    return true;
}

QString normalizePhoneNumber(QString phone)
{
    phone = phone.trimmed();
    phone.remove(' ');
    phone.remove('-');
    phone.remove('(');
    phone.remove(')');
    if (phone.startsWith(QString::fromLatin1("00"))) {
        phone = QString::fromLatin1("+") + phone.mid(2);
    }
    return phone;
}

bool isDecimalNumber(const QString &value)
{
    if (value.isEmpty()) {
        return false;
    }
    for (int i = 0; i < value.length(); ++i) {
        if (!value.at(i).isDigit()) {
            return false;
        }
    }
    return true;
}

bool isApiHashValue(const QString &value)
{
    if (value.length() != 32) {
        return false;
    }
    for (int i = 0; i < value.length(); ++i) {
        const QChar ch = value.at(i);
        const bool ok = ch.isDigit()
                || (ch >= QLatin1Char('a') && ch <= QLatin1Char('f'))
                || (ch >= QLatin1Char('A') && ch <= QLatin1Char('F'));
        if (!ok) {
            return false;
        }
    }
    return true;
}

QString normalizedNotificationMode(const QString &mode)
{
    const QString value = mode.trimmed().toLower();
    if (value == QString::fromLatin1("private_vps_push")
            || value == QString::fromLatin1("tbbx_local")) {
        return value;
    }
    return QString();
}

QString storedNotificationMode()
{
    QSettings settings(QString::fromLatin1(kNotificationSettingsOrg),
            QString::fromLatin1(kNotificationSettingsApp));
    const QString stored = normalizedNotificationMode(
            settings.value(QString::fromLatin1(kNotificationModeKey),
                    QString::fromLatin1("tbbx_local")).toString());
    if (stored.isEmpty()) {
        return QString::fromLatin1("tbbx_local");
    }
    return stored;
}

QString storedString(const char *key, const QString &fallback = QString())
{
    QSettings settings(QString::fromLatin1(kNotificationSettingsOrg),
            QString::fromLatin1(kNotificationSettingsApp));
    return settings.value(QString::fromLatin1(key), fallback).toString();
}

int storedInt(const char *key, int fallback)
{
    QSettings settings(QString::fromLatin1(kNotificationSettingsOrg),
            QString::fromLatin1(kNotificationSettingsApp));
    return settings.value(QString::fromLatin1(key), fallback).toInt();
}

void writeSetting(const char *key, const QVariant &value)
{
    QSettings settings(QString::fromLatin1(kNotificationSettingsOrg),
            QString::fromLatin1(kNotificationSettingsApp));
    settings.setValue(QString::fromLatin1(key), value);
    settings.sync();
}

void removeSetting(const char *key)
{
    QSettings settings(QString::fromLatin1(kNotificationSettingsOrg),
            QString::fromLatin1(kNotificationSettingsApp));
    settings.remove(QString::fromLatin1(key));
    settings.sync();
}

void clearPrivatePushCredentialSettings()
{
    removeSetting(kPrivatePushDeviceIdKey);
    removeSetting(kPrivatePushDeviceSecretKey);
    removeSetting(kPrivatePushSimplePushEndpointKey);
    removeSetting(kPrivatePushWakeWebSocketUrlKey);
    writeSetting(kSimplePushRegistrationStatusKey, QString::fromLatin1("not_registered"));
}

bool hasUnsafeControlOrSpace(const QString &value)
{
    for (int i = 0; i < value.length(); ++i) {
        const QChar ch = value.at(i);
        if (ch.isSpace() || ch.unicode() < 0x20) {
            return true;
        }
    }
    return false;
}

bool isSafeSecretValue(const QString &secret)
{
    return secret.length() >= 16
            && secret.length() <= 512
            && !hasUnsafeControlOrSpace(secret);
}

bool isSafePairingCode(const QString &pairingCode)
{
    return !pairingCode.isEmpty()
            && pairingCode.length() <= 128
            && !hasUnsafeControlOrSpace(pairingCode);
}

bool isExpiredOrInvalidPairingCode(const QString &pairingCode)
{
    const QString value = pairingCode.trimmed().toLower();
    return value == QString::fromLatin1("expired")
            || value == QString::fromLatin1("invalid")
            || value.startsWith(QString::fromLatin1("expired_"))
            || value.startsWith(QString::fromLatin1("invalid_"));
}

bool skipJsonWhitespace(const QString &json, int *pos, QString *error)
{
    while (*pos < json.length()) {
        const QChar ch = json.at(*pos);
        if (ch == QLatin1Char(' ')
                || ch == QLatin1Char('\t')
                || ch == QLatin1Char('\n')
                || ch == QLatin1Char('\r')) {
            ++(*pos);
            continue;
        }
        if (ch.unicode() < 0x20) {
            if (error) {
                *error = QString::fromLatin1("control character outside string");
            }
            return false;
        }
        break;
    }
    return true;
}

bool parseJsonStringToken(const QString &json, int *pos, QString *value, QString *error)
{
    if (*pos >= json.length() || json.at(*pos) != QLatin1Char('"')) {
        if (error) {
            *error = QString::fromLatin1("expected string");
        }
        return false;
    }

    ++(*pos);
    QString parsed;
    while (*pos < json.length()) {
        const QChar ch = json.at(*pos);
        ++(*pos);

        if (ch == QLatin1Char('"')) {
            if (value) {
                *value = parsed;
            }
            return true;
        }
        if (ch == QLatin1Char('\\')) {
            if (*pos >= json.length()) {
                if (error) {
                    *error = QString::fromLatin1("unterminated escape");
                }
                return false;
            }
            const QChar escaped = json.at(*pos);
            ++(*pos);
            if (escaped == QLatin1Char('"')
                    || escaped == QLatin1Char('\\')
                    || escaped == QLatin1Char('/')) {
                parsed += escaped;
            } else if (escaped == QLatin1Char('b')) {
                parsed += QLatin1Char('\b');
            } else if (escaped == QLatin1Char('f')) {
                parsed += QLatin1Char('\f');
            } else if (escaped == QLatin1Char('n')) {
                parsed += QLatin1Char('\n');
            } else if (escaped == QLatin1Char('r')) {
                parsed += QLatin1Char('\r');
            } else if (escaped == QLatin1Char('t')) {
                parsed += QLatin1Char('\t');
            } else {
                if (error) {
                    *error = QString::fromLatin1("unsupported escape in string");
                }
                return false;
            }
            continue;
        }
        if (ch.unicode() < 0x20) {
            if (error) {
                *error = QString::fromLatin1("control character in string");
            }
            return false;
        }
        parsed += ch;
    }

    if (error) {
        *error = QString::fromLatin1("unterminated string");
    }
    return false;
}

bool parseStrictFlatJsonObject(const QString &json, QMap<QString, QString> *fields, QString *error)
{
    if (fields) {
        fields->clear();
    }

    int pos = 0;
    if (!skipJsonWhitespace(json, &pos, error)) {
        return false;
    }
    if (pos >= json.length() || json.at(pos) != QLatin1Char('{')) {
        if (error) {
            *error = QString::fromLatin1("expected object");
        }
        return false;
    }
    ++pos;

    if (!skipJsonWhitespace(json, &pos, error)) {
        return false;
    }
    if (pos < json.length() && json.at(pos) == QLatin1Char('}')) {
        ++pos;
        if (!skipJsonWhitespace(json, &pos, error)) {
            return false;
        }
        if (pos == json.length()) {
            return true;
        }
        if (error) {
            *error = QString::fromLatin1("trailing garbage after object");
        }
        return false;
    }

    while (pos < json.length()) {
        QString key;
        if (!parseJsonStringToken(json, &pos, &key, error)) {
            return false;
        }
        if (!skipJsonWhitespace(json, &pos, error)) {
            return false;
        }
        if (pos >= json.length() || json.at(pos) != QLatin1Char(':')) {
            if (error) {
                *error = QString::fromLatin1("missing ':' after field: %1").arg(key);
            }
            return false;
        }
        ++pos;
        if (!skipJsonWhitespace(json, &pos, error)) {
            return false;
        }

        QString value;
        if (!parseJsonStringToken(json, &pos, &value, error)) {
            if (error && !key.isEmpty()) {
                *error = QString::fromLatin1("field is not a string: %1").arg(key);
            }
            return false;
        }
        if (fields) {
            fields->insert(key, value);
        }

        if (!skipJsonWhitespace(json, &pos, error)) {
            return false;
        }
        if (pos >= json.length()) {
            if (error) {
                *error = QString::fromLatin1("unterminated object");
            }
            return false;
        }
        if (json.at(pos) == QLatin1Char(',')) {
            ++pos;
            if (!skipJsonWhitespace(json, &pos, error)) {
                return false;
            }
            if (pos < json.length() && json.at(pos) == QLatin1Char('}')) {
                if (error) {
                    *error = QString::fromLatin1("trailing comma after field: %1").arg(key);
                }
                return false;
            }
            continue;
        }
        if (json.at(pos) == QLatin1Char('}')) {
            ++pos;
            if (!skipJsonWhitespace(json, &pos, error)) {
                return false;
            }
            if (pos == json.length()) {
                return true;
            }
            if (error) {
                *error = QString::fromLatin1("trailing garbage after object");
            }
            return false;
        }
        if (error) {
            *error = QString::fromLatin1("expected ',' or '}' after field: %1").arg(key);
        }
        return false;
    }

    if (error) {
        *error = QString::fromLatin1("unterminated object");
    }
    return false;
}

bool jsonStringField(const QMap<QString, QString> &fields,
        const QString &key,
        bool required,
        QString *value,
        QString *error)
{
    if (!fields.contains(key)) {
        if (required && error) {
            *error = QString::fromLatin1("missing field: %1").arg(key);
        }
        return false;
    }
    if (value) {
        *value = fields.value(key);
    }
    return true;
}

QString maskedSecret(const QString &secret)
{
    if (secret.isEmpty()) {
        return QString::fromLatin1("missing");
    }
    return QString::fromLatin1("<redacted len=%1>").arg(secret.length());
}

QString urlSummary(const QString &url)
{
    const QUrl parsed(url);
    return QString::fromLatin1("scheme=%1 host=%2 path_len=%3")
            .arg(parsed.scheme().toLower())
            .arg(parsed.host().isEmpty() ? QString::fromLatin1("<invalid>") : parsed.host())
            .arg(parsed.path().length());
}

QString privatePushPairingFailure(const QString &error)
{
    writeSetting(kLastNotificationErrorKey, error.left(256));
    appendLog(QString::fromLatin1("push.settings mock_pair result=fail error=%1")
            .arg(error.left(160)));
    return error;
}

QString jsonEscaped(QString value)
{
    value = value.left(180);
    QString escaped;
    escaped.reserve(value.length() + 16);
    for (int i = 0; i < value.length(); ++i) {
        const QChar ch = value.at(i);
        if (ch == QLatin1Char('\\')) {
            escaped += QString::fromLatin1("\\\\");
        } else if (ch == QLatin1Char('"')) {
            escaped += QString::fromLatin1("\\\"");
        } else if (ch == QLatin1Char('\n')) {
            escaped += QString::fromLatin1("\\n");
        } else if (ch == QLatin1Char('\r')) {
            escaped += QString::fromLatin1("\\r");
        } else if (ch == QLatin1Char('\t')) {
            escaped += QString::fromLatin1("\\t");
        } else if (ch.unicode() < 0x20) {
            escaped += QString::fromLatin1("\\u%1")
                    .arg(ch.unicode(), 4, 16, QLatin1Char('0'));
        } else {
            escaped += ch;
        }
    }
    return escaped;
}

QString jsonEscapedFull(const QString &value)
{
    QString escaped;
    escaped.reserve(value.length() + 16);
    for (int i = 0; i < value.length(); ++i) {
        const QChar ch = value.at(i);
        if (ch == QLatin1Char('\\')) {
            escaped += QString::fromLatin1("\\\\");
        } else if (ch == QLatin1Char('"')) {
            escaped += QString::fromLatin1("\\\"");
        } else if (ch == QLatin1Char('\n')) {
            escaped += QString::fromLatin1("\\n");
        } else if (ch == QLatin1Char('\r')) {
            escaped += QString::fromLatin1("\\r");
        } else if (ch == QLatin1Char('\t')) {
            escaped += QString::fromLatin1("\\t");
        } else if (ch.unicode() < 0x20) {
            escaped += QString::fromLatin1("\\u%1")
                    .arg(ch.unicode(), 4, 16, QLatin1Char('0'));
        } else {
            escaped += ch;
        }
    }
    return escaped;
}

QString jsonPair(const QString &name, const QString &value)
{
    return QString::fromLatin1("\"%1\":\"%2\"")
            .arg(name, jsonEscaped(value));
}

QString localNotificationPayload()
{
    QStringList pairs;
    pairs << jsonPair(QString::fromLatin1("source"), QString::fromLatin1("settings_test"));
    pairs << jsonPair(QString::fromLatin1("action"), QString::fromLatin1("open"));
    return QString::fromLatin1("{%1}").arg(pairs.join(QString::fromLatin1(",")));
}

QString ppsNotifyTargetForBuild()
{
    // the debug package registers com.tgxbb10.tdlibtest.debug as its invoke
    // target (the debug descriptor rewrites every <id> element), so pick the
    // target that matches the running package
    return QDir::currentPath().contains(QString::fromLatin1(".tdlibtest.debug"))
            ? QString::fromLatin1("com.tgxbb10.tdlibtest.debug")
            : QString::fromLatin1("com.tgxbb10.tdlibtest");
}

QString ppsNotifyPayload(const QString &itemId,
        const QString &title,
        const QString &subtitle,
        const QString &target,
        const QString &targetAction,
        const QString &payload)
{
    QStringList pairs;
    pairs << jsonPair(QString::fromLatin1("itemid"), itemId);
    pairs << jsonPair(QString::fromLatin1("title"), title);
    pairs << jsonPair(QString::fromLatin1("subtitle"), subtitle);
    pairs << jsonPair(QString::fromLatin1("target"), target);
    pairs << jsonPair(QString::fromLatin1("targetAction"), targetAction);
    pairs << jsonPair(QString::fromLatin1("payload"), payload);
    pairs << jsonPair(QString::fromLatin1("payloadType"), QString::fromLatin1("application/json"));
    pairs << jsonPair(QString::fromLatin1("payloadURI"), QString());
    return QString::fromLatin1("{%1}").arg(pairs.join(QString::fromLatin1(",")));
}

bool writePpsNotification(const QString &controlPath,
        const QString &itemId,
        const QString &title,
        const QString &subtitle,
        const QString &target,
        const QString &targetAction,
        const QString &payload,
        QString *error)
{
    if (controlPath != QString::fromLatin1(kPpsNotifyControlPath)) {
        if (error) {
            *error = QString::fromLatin1("Invalid PPS control path");
        }
        return false;
    }
    if (target.trimmed().isEmpty() || targetAction.trimmed().isEmpty()) {
        if (error) {
            *error = QString::fromLatin1("Invalid notification target");
        }
        return false;
    }

    QFile file(controlPath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        if (error) {
            *error = QString::fromLatin1("PPS notify open failed: %1")
                    .arg(file.errorString().left(160));
        }
        return false;
    }

    QTextStream stream(&file);
    stream << QString::fromLatin1(kPpsNotifyMessage) << "\n";
    stream << QString::fromLatin1("dat:json:")
            << ppsNotifyPayload(itemId, title, subtitle, target, targetAction, payload)
            << "\n";
    stream.flush();
    file.flush();
    if (file.error() != QFile::NoError) {
        if (error) {
            *error = QString::fromLatin1("PPS notify write failed: %1")
                    .arg(file.errorString().left(160));
        }
        return false;
    }

    return true;
}

bool isSafeDeviceId(const QString &deviceId)
{
    if (deviceId.length() > 128) {
        return false;
    }
    for (int i = 0; i < deviceId.length(); ++i) {
        const QChar ch = deviceId.at(i);
        if (!ch.isLetterOrNumber()
                && ch != QLatin1Char('-')
                && ch != QLatin1Char('_')
                && ch != QLatin1Char('.')
                && ch != QLatin1Char(':')) {
            return false;
        }
    }
    return true;
}

bool isValidPushUrl(const QString &url)
{
    if (url.isEmpty()) {
        return true;
    }

    const QUrl parsed(url);
    const QString scheme = parsed.scheme().toLower();
    return parsed.isValid()
            && !parsed.host().isEmpty()
            && scheme == QString::fromLatin1("https");
}

bool isValidSimplePushEndpoint(const QString &endpoint)
{
    if (endpoint.isEmpty()) {
        return false;
    }
    for (int i = 0; i < endpoint.length(); ++i) {
        const QChar ch = endpoint.at(i);
        if (ch.isSpace() || ch.unicode() < 0x20) {
            return false;
        }
    }
    const QUrl parsed(endpoint);
    const QString path = parsed.path();
    const QString marker = QString::fromLatin1("/simple-push/");
    const int markerIndex = path.indexOf(marker);
    return isValidPushUrl(endpoint)
            && markerIndex >= 0
            && path.mid(markerIndex + marker.length()).length() > 0;
}

bool isValidWakeWebSocketUrl(const QString &url)
{
    if (url.isEmpty() || hasUnsafeControlOrSpace(url)) {
        return false;
    }
    const QUrl parsed(url);
    const QString path = parsed.path();
    const QString marker = QString::fromLatin1("/device/");
    const int markerIndex = path.indexOf(marker);
    return parsed.isValid()
            && parsed.scheme().toLower() == QString::fromLatin1("wss")
            && !parsed.host().isEmpty()
            && markerIndex >= 0
            && path.mid(markerIndex + marker.length()).length() > 0;
}

QString endpointSummary(const QString &endpoint)
{
    const QUrl parsed(endpoint);
    return QString::fromLatin1("scheme=%1 host=%2 path_len=%3")
            .arg(parsed.scheme().toLower())
            .arg(parsed.host().isEmpty() ? QString::fromLatin1("<invalid>") : parsed.host())
            .arg(parsed.path().length());
}

QString wakeHttpsUrlFromWebSocketUrl(const QString &wakeWebSocketUrl)
{
    QUrl parsed(wakeWebSocketUrl);
    if (!parsed.isValid() || parsed.scheme().toLower() != QString::fromLatin1("wss")) {
        return QString();
    }
    parsed.setScheme(QString::fromLatin1("https"));
    return parsed.toString();
}

QString wakePathForAuth(const QUrl &url)
{
    QString path = url.path();
    if (path.isEmpty()) {
        path = QString::fromLatin1("/");
    }
    const QByteArray query = url.encodedQuery();
    if (!query.isEmpty()) {
        path += QString::fromLatin1("?")
                + QString::fromLatin1(query.constData(), query.size());
    }
    return path;
}

QByteArray hmacSha256Base64(const QByteArray &secret, const QByteArray &message)
{
    unsigned int len = 0;
    unsigned char digest[EVP_MAX_MD_SIZE];
    HMAC(EVP_sha256(),
            secret.constData(),
            secret.size(),
            reinterpret_cast<const unsigned char *>(message.constData()),
            message.size(),
            digest,
            &len);
    return QByteArray(reinterpret_cast<const char *>(digest), static_cast<int>(len)).toBase64();
}

void addWakeAuthHeaders(QNetworkRequest *request,
        const QString &method,
        const QUrl &url,
        const QString &deviceId,
        const QString &deviceSecret)
{
    const QString timestamp = QString::number(QDateTime::currentDateTimeUtc().toTime_t());
    const QString path = wakePathForAuth(url);
    const QByteArray input = QString::fromLatin1("%1\n%2\n%3\n%4")
            .arg(method.toUpper(), path, timestamp, deviceId)
            .toUtf8();
    const QByteArray signature = hmacSha256Base64(deviceSecret.toUtf8(), input);
    const QByteArray auth = QByteArray("TGXBB10-HMAC ")
            + timestamp.toLatin1()
            + QByteArray(":")
            + signature;
    request->setRawHeader("Authorization", auth);
    request->setRawHeader("X-TGXBB10-Device-Id", deviceId.toUtf8());
    request->setRawHeader("X-TGXBB10-Timestamp", timestamp.toLatin1());
}

QString wakeAckPayload(const QString &wakeId, const QString &status)
{
    QStringList pairs;
    pairs << jsonPair(QString::fromLatin1("type"), QString::fromLatin1("wake_ack"));
    pairs << jsonPair(QString::fromLatin1("id"), wakeId.left(128));
    pairs << jsonPair(QString::fromLatin1("status"), status.left(64));
    return QString::fromLatin1("{%1}").arg(pairs.join(QString::fromLatin1(",")));
}

QString firstBackendErrorLine(const QString &text)
{
    const QStringList lines = text.split(QLatin1Char('\n'));
    for (int i = 0; i < lines.count(); ++i) {
        const QString line = lines.at(i).trimmed();
        if (line.startsWith(QString::fromLatin1("ERR "))) {
            return line.left(160);
        }
    }
    return QString::fromLatin1("ERR backend_error");
}

QString maskedDeviceId(const QString &deviceId)
{
    if (deviceId.isEmpty()) {
        return QString::fromLatin1("unpaired");
    }
    if (deviceId.length() <= 8) {
        return QString::fromLatin1("paired: ") + deviceId.left(2) + QString::fromLatin1("...");
    }
    return QString::fromLatin1("paired: ")
            + deviceId.left(4)
            + QString::fromLatin1("...")
            + deviceId.right(4);
}

bool writeApiEnvFile(const QString &apiId, const QString &apiHash, QString *error)
{
    if (!verifyAppDataDirWritable(error)) {
        return false;
    }

    QFile file(QString::fromLatin1(kTgxApiEnvPath));
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        if (error) {
            *error = file.errorString();
        }
        return false;
    }

    QTextStream stream(&file);
    stream << "TG_API_ID=" << apiId << "\n";
    stream << "TG_API_HASH=" << apiHash << "\n";
    stream.flush();
    file.flush();
    return true;
}

bool ensureDefaultApiEnvFile(QString *error, bool *created)
{
    if (created) {
        *created = false;
    }

    if (QFile::exists(QString::fromLatin1(kTgxApiEnvPath))) {
        return true;
    }

    if (!writeApiEnvFile(QString::fromLatin1(kDefaultApiId), QString::fromLatin1(kDefaultApiHash), error)) {
        return false;
    }

    if (created) {
        *created = true;
    }
    return true;
}

bool ensureApiEnvironment(QStringList *env, QStringList *loadedKeys)
{
    QString error;
    bool created = false;
    if (!ensureDefaultApiEnvFile(&error, &created)) {
        appendLog(QString("default api config write failed: %1").arg(error));
        return false;
    }
    if (created) {
        appendLog(QString("default api config created: %1 id_len=%2 hash_len=%3")
                .arg(QString::fromLatin1(kTgxApiEnvPath))
                .arg(QString::fromLatin1(kDefaultApiId).length())
                .arg(QString::fromLatin1(kDefaultApiHash).length()));
    }

    // TBBX's env file is only a compatibility fallback. The TGXBB10 env must
    // win because it contains the user-visible/default API configuration.
    loadEnvFile(env, QString::fromLatin1(kTbbxApiEnvPath), loadedKeys);
    loadEnvFile(env, QString::fromLatin1(kTgxApiEnvPath), loadedKeys);

    if (environmentValue(*env, QString::fromLatin1("TG_API_ID")).isEmpty()
            || environmentValue(*env, QString::fromLatin1("TG_API_HASH")).isEmpty()) {
        setEnvironmentValue(env, QString::fromLatin1("TG_API_ID"), QString::fromLatin1(kDefaultApiId));
        setEnvironmentValue(env, QString::fromLatin1("TG_API_HASH"), QString::fromLatin1(kDefaultApiHash));
        if (!writeApiEnvFile(QString::fromLatin1(kDefaultApiId), QString::fromLatin1(kDefaultApiHash), &error)) {
            appendLog(QString("default api config repair failed: %1").arg(error));
            return false;
        }
        appendLog(QString("default api config repaired: %1 id_len=%2 hash_len=%3")
                .arg(QString::fromLatin1(kTgxApiEnvPath))
                .arg(QString::fromLatin1(kDefaultApiId).length())
                .arg(QString::fromLatin1(kDefaultApiHash).length()));
    }

    return true;
}

QString readTextFile(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return QString();
    }
    const QByteArray data = file.readAll();
    return QString::fromUtf8(data.constData(), data.size());
}

QString processStateName(QProcess::ProcessState state)
{
    if (state == QProcess::NotRunning) {
        return QString::fromLatin1("not-running");
    }
    if (state == QProcess::Starting) {
        return QString::fromLatin1("starting");
    }
    return QString::fromLatin1("running");
}

QString exitStatusName(QProcess::ExitStatus status)
{
    return status == QProcess::NormalExit
            ? QString::fromLatin1("normal")
            : QString::fromLatin1("crash");
}

void ensureSmokeDataDir(const QString &path)
{
    QDir dir;
    const bool ok = dir.mkpath(path);
    appendLog(QString("mkpath %1: %2 exists=%3")
            .arg(path)
            .arg(ok ? "ok" : "fail")
            .arg(QDir(path).exists() ? "yes" : "no"));
}

bool removePathRecursively(const QString &path)
{
    QFileInfo info(path);
    if (!info.exists()) {
        return true;
    }
    if (info.isFile() || info.isSymLink()) {
        return QFile::remove(path);
    }
    if (!info.isDir()) {
        return false;
    }

    QDir dir(path);
    QFileInfoList entries = dir.entryInfoList(
            QDir::NoDotAndDotDot | QDir::Files | QDir::Dirs | QDir::Hidden | QDir::System);
    for (int i = 0; i < entries.count(); ++i) {
        if (!removePathRecursively(entries.at(i).absoluteFilePath())) {
            return false;
        }
    }
    return QDir().rmdir(path);
}

void prepareBackendDataDirs(QString *dbDir, QString *filesDir)
{
    const QString smokeDataDir = QString::fromLatin1(kLogDir);
    *dbDir = smokeDataDir + QString::fromLatin1("/tdlib-db");
    *filesDir = smokeDataDir + QString::fromLatin1("/tdlib-files");
    ensureSmokeDataDir(*dbDir);
    ensureSmokeDataDir(*filesDir);
}

void prepareCommonBackendEnvironment(QStringList *env, const QString &dbDir, const QString &filesDir)
{
    // touch /accounts/1000/shared/misc/TGXBB10/td_trace.on to re-enable full
    // TDLib tracing (TD_RECV/TD_SEND lines + verbose internal log)
    const bool traceEnabled = QFile::exists(QString::fromLatin1(kLogDir)
            + QString::fromLatin1("/td_trace.on"));
    setEnvironmentValue(env, QString::fromLatin1("LD_LIBRARY_PATH"), backendLibraryPath());
    setEnvironmentValue(env, QString::fromLatin1("OPENSSL_armcap"), QString::fromLatin1("0"));
    setEnvironmentValue(env, QString::fromLatin1("TD_BACKEND_MODE"), QString::fromLatin1("direct"));
    setEnvironmentValue(env, QString::fromLatin1("TD_RAISE_RLIMIT"), QString::fromLatin1("0"));
    setEnvironmentValue(env, QString::fromLatin1("TD_AUTO_SET_PARAMS"), QString::fromLatin1("1"));
    setEnvironmentValue(env, QString::fromLatin1("TD_USE_FILE_DATABASE"), QString::fromLatin1("1"));
    setEnvironmentValue(env, QString::fromLatin1("TD_USE_CHAT_INFO_DATABASE"), QString::fromLatin1("1"));
    setEnvironmentValue(env, QString::fromLatin1("TD_USE_MESSAGE_DATABASE"), QString::fromLatin1("1"));
    setEnvironmentValue(env, QString::fromLatin1("TD_USE_SECRET_CHATS"), QString::fromLatin1("0"));
    setEnvironmentValue(env, QString::fromLatin1("TDLIB_DB_DIR"), dbDir);
    setEnvironmentValue(env, QString::fromLatin1("TDLIB_FILES_DIR"), filesDir);
    setEnvironmentValue(env, QString::fromLatin1("TDLIB_LOG_FILE"), QString::fromLatin1(kTdlibLogPath));
    setEnvironmentValue(env, QString::fromLatin1("TDLIB_LOG_MIRROR_FILE"), QString::fromLatin1(kTdlibMirrorLogPath));
    setEnvironmentValue(env, QString::fromLatin1("TDLIB_LOG_VERBOSITY"), QString::fromLatin1("2"));
    setEnvironmentValue(env, QString::fromLatin1("TDLIB_INTERNAL_LOG_FILE"), QString::fromLatin1(kTdlibInternalLogPath));
    setEnvironmentValue(env, QString::fromLatin1("TDLIB_INTERNAL_LOG_VERBOSITY"),
            QString::fromLatin1(traceEnabled ? "4" : "1"));
    setEnvironmentValue(env, QString::fromLatin1("TDLIB_WRAPPER_TRACE"),
            QString::fromLatin1(traceEnabled ? "1" : "0"));
    setEnvironmentValue(env, QString::fromLatin1("TDLIB_PARAMS_STUCK_EVENT_AFTER"), QString::fromLatin1("40"));
    setEnvironmentValue(env, QString::fromLatin1("BACKEND_LOG_STDERR"), QString::fromLatin1("1"));
    setEnvironmentValue(env, QString::fromLatin1("BACKEND_EVENTS_FILE"), QString::fromLatin1(kBackendEventsPath));
}

bool packageFilesReady(QStringList *report)
{
    const QString wrapperPath = QString::fromLatin1("app/native/gcc9-runtime/tdlib_wrapper");
    const QString backendPath = QString::fromLatin1("app/native/td_backend");
    const QString tdlibPath = QString::fromLatin1("app/native/libtdjson.so.1.8.61");
    const QString gcc9TdlibPath = QString::fromLatin1("app/native/gcc9-runtime/tdlib-gcc9/lib/libtdjson.so.1.8.65");
    const QString legacyTdlibPath = QString::fromLatin1("app/native/legacy-runtime/tbbx/libtdjson.so.1.8.61");
    const QString zlibPath = QString::fromLatin1("app/native/libz.so.2");
    const QString gcc9StdlibPath = QString::fromLatin1("app/native/gcc9-runtime/tdlib-gcc9/lib/libstdc++.so.6");

    if (report) {
        *report << QString("tdlib_wrapper exists: %1").arg(QFile::exists(wrapperPath) ? "yes" : "no");
        *report << QString("backend exists: %1").arg(QFile::exists(backendPath) ? "yes" : "no");
        *report << QString("tdlib compat exists: %1").arg(QFile::exists(tdlibPath) ? "yes" : "no");
        *report << QString("tdlib gcc9 source exists: %1").arg(QFile::exists(gcc9TdlibPath) ? "yes" : "no");
        *report << QString("tdlib legacy backup exists: %1").arg(QFile::exists(legacyTdlibPath) ? "yes" : "no");
        *report << QString("zlib exists: %1").arg(QFile::exists(zlibPath) ? "yes" : "no");
        *report << QString("gcc9 stdlib exists: %1").arg(QFile::exists(gcc9StdlibPath) ? "yes" : "no");
    }

    return QFile::exists(wrapperPath) && QFile::exists(backendPath) && QFile::exists(tdlibPath) && QFile::exists(zlibPath)
            && QFile::exists(gcc9TdlibPath) && QFile::exists(gcc9StdlibPath);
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

void stopBackend(QProcess *backend)
{
    if (!backend || backend->state() == QProcess::NotRunning) {
        return;
    }

    backend->write("quit\n");
    backend->waitForBytesWritten(1000);
    if (!backend->waitForFinished(3000)) {
        backend->terminate();
        if (!backend->waitForFinished(2000)) {
            backend->kill();
            backend->waitForFinished(2000);
        }
    }
}

bool textHasAuthReady(const QString &text)
{
    return text.contains(QString::fromLatin1("authorizationStateReady"))
            || text.contains(QString::fromLatin1("\"state\":\"Ready\""))
            || text.contains(QString::fromLatin1("AUTH_STATE Ready"));
}

bool textHasAuthWait(const QString &text)
{
    return text.contains(QString::fromLatin1("NEED phone"))
            || text.contains(QString::fromLatin1("NEED code"))
            || text.contains(QString::fromLatin1("NEED password"))
            || text.contains(QString::fromLatin1("authorizationStateWaitPhoneNumber"))
            || text.contains(QString::fromLatin1("authorizationStateWaitCode"))
            || text.contains(QString::fromLatin1("authorizationStateWaitPassword"))
            || text.contains(QString::fromLatin1("WaitPhoneNumber"))
            || text.contains(QString::fromLatin1("WaitCode"))
            || text.contains(QString::fromLatin1("WaitPassword"));
}

bool textHasBackendFailure(const QString &text)
{
    return text.contains(QString::fromLatin1("FATAL "))
            || text.contains(QString::fromLatin1("DB_LOCK busy"))
            || text.contains(QString::fromLatin1("TD_ERROR"))
            || text.contains(QString::fromLatin1("\"type\":\"td_error\""));
}

QString codeDeliverySuffix(const QString &text)
{
    if (text.contains(QString::fromLatin1("\"delivery\":\"sms\""))
            || text.contains(QString::fromLatin1("CODE_INFO type=sms"))
            || text.contains(QString::fromLatin1("authenticationCodeTypeSms"))) {
        return QString::fromLatin1("SMS");
    }
    if (text.contains(QString::fromLatin1("\"delivery\":\"telegram_message\""))
            || text.contains(QString::fromLatin1("CODE_INFO type=telegram_message"))
            || text.contains(QString::fromLatin1("authenticationCodeTypeTelegramMessage"))) {
        return QString::fromLatin1("TELEGRAM_MESSAGE");
    }
    if (text.contains(QString::fromLatin1("\"delivery\":\"call\""))
            || text.contains(QString::fromLatin1("CODE_INFO type=call"))
            || text.contains(QString::fromLatin1("authenticationCodeTypeCall"))) {
        return QString::fromLatin1("CALL");
    }
    if (text.contains(QString::fromLatin1("\"delivery\":\"flash_call\""))
            || text.contains(QString::fromLatin1("CODE_INFO type=flash_call"))
            || text.contains(QString::fromLatin1("authenticationCodeTypeFlashCall"))) {
        return QString::fromLatin1("FLASH_CALL");
    }
    if (text.contains(QString::fromLatin1("\"delivery\":\"missed_call\""))
            || text.contains(QString::fromLatin1("CODE_INFO type=missed_call"))
            || text.contains(QString::fromLatin1("authenticationCodeTypeMissedCall"))) {
        return QString::fromLatin1("MISSED_CALL");
    }
    if (text.contains(QString::fromLatin1("\"delivery\":\"fragment\""))
            || text.contains(QString::fromLatin1("CODE_INFO type=fragment"))
            || text.contains(QString::fromLatin1("authenticationCodeTypeFragment"))) {
        return QString::fromLatin1("FRAGMENT");
    }
    return QString();
}

QString codeRequestResult(const QString &base, const QString &text)
{
    const QString suffix = codeDeliverySuffix(text);
    QString result = suffix.isEmpty()
            ? base
            : base + QString::fromLatin1("_") + suffix;
    if (!suffix.isEmpty()
            && (text.contains(QString::fromLatin1("next=none"))
                    || text.contains(QString::fromLatin1("\"next_delivery\":\"none\"")))) {
        result += QString::fromLatin1("_NO_FALLBACK");
    }
    return result;
}

int jsonValueOffset(const QString &line, const QString &key)
{
    const QString compactPattern = QString::fromLatin1("\"") + key + QString::fromLatin1("\":");
    int pos = line.indexOf(compactPattern);
    if (pos >= 0) {
        pos += compactPattern.length();
    } else {
        const QString spacedPattern = QString::fromLatin1("\"") + key + QString::fromLatin1("\"");
        pos = line.indexOf(spacedPattern);
        if (pos < 0) {
            return -1;
        }
        pos += spacedPattern.length();
        while (pos < line.length() && line.at(pos).isSpace()) {
            ++pos;
        }
        if (pos >= line.length() || line.at(pos) != QLatin1Char(':')) {
            return -1;
        }
        ++pos;
    }

    int valuePos = pos;
    while (valuePos < line.length() && line.at(valuePos).isSpace()) {
        ++valuePos;
    }
    return valuePos;
}

QString unescapeJsonString(const QString &value)
{
    QString result;
    result.reserve(value.length());
    for (int i = 0; i < value.length(); ++i) {
        const QChar ch = value.at(i);
        if (ch != QLatin1Char('\\') || i + 1 >= value.length()) {
            result.append(ch);
            continue;
        }

        const QChar esc = value.at(++i);
        if (esc == QLatin1Char('n')) {
            result.append(QLatin1Char('\n'));
        } else if (esc == QLatin1Char('r')) {
            result.append(QLatin1Char('\r'));
        } else if (esc == QLatin1Char('t')) {
            result.append(QLatin1Char('\t'));
        } else if (esc == QLatin1Char('"')) {
            result.append(QLatin1Char('"'));
        } else if (esc == QLatin1Char('\\')) {
            result.append(QLatin1Char('\\'));
        } else if (esc == QLatin1Char('/')) {
            result.append(QLatin1Char('/'));
        } else {
            result.append(esc);
        }
    }
    return result;
}

QString jsonStringValue(const QString &line, const QString &key)
{
    int pos = jsonValueOffset(line, key);
    if (pos < 0 || pos >= line.length() || line.at(pos) != QLatin1Char('"')) {
        return QString();
    }

    ++pos;
    QString raw;
    bool escaped = false;
    for (int i = pos; i < line.length(); ++i) {
        const QChar ch = line.at(i);
        if (escaped) {
            raw.append(QLatin1Char('\\'));
            raw.append(ch);
            escaped = false;
            continue;
        }
        if (ch == QLatin1Char('\\')) {
            escaped = true;
            continue;
        }
        if (ch == QLatin1Char('"')) {
            break;
        }
        raw.append(ch);
    }

    return unescapeJsonString(raw).trimmed();
}

qint64 jsonIntegerValue(const QString &line, const QString &key, bool *ok)
{
    if (ok) {
        *ok = false;
    }

    int pos = jsonValueOffset(line, key);
    if (pos < 0 || pos >= line.length()) {
        return 0;
    }

    int end = pos;
    if (line.at(end) == QLatin1Char('-')) {
        ++end;
    }
    while (end < line.length() && line.at(end).isDigit()) {
        ++end;
    }
    if (end <= pos) {
        return 0;
    }

    bool localOk = false;
    const qint64 value = line.mid(pos, end - pos).toLongLong(&localOk);
    if (ok) {
        *ok = localOk;
    }
    return localOk ? value : 0;
}

bool jsonBoolValue(const QString &line, const QString &key, bool defaultValue = false)
{
    const int pos = jsonValueOffset(line, key);
    if (pos < 0) {
        return defaultValue;
    }
    return line.mid(pos, 4) == QString::fromLatin1("true");
}

QString formatChatDate(qint64 timestamp)
{
    if (timestamp <= 0) {
        return QString();
    }

    const QDateTime when = QDateTime::fromTime_t(static_cast<uint>(timestamp)).toLocalTime();
    const QDate today = QDate::currentDate();
    if (when.date() == today) {
        return when.toString(QString::fromLatin1("hh:mm"));
    }
    if (when.date().year() == today.year()) {
        return when.toString(QString::fromLatin1("MM-dd"));
    }
    return when.toString(QString::fromLatin1("yyyy-MM"));
}

int avatarBucketForText(const QString &text)
{
    uint hash = 0;
    for (int i = 0; i < text.length(); ++i) {
        hash = hash * 33u + text.at(i).unicode();
    }
    return static_cast<int>(hash % 8u);
}

QString avatarCircleSourceForText(const QString &text)
{
    return QString::fromLatin1("asset:///avatars/avatar%1.png").arg(avatarBucketForText(text));
}

QString senderColorForText(const QString &text)
{
    static const char *kColors[] = {
        "#d96ba8",
        "#b985ff",
        "#64a8ff",
        "#5fd0a5",
        "#ffb454",
        "#ef767a",
        "#76d7ea",
        "#a3d977"
    };
    return QString::fromLatin1(kColors[avatarBucketForText(text)]);
}

QString avatarInitials(const QString &title)
{
    const QString trimmed = title.trimmed();
    if (trimmed.isEmpty()) {
        return QString::fromLatin1("T");
    }

    const QStringList parts = trimmed.split(QLatin1Char(' '), QString::SkipEmptyParts);
    for (int i = 0; i < parts.count(); ++i) {
        const QString part = parts.at(i).trimmed();
        if (!part.isEmpty()) {
            return part.at(0).toUpper();
        }
    }

    return trimmed.at(0).toUpper();
}

QString messageRowSenderKey(const QVariantMap &row)
{
    const QString key = row.value(QString::fromLatin1("senderKey")).toString().trimmed();
    if (!key.isEmpty()) {
        return key;
    }

    const QString userId = row.value(QString::fromLatin1("senderUserId")).toString().trimmed();
    if (!userId.isEmpty()) {
        return QString::fromLatin1("u:%1").arg(userId);
    }

    const QString sender = row.value(QString::fromLatin1("sender")).toString().trimmed();
    if (!sender.isEmpty()) {
        return QString::fromLatin1("n:%1").arg(sender);
    }
    return QString::fromLatin1("unknown");
}

qint64 messageRowIdNumber(const QVariantMap &row, bool *ok)
{
    if (ok) {
        *ok = false;
    }

    const QString id = row.value(QString::fromLatin1("messageId")).toString().trimmed();
    if (id.isEmpty()) {
        return 0;
    }

    bool localOk = false;
    const qint64 value = id.toLongLong(&localOk);
    if (ok) {
        *ok = localOk;
    }
    return localOk ? value : 0;
}

bool messageRowComesAfter(const QVariantMap &existing, const QVariantMap &row)
{
    const qint64 existingDate = existing.value(QString::fromLatin1("dateValue")).toLongLong();
    const qint64 rowDate = row.value(QString::fromLatin1("dateValue")).toLongLong();
    if (existingDate != rowDate) {
        return existingDate > rowDate;
    }

    bool existingIdOk = false;
    bool rowIdOk = false;
    const qint64 existingId = messageRowIdNumber(existing, &existingIdOk);
    const qint64 rowId = messageRowIdNumber(row, &rowIdOk);
    if (existingIdOk && rowIdOk && existingId != rowId) {
        return existingId > rowId;
    }

    const QString existingIdText = existing.value(QString::fromLatin1("messageId")).toString();
    const QString rowIdText = row.value(QString::fromLatin1("messageId")).toString();
    if (existingIdText != rowIdText) {
        return existingIdText > rowIdText;
    }
    return false;
}

#ifndef QT_NO_DEBUG
QString debugBoolText(bool value)
{
    return value ? QString::fromLatin1("yes") : QString::fromLatin1("no");
}

QString debugLocalPathFromSource(const QString &source)
{
    const QString value = source.trimmed();
    if (value.isEmpty()) {
        return QString();
    }
    const QUrl sourceUrl(value);
    if (sourceUrl.scheme() == QString::fromLatin1("file")) {
        const QString path = sourceUrl.toLocalFile();
        return path.isEmpty() ? value.mid(7) : path;
    }
    return value;
}

QString debugPathTail(const QString &path)
{
    QString value = path;
    value.replace(QLatin1Char('\n'), QLatin1Char(' '));
    if (value.isEmpty()) {
        return QString::fromLatin1("-");
    }
    const int maxLen = 96;
    if (value.length() <= maxLen) {
        return value;
    }
    return QString::fromLatin1("...") + value.right(maxLen);
}

QString debugSourcePath(const QVariantMap &row, const QString &key)
{
    return debugPathTail(debugLocalPathFromSource(row.value(key).toString()));
}

QString debugSourceExists(const QVariantMap &row, const QString &key)
{
    const QString path = debugLocalPathFromSource(row.value(key).toString());
    return debugBoolText(!path.isEmpty() && QFileInfo(path).exists());
}

void appendMessageLayoutLog(ArrayDataModel *model, const QString &reason)
{
    appendLog(QString::fromLatin1("MSG_LAYOUT_BEGIN reason=%1 rows=%2")
            .arg(reason)
            .arg(model ? model->size() : 0));
    if (!model) {
        appendLog(QString::fromLatin1("MSG_LAYOUT_END"));
        return;
    }

    for (int i = 0; i < model->size(); ++i) {
        const QVariantMap row = model->value(i).toMap();
        QString sender = row.value(QString::fromLatin1("sender")).toString();
        sender.replace(QLatin1Char('\n'), QLatin1Char(' '));
        appendLog(QString::fromLatin1("MSG_LAYOUT row=%1 id=%2 date=%3 out=%4 senderKey=%5 sender=\"%6\" showName=%7 showAvatar=%8 photoId=%9 avatarSource=%10 media=%11 file=%12 source=%13 sourceExists=%14 sourcePath=%15 display=%16 displayExists=%17 displayPath=%18 album=%19 ready=%20 thumbs=%21 t0=%22 t0Exists=%23 t0Path=%24 t1=%25 t1Exists=%26 t1Path=%27 a0=%28 a0Exists=%29 a0Path=%30 a1=%31 a1Exists=%32 a1Path=%33")
                .arg(i)
                .arg(row.value(QString::fromLatin1("messageId")).toString())
                .arg(row.value(QString::fromLatin1("dateValue")).toLongLong())
                .arg(debugBoolText(row.value(QString::fromLatin1("outgoing")).toBool()))
                .arg(messageRowSenderKey(row))
                .arg(sender.left(80))
                .arg(debugBoolText(row.value(QString::fromLatin1("showSenderName")).toBool()))
                .arg(debugBoolText(row.value(QString::fromLatin1("showSenderAvatar")).toBool()))
                .arg(row.value(QString::fromLatin1("senderPhotoSmallId")).toString())
                .arg(debugBoolText(!row.value(QString::fromLatin1("senderAvatarSource")).toString().isEmpty()))
                .arg(row.value(QString::fromLatin1("mediaType")).toString())
                .arg(row.value(QString::fromLatin1("fileId")).toString())
                .arg(debugBoolText(!row.value(QString::fromLatin1("mediaSource")).toString().isEmpty()))
                .arg(debugSourceExists(row, QString::fromLatin1("mediaSource")))
                .arg(debugSourcePath(row, QString::fromLatin1("mediaSource")))
                .arg(debugBoolText(!row.value(QString::fromLatin1("mediaDisplaySource")).toString().isEmpty()))
                .arg(debugSourceExists(row, QString::fromLatin1("mediaDisplaySource")))
                .arg(debugSourcePath(row, QString::fromLatin1("mediaDisplaySource")))
                .arg(row.value(QString::fromLatin1("albumCount")).toInt())
                .arg(row.value(QString::fromLatin1("albumReadyCount")).toInt())
                .arg(row.value(QString::fromLatin1("photoThumbCount")).toInt())
                .arg(debugBoolText(!row.value(photoThumbSourceKey(0)).toString().isEmpty()))
                .arg(debugSourceExists(row, photoThumbSourceKey(0)))
                .arg(debugSourcePath(row, photoThumbSourceKey(0)))
                .arg(debugBoolText(!row.value(photoThumbSourceKey(1)).toString().isEmpty()))
                .arg(debugSourceExists(row, photoThumbSourceKey(1)))
                .arg(debugSourcePath(row, photoThumbSourceKey(1)))
                .arg(debugBoolText(!row.value(QString::fromLatin1("albumDisplaySource0")).toString().isEmpty()))
                .arg(debugSourceExists(row, QString::fromLatin1("albumDisplaySource0")))
                .arg(debugSourcePath(row, QString::fromLatin1("albumDisplaySource0")))
                .arg(debugBoolText(!row.value(QString::fromLatin1("albumDisplaySource1")).toString().isEmpty()))
                .arg(debugSourceExists(row, QString::fromLatin1("albumDisplaySource1")))
                .arg(debugSourcePath(row, QString::fromLatin1("albumDisplaySource1"))));
    }
    appendLog(QString::fromLatin1("MSG_LAYOUT_END"));
}
#endif

void updateMessageGroupMarkers(ArrayDataModel *model)
{
    if (!model) {
        return;
    }

    for (int i = 0; i < model->size(); ++i) {
        QVariantMap row = model->value(i).toMap();
        const bool outgoing = row.value(QString::fromLatin1("outgoing")).toBool();
        const bool showSenderName = !outgoing
                && !row.value(QString::fromLatin1("sender")).toString().trimmed().isEmpty();
        bool showAvatar = !outgoing;
        if (showAvatar && i + 1 < model->size()) {
            const QVariantMap next = model->value(i + 1).toMap();
            const bool nextOutgoing = next.value(QString::fromLatin1("outgoing")).toBool();
            showAvatar = nextOutgoing || messageRowSenderKey(next) != messageRowSenderKey(row);
        }

        if (row.value(QString::fromLatin1("showSenderAvatar")).toBool() == showAvatar
                && row.value(QString::fromLatin1("showSenderName")).toBool() == showSenderName) {
            continue;
        }
#ifndef QT_NO_DEBUG
        appendLog(QString::fromLatin1("MSG_MARKER row=%1 id=%2 senderKey=%3 showName=%4 showAvatar=%5")
                .arg(i)
                .arg(row.value(QString::fromLatin1("messageId")).toString())
                .arg(messageRowSenderKey(row))
                .arg(debugBoolText(showSenderName))
                .arg(debugBoolText(showAvatar)));
#endif
        row.insert(QString::fromLatin1("showSenderAvatar"), showAvatar);
        row.insert(QString::fromLatin1("showSenderName"), showSenderName);
        model->replace(i, QVariant(row));
    }
}

bool isChatEventLine(const QString &line)
{
    const QString trimmed = line.trimmed();
    return trimmed.startsWith(QString::fromLatin1("{\"type\":\"chat\""))
            || trimmed.startsWith(QString::fromLatin1("{\"type\": \"chat\""));
}

bool isMessageEventLine(const QString &line)
{
    const QString trimmed = line.trimmed();
    return trimmed.startsWith(QString::fromLatin1("{\"type\":\"message\""))
            || trimmed.startsWith(QString::fromLatin1("{\"type\": \"message\""))
            || trimmed.startsWith(QString::fromLatin1("{\"type\":\"message_new\""))
            || trimmed.startsWith(QString::fromLatin1("{\"type\": \"message_new\""));
}

bool isUserEventLine(const QString &line)
{
    const QString trimmed = line.trimmed();
    return trimmed.startsWith(QString::fromLatin1("{\"type\":\"user\""))
            || trimmed.startsWith(QString::fromLatin1("{\"type\": \"user\""));
}

bool isSenderChatEventLine(const QString &line)
{
    const QString trimmed = line.trimmed();
    return trimmed.startsWith(QString::fromLatin1("{\"type\":\"sender_chat\""))
            || trimmed.startsWith(QString::fromLatin1("{\"type\": \"sender_chat\""));
}

QString chatEventIdText(const QString &line)
{
    bool idOk = false;
    const qint64 chatId = jsonIntegerValue(line, QString::fromLatin1("id"), &idOk);
    return idOk ? QString::number(chatId) : QString();
}

void insertMessageRowChronological(ArrayDataModel *model, const QVariantMap &row)
{
    if (!model) {
        return;
    }

    int insertAt = model->size();
    for (int i = 0; i < model->size(); ++i) {
        QVariantList indexPath;
        indexPath << i;
        const QVariantMap existing = model->data(indexPath).toMap();
        if (messageRowComesAfter(existing, row)) {
            insertAt = i;
            break;
        }
    }
    model->insert(insertAt, QVariant(row));
}

int newestChatInsertIndex(ArrayDataModel *model, qint64 rowDate)
{
    if (!model) {
        return 0;
    }

    for (int i = 0; i < model->size(); ++i) {
        const QVariantMap existing = model->value(i).toMap();
        const qint64 existingDate = existing.value(QString::fromLatin1("dateValue")).toLongLong();
        if (existingDate < rowDate) {
            return i;
        }
    }
    return model->size();
}

bool upsertChatRowNewestFirst(ArrayDataModel *model, const QVariantMap &row)
{
    if (!model) {
        return false;
    }

    const QString chatId = row.value(QString::fromLatin1("chatId")).toString();
    bool inserted = true;
    if (!chatId.isEmpty()) {
        for (int i = 0; i < model->size(); ++i) {
            const QVariantMap existing = model->value(i).toMap();
            if (existing.value(QString::fromLatin1("chatId")).toString() == chatId) {
                if (existing == row) {
                    return false;
                }
                model->removeAt(i);
                inserted = false;
                break;
            }
        }
    }

    const qint64 rowDate = row.value(QString::fromLatin1("dateValue")).toLongLong();
    model->insert(newestChatInsertIndex(model, rowDate), QVariant(row));
    return inserted;
}

QString roundedAvatarSourceForLocalPath(const QString &path)
{
    if (path.isEmpty() || !QFileInfo(path).exists()) {
        return QString();
    }

    const QFileInfo sourceInfo(path);
    const QByteArray digest = QCryptographicHash::hash(path.toUtf8(), QCryptographicHash::Md5).toHex();
    const QString cacheDirPath = QString::fromLatin1(kLogDir) + QString::fromLatin1("/avatars");
    QDir().mkpath(cacheDirPath);
    const QString avatarPath = cacheDirPath + QLatin1Char('/') + QString::fromLatin1(digest.constData()) + QString::fromLatin1(".png");
    const QFileInfo avatarInfo(avatarPath);
    if (avatarInfo.exists() && avatarInfo.lastModified() >= sourceInfo.lastModified()) {
        return QString::fromLatin1("file://") + avatarPath;
    }

    const QImage source(path);
    if (source.isNull()) {
        return QString::fromLatin1("file://") + path;
    }

    QImage avatar(kAvatarSize, kAvatarSize, QImage::Format_ARGB32_Premultiplied);
    avatar.fill(Qt::transparent);

    QPainter painter(&avatar);
    painter.setRenderHint(QPainter::Antialiasing, true);
    QPainterPath clip;
    clip.addEllipse(0, 0, kAvatarSize, kAvatarSize);
    painter.setClipPath(clip);

    const int crop = qMin(source.width(), source.height());
    const QRect sourceRect((source.width() - crop) / 2, (source.height() - crop) / 2, crop, crop);
    painter.drawImage(QRect(0, 0, kAvatarSize, kAvatarSize), source, sourceRect);
    painter.end();

    if (avatar.save(avatarPath, "PNG")) {
        return QString::fromLatin1("file://") + avatarPath;
    }
    return QString::fromLatin1("file://") + path;
}

QString localFileSourceForPath(const QString &path)
{
    if (path.isEmpty() || !QFileInfo(path).exists()) {
        return QString();
    }
    return QString::fromLatin1("file://") + path;
}

QString localPathFromPathOrSource(const QString &pathOrSource)
{
    const QString value = pathOrSource.trimmed();
    if (value.isEmpty()) {
        return QString();
    }
    const QUrl sourceUrl(value);
    if (sourceUrl.scheme() == QString::fromLatin1("file")) {
        const QString path = sourceUrl.toLocalFile();
        return path.isEmpty() ? value.mid(7) : path;
    }
    return value;
}

bool localPathExistsFromSource(const QString &source)
{
    const QString path = localPathFromPathOrSource(source);
    return !path.isEmpty() && QFileInfo(path).exists();
}

QString mediaThumbnailSourceForPath(const QString &path)
{
    if (path.isEmpty() || !QFileInfo(path).exists()) {
        return QString();
    }

    const QFileInfo sourceInfo(path);
    const QString seed = path + QString::fromLatin1(":")
            + QString::number(sourceInfo.lastModified().toTime_t())
            + QString::fromLatin1(":") + QString::number(kMediaThumbSize);
    const QByteArray digest = QCryptographicHash::hash(seed.toUtf8(), QCryptographicHash::Md5).toHex();
    const QString cacheDirPath = QString::fromLatin1(kLogDir) + QString::fromLatin1("/media-thumbs");
    QDir().mkpath(cacheDirPath);
    const QString thumbPath = cacheDirPath + QLatin1Char('/') + QString::fromLatin1(digest.constData())
            + QString::fromLatin1(".png");
    const QFileInfo thumbInfo(thumbPath);
    if (thumbInfo.exists() && thumbInfo.lastModified() >= sourceInfo.lastModified()) {
#ifndef QT_NO_DEBUG
        appendLog(QString::fromLatin1("media thumbnail cache hit source=%1 target=%2 bytes=%3")
                .arg(path)
                .arg(thumbPath)
                .arg(thumbInfo.size()));
#endif
        return QString::fromLatin1("file://") + thumbPath;
    }

    const QImage source(path);
    if (source.isNull()) {
        appendLog(QString::fromLatin1("media thumbnail decode failed path=%1").arg(path));
        return QString::fromLatin1("file://") + path;
    }

    const QImage thumb = source.scaled(kMediaThumbSize, kMediaThumbSize,
            Qt::KeepAspectRatio, Qt::SmoothTransformation);
    if (thumb.isNull()) {
        appendLog(QString::fromLatin1("media thumbnail scale failed path=%1").arg(path));
        return QString::fromLatin1("file://") + path;
    }
    if (!thumb.save(thumbPath, "PNG")) {
        appendLog(QString::fromLatin1("media thumbnail save failed source=%1 target=%2")
                .arg(path, thumbPath));
        return QString::fromLatin1("file://") + path;
    }

    appendLog(QString::fromLatin1("media thumbnail ready source=%1 target=%2 size=%3x%4")
            .arg(path)
            .arg(thumbPath)
            .arg(source.width())
            .arg(source.height()));
    return QString::fromLatin1("file://") + thumbPath;
}

QString mediaThumbnailSourceForSource(const QString &source)
{
    const QString path = localPathFromPathOrSource(source);
    return mediaThumbnailSourceForPath(path);
}

QString albumMessageIdKey(int index)
{
    return QString::fromLatin1("albumMessageId%1").arg(index);
}

QString albumFileIdKey(int index)
{
    return QString::fromLatin1("albumFileId%1").arg(index);
}

QString albumMediaSourceKey(int index)
{
    return QString::fromLatin1("albumMediaSource%1").arg(index);
}

QString albumMediaLocalPathKey(int index)
{
    return QString::fromLatin1("albumMediaLocalPath%1").arg(index);
}

QString albumDisplaySourceKey(int index)
{
    return QString::fromLatin1("albumDisplaySource%1").arg(index);
}

QString albumDisplayFileIdKey(int index)
{
    return QString::fromLatin1("albumDisplayFileId%1").arg(index);
}

QString albumDisplayLocalPathKey(int index)
{
    return QString::fromLatin1("albumDisplayLocalPath%1").arg(index);
}

QString albumDisplayFullSourceKey(int index)
{
    return QString::fromLatin1("albumDisplayFullSource%1").arg(index);
}

QString photoThumbSourceKey(int index)
{
    return QString::fromLatin1("photoThumbSource%1").arg(index);
}

QString photoThumbFullSourceKey(int index)
{
    return QString::fromLatin1("photoThumbFullSource%1").arg(index);
}

QString photoThumbFileIdKey(int index)
{
    return QString::fromLatin1("photoThumbFileId%1").arg(index);
}

QString albumEventMessageIdKey(int index)
{
    return QString::fromLatin1("album_message_id_%1").arg(index);
}

QString albumEventFileIdKey(int index)
{
    return QString::fromLatin1("album_file_id_%1").arg(index);
}

QString albumEventMediaSourceKey(int index)
{
    return QString::fromLatin1("album_media_source_%1").arg(index);
}

QString albumEventMediaLocalPathKey(int index)
{
    return QString::fromLatin1("album_media_local_path_%1").arg(index);
}

struct AlbumSlotValue {
    QString messageId;
    QString fileId;
    QString mediaSource;
    QString mediaLocalPath;
};

int normalizedAlbumCount(const QVariantMap &row)
{
    int count = row.value(QString::fromLatin1("albumCount")).toInt();
    if (count < 0) {
        return 0;
    }
    if (count > kMaxAlbumItems) {
        return kMaxAlbumItems;
    }
    return count;
}

bool isPhotoAlbumRow(const QVariantMap &row)
{
    return row.value(QString::fromLatin1("mediaType")).toString() == QString::fromLatin1("photo")
            && !row.value(QString::fromLatin1("mediaAlbumId")).toString().trimmed().isEmpty();
}

bool isEmptyAlbumSlot(const AlbumSlotValue &slot)
{
    return slot.messageId.trimmed().isEmpty()
            && slot.fileId.trimmed().isEmpty()
            && slot.mediaSource.trimmed().isEmpty()
            && slot.mediaLocalPath.trimmed().isEmpty();
}

QString albumSlotDedupKey(const AlbumSlotValue &slot)
{
    if (!slot.messageId.trimmed().isEmpty()) {
        return QString::fromLatin1("m:") + slot.messageId.trimmed();
    }
    if (!slot.fileId.trimmed().isEmpty()) {
        return QString::fromLatin1("f:") + slot.fileId.trimmed();
    }
    if (!slot.mediaSource.trimmed().isEmpty()) {
        return QString::fromLatin1("s:") + slot.mediaSource.trimmed();
    }
    return QString();
}

bool isFallbackPollutedAlbumSlot(const QVariantMap &row, int index)
{
    if (index <= 0) {
        return false;
    }

    const QString primaryMessageId = row.value(QString::fromLatin1("messageId")).toString().trimmed();
    const QString slotMessageId = row.value(albumMessageIdKey(index)).toString().trimmed();
    if (primaryMessageId.isEmpty() || slotMessageId != primaryMessageId) {
        return false;
    }

    const QString primaryFileId = row.value(QString::fromLatin1("fileId")).toString().trimmed();
    const QString slotFileId = row.value(albumFileIdKey(index)).toString().trimmed();
    if (!primaryFileId.isEmpty() && slotFileId == primaryFileId) {
        return false;
    }

    const QString primarySource = row.value(QString::fromLatin1("mediaSource")).toString().trimmed();
    const QString slotSource = row.value(albumMediaSourceKey(index)).toString().trimmed();
    if (!primarySource.isEmpty() && slotSource == primarySource) {
        return false;
    }

    return true;
}

void refreshPhotoThumbFields(QVariantMap *row)
{
    if (!row) {
        return;
    }

    int thumbCount = 0;
    const bool photo = row->value(QString::fromLatin1("mediaType")).toString() == QString::fromLatin1("photo");
    const int readyCount = row->value(QString::fromLatin1("albumReadyCount")).toInt();
    const int albumCount = normalizedAlbumCount(*row);

    if (photo && albumCount > 1) {
        for (int i = 0; i < readyCount && thumbCount < kMaxAlbumItems; ++i) {
            const QString source = row->value(albumDisplaySourceKey(i)).toString().trimmed();
            if (source.isEmpty()) {
                continue;
            }
            QString fullSource = row->value(albumDisplayFullSourceKey(i)).toString().trimmed();
            if (fullSource.isEmpty()) {
                fullSource = source;
            }
            row->insert(photoThumbSourceKey(thumbCount), source);
            row->insert(photoThumbFullSourceKey(thumbCount), fullSource);
            row->insert(photoThumbFileIdKey(thumbCount), row->value(albumDisplayFileIdKey(i)).toString());
            ++thumbCount;
        }
    } else if (photo) {
        const QString source = row->value(QString::fromLatin1("mediaDisplaySource")).toString().trimmed();
        if (!source.isEmpty()) {
            const QString fullSource = row->value(QString::fromLatin1("mediaSource")).toString().trimmed();
            row->insert(photoThumbSourceKey(thumbCount), source);
            row->insert(photoThumbFullSourceKey(thumbCount), fullSource.isEmpty() ? source : fullSource);
            row->insert(photoThumbFileIdKey(thumbCount), row->value(QString::fromLatin1("fileId")).toString());
            ++thumbCount;
        }
    }

    row->insert(QString::fromLatin1("photoThumbCount"), thumbCount);
    for (int i = thumbCount; i < kMaxAlbumItems; ++i) {
        row->insert(photoThumbSourceKey(i), QString());
        row->insert(photoThumbFullSourceKey(i), QString());
        row->insert(photoThumbFileIdKey(i), QString());
    }
}

void clearAlbumSlot(QVariantMap *row, int index)
{
    if (!row || index < 0 || index >= kMaxAlbumItems) {
        return;
    }
    row->insert(albumMessageIdKey(index), QString());
    row->insert(albumFileIdKey(index), QString());
    row->insert(albumMediaSourceKey(index), QString());
    row->insert(albumMediaLocalPathKey(index), QString());
}

void refreshAlbumDisplayFields(QVariantMap *row)
{
    if (!row) {
        return;
    }

    const QString mediaSource = row->value(QString::fromLatin1("mediaSource")).toString().trimmed();
    if (row->value(QString::fromLatin1("mediaType")).toString() == QString::fromLatin1("photo")
            && !mediaSource.isEmpty()
            && localPathExistsFromSource(mediaSource)) {
        row->insert(QString::fromLatin1("mediaDisplaySource"),
                mediaThumbnailSourceForSource(mediaSource));
    } else {
        row->insert(QString::fromLatin1("mediaDisplaySource"), QString());
    }

    int ready = 0;
    const int count = normalizedAlbumCount(*row);
    for (int i = 0; i < count && ready < kMaxAlbumItems; ++i) {
        const QString source = row->value(albumMediaSourceKey(i)).toString().trimmed();
        if (source.isEmpty() || !localPathExistsFromSource(source)) {
            continue;
        }

        const QString displaySource = mediaThumbnailSourceForSource(source);
        if (displaySource.isEmpty()) {
            continue;
        }

        row->insert(albumDisplaySourceKey(ready), displaySource);
        row->insert(albumDisplayFileIdKey(ready), row->value(albumFileIdKey(i)).toString());
        row->insert(albumDisplayLocalPathKey(ready), row->value(albumMediaLocalPathKey(i)).toString());
        row->insert(albumDisplayFullSourceKey(ready), source);
        ++ready;
    }

    row->insert(QString::fromLatin1("albumReadyCount"), ready);
    for (int i = ready; i < kMaxAlbumItems; ++i) {
        row->insert(albumDisplaySourceKey(i), QString());
        row->insert(albumDisplayFileIdKey(i), QString());
        row->insert(albumDisplayLocalPathKey(i), QString());
        row->insert(albumDisplayFullSourceKey(i), QString());
    }
    refreshPhotoThumbFields(row);
}

void setAlbumSlot(QVariantMap *row, int index, const QString &messageId, const QString &fileId,
        const QString &mediaSource, const QString &mediaLocalPath)
{
    if (!row || index < 0 || index >= kMaxAlbumItems) {
        return;
    }
    row->insert(albumMessageIdKey(index), messageId);
    row->insert(albumFileIdKey(index), fileId);
    row->insert(albumMediaSourceKey(index), mediaSource);
    row->insert(albumMediaLocalPathKey(index), mediaLocalPath);
}

bool compactAlbumSlots(QVariantMap *row)
{
    if (!row) {
        return false;
    }

    const int originalCount = normalizedAlbumCount(*row);
    if (originalCount <= 0) {
        refreshAlbumDisplayFields(row);
        return false;
    }

    QList<AlbumSlotValue> kept;
    QStringList seen;
    bool changed = false;
    for (int i = 0; i < originalCount; ++i) {
        AlbumSlotValue slot;
        slot.messageId = row->value(albumMessageIdKey(i)).toString();
        slot.fileId = row->value(albumFileIdKey(i)).toString();
        slot.mediaSource = row->value(albumMediaSourceKey(i)).toString();
        slot.mediaLocalPath = row->value(albumMediaLocalPathKey(i)).toString();

        if (isEmptyAlbumSlot(slot)) {
            changed = true;
            continue;
        }
        if (isFallbackPollutedAlbumSlot(*row, i)) {
            appendLog(QString::fromLatin1("album polluted slot pruned: row=%1 slot=%2 file=%3 source=%4")
                    .arg(row->value(QString::fromLatin1("messageId")).toString())
                    .arg(i)
                    .arg(slot.fileId)
                    .arg(slot.mediaSource));
            changed = true;
            continue;
        }

        const QString dedupKey = albumSlotDedupKey(slot);
        if (!dedupKey.isEmpty() && seen.contains(dedupKey)) {
            changed = true;
            continue;
        }
        if (!dedupKey.isEmpty()) {
            seen.append(dedupKey);
        }
        kept.append(slot);
    }

    if (kept.isEmpty() && isPhotoAlbumRow(*row)) {
        AlbumSlotValue slot;
        slot.messageId = row->value(QString::fromLatin1("messageId")).toString();
        slot.fileId = row->value(QString::fromLatin1("fileId")).toString();
        slot.mediaSource = row->value(QString::fromLatin1("mediaSource")).toString();
        slot.mediaLocalPath = row->value(QString::fromLatin1("mediaLocalPath")).toString();
        if (!isEmptyAlbumSlot(slot)) {
            kept.append(slot);
        }
    }

    const int newCount = kept.size() < kMaxAlbumItems ? kept.size() : kMaxAlbumItems;
    if (newCount != originalCount) {
        changed = true;
    }
    row->insert(QString::fromLatin1("albumCount"), newCount);
    for (int i = 0; i < kMaxAlbumItems; ++i) {
        if (i < newCount) {
            const AlbumSlotValue &slot = kept.at(i);
            const bool slotChanged = row->value(albumMessageIdKey(i)).toString() != slot.messageId
                    || row->value(albumFileIdKey(i)).toString() != slot.fileId
                    || row->value(albumMediaSourceKey(i)).toString() != slot.mediaSource
                    || row->value(albumMediaLocalPathKey(i)).toString() != slot.mediaLocalPath;
            setAlbumSlot(row, i, slot.messageId, slot.fileId, slot.mediaSource, slot.mediaLocalPath);
            changed = changed || slotChanged;
        } else {
            AlbumSlotValue existing;
            existing.messageId = row->value(albumMessageIdKey(i)).toString();
            existing.fileId = row->value(albumFileIdKey(i)).toString();
            existing.mediaSource = row->value(albumMediaSourceKey(i)).toString();
            existing.mediaLocalPath = row->value(albumMediaLocalPathKey(i)).toString();
            if (!isEmptyAlbumSlot(existing)) {
                changed = true;
            }
            clearAlbumSlot(row, i);
        }
    }

    refreshAlbumDisplayFields(row);
    return changed;
}

bool updateAlbumSlot(QVariantMap *row, int index, const QString &messageId, const QString &fileId,
        const QString &mediaSource, const QString &mediaLocalPath)
{
    if (!row || index < 0 || index >= kMaxAlbumItems) {
        return false;
    }

    bool changed = false;
    if (!messageId.isEmpty() && row->value(albumMessageIdKey(index)).toString() != messageId) {
        row->insert(albumMessageIdKey(index), messageId);
        changed = true;
    }
    if (!fileId.isEmpty() && row->value(albumFileIdKey(index)).toString() != fileId) {
        row->insert(albumFileIdKey(index), fileId);
        changed = true;
    }
    if (!mediaSource.isEmpty() && row->value(albumMediaSourceKey(index)).toString() != mediaSource) {
        row->insert(albumMediaSourceKey(index), mediaSource);
        changed = true;
    }
    if (!mediaLocalPath.isEmpty()
            && row->value(albumMediaLocalPathKey(index)).toString() != mediaLocalPath) {
        row->insert(albumMediaLocalPathKey(index), mediaLocalPath);
        changed = true;
    }
    return changed;
}

int albumSlotIndexForMessage(const QVariantMap &row, const QString &messageId, const QString &fileId)
{
    const int count = normalizedAlbumCount(row);
    for (int i = 0; i < count; ++i) {
        if (!messageId.isEmpty() && row.value(albumMessageIdKey(i)).toString() == messageId) {
            return i;
        }
        if (!fileId.isEmpty() && row.value(albumFileIdKey(i)).toString() == fileId) {
            return i;
        }
    }
    return -1;
}

bool updateAlbumSlotMediaSource(QVariantMap *row, const QString &fileId,
        const QString &source, const QString &localPath)
{
    if (!row || fileId.isEmpty() || source.isEmpty()) {
        return false;
    }

    bool changed = false;
    const int count = normalizedAlbumCount(*row);
    for (int i = 0; i < count; ++i) {
        if (row->value(albumFileIdKey(i)).toString() != fileId) {
            continue;
        }
        if (row->value(albumMediaSourceKey(i)).toString() != source) {
            row->insert(albumMediaSourceKey(i), source);
            changed = true;
        }
        if (!localPath.isEmpty()
                && row->value(albumMediaLocalPathKey(i)).toString() != localPath) {
            row->insert(albumMediaLocalPathKey(i), localPath);
            changed = true;
        }
    }
    return changed;
}

void appendSeenMessageId(QStringList *seenIds, const QString &messageId)
{
    if (!seenIds || messageId.trimmed().isEmpty() || seenIds->contains(messageId)) {
        return;
    }
    seenIds->append(messageId);
}

void appendSeenMessageIdsForRow(QStringList *seenIds, const QVariantMap &row)
{
    appendSeenMessageId(seenIds, row.value(QString::fromLatin1("messageId")).toString());
    const int count = normalizedAlbumCount(row);
    for (int i = 0; i < count; ++i) {
        appendSeenMessageId(seenIds, row.value(albumMessageIdKey(i)).toString());
    }
}

void initializeAlbumFields(QVariantMap *row)
{
    if (!row) {
        return;
    }
    if (!isPhotoAlbumRow(*row)) {
        row->insert(QString::fromLatin1("albumCount"), 0);
        refreshAlbumDisplayFields(row);
        return;
    }

    row->insert(QString::fromLatin1("albumCount"), 1);
    setAlbumSlot(row, 0,
            row->value(QString::fromLatin1("messageId")).toString(),
            row->value(QString::fromLatin1("fileId")).toString(),
            row->value(QString::fromLatin1("mediaSource")).toString(),
            row->value(QString::fromLatin1("mediaLocalPath")).toString());
    refreshAlbumDisplayFields(row);
}

void readCachedAlbumFields(QVariantMap *row, const QString &line)
{
    if (!row) {
        return;
    }

    bool countOk = false;
    int count = static_cast<int>(jsonIntegerValue(line, QString::fromLatin1("album_count"), &countOk));
    if (!countOk || count <= 0) {
        initializeAlbumFields(row);
        return;
    }
    if (count > kMaxAlbumItems) {
        count = kMaxAlbumItems;
    }

    row->insert(QString::fromLatin1("albumCount"), count);
    for (int i = 0; i < count; ++i) {
        bool messageOk = false;
        const qint64 slotMessageId = jsonIntegerValue(line, albumEventMessageIdKey(i), &messageOk);
        bool fileOk = false;
        const qint64 slotFileId = jsonIntegerValue(line, albumEventFileIdKey(i), &fileOk);
        QString messageId = messageOk ? QString::number(slotMessageId) : QString();
        QString fileId = fileOk && slotFileId > 0 ? QString::number(slotFileId) : QString();
        QString source = jsonStringValue(line, albumEventMediaSourceKey(i));
        QString localPath = jsonStringValue(line, albumEventMediaLocalPathKey(i));
        if (i == 0) {
            if (messageId.isEmpty()) {
                messageId = row->value(QString::fromLatin1("messageId")).toString();
            }
            if (fileId.isEmpty()) {
                fileId = row->value(QString::fromLatin1("fileId")).toString();
            }
            if (source.isEmpty()) {
                source = row->value(QString::fromLatin1("mediaSource")).toString();
            }
            if (localPath.isEmpty()) {
                localPath = row->value(QString::fromLatin1("mediaLocalPath")).toString();
            }
        }
        setAlbumSlot(row, i, messageId, fileId, source, localPath);
    }
    compactAlbumSlots(row);
}

bool mergePhotoAlbumRow(ArrayDataModel *model, const QVariantMap &incoming)
{
    if (!model || !isPhotoAlbumRow(incoming)) {
        return false;
    }

    const QString chatId = incoming.value(QString::fromLatin1("chatId")).toString();
    const QString albumId = incoming.value(QString::fromLatin1("mediaAlbumId")).toString();
    const QString messageId = incoming.value(QString::fromLatin1("messageId")).toString();
    const QString fileId = incoming.value(QString::fromLatin1("fileId")).toString();
    for (int i = 0; i < model->size(); ++i) {
        QVariantMap row = model->value(i).toMap();
        if (row.value(QString::fromLatin1("chatId")).toString() != chatId
                || row.value(QString::fromLatin1("mediaAlbumId")).toString() != albumId) {
            continue;
        }

        bool changed = compactAlbumSlots(&row);
        int count = normalizedAlbumCount(row);
        int slot = albumSlotIndexForMessage(row, messageId, fileId);
        if (slot < 0 && count < kMaxAlbumItems) {
            slot = count;
            ++count;
            row.insert(QString::fromLatin1("albumCount"), count);
            changed = true;
        }
        if (slot >= 0) {
            changed = updateAlbumSlot(&row, slot, messageId, fileId,
                    incoming.value(QString::fromLatin1("mediaSource")).toString(),
                    incoming.value(QString::fromLatin1("mediaLocalPath")).toString()) || changed;
        }

        const QString incomingText = incoming.value(QString::fromLatin1("text")).toString();
        if (!incomingText.trimmed().isEmpty()
                && row.value(QString::fromLatin1("text")).toString().trimmed().isEmpty()) {
            row.insert(QString::fromLatin1("text"), incomingText);
            changed = true;
        }

        if (changed) {
            compactAlbumSlots(&row);
            model->replace(i, QVariant(row));
            updateMessageGroupMarkers(model);
        }
        return true;
    }
    return false;
}

void loadAvatarSourceCache(QMap<QString, QString> *photoFileSources)
{
    if (!photoFileSources) {
        return;
    }

    QFile file(QString::fromLatin1(kAvatarSourceCachePath));
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return;
    }

    int loaded = 0;
    while (!file.atEnd()) {
        const QString line = QString::fromUtf8(file.readLine()).trimmed();
        const int tab = line.indexOf(QLatin1Char('\t'));
        if (tab <= 0) {
            continue;
        }
        const QString fileId = line.left(tab).trimmed();
        const QString source = line.mid(tab + 1).trimmed();
        if (!fileId.isEmpty() && localPathExistsFromSource(source)) {
            photoFileSources->insert(fileId, source);
            ++loaded;
        }
    }
    if (loaded > 0) {
        appendLog(QString::fromLatin1("avatar source cache load count=%1").arg(loaded));
    }
}

void writeAvatarSourceCache(const QMap<QString, QString> &photoFileSources)
{
    ensureLogDir();
    QFile file(QString::fromLatin1(kAvatarSourceCachePath));
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        appendLog(QString::fromLatin1("avatar source cache write failed"));
        return;
    }

    int written = 0;
    for (QMap<QString, QString>::const_iterator it = photoFileSources.constBegin();
            it != photoFileSources.constEnd(); ++it) {
        if (it.key().trimmed().isEmpty() || !localPathExistsFromSource(it.value())) {
            continue;
        }
        file.write(it.key().toLatin1());
        file.write("\t");
        file.write(it.value().toUtf8());
        file.write("\n");
        ++written;
    }
    file.flush();
    appendLog(QString::fromLatin1("avatar source cache write count=%1").arg(written));
}

int removeFileIfPresent(const QString &path)
{
    if (path.trimmed().isEmpty() || !QFileInfo(path).exists()) {
        return 0;
    }
    return QFile::remove(path) ? 1 : 0;
}

int removeFilesMatching(const QString &dirPath, const QStringList &filters)
{
    QDir dir(dirPath);
    if (!dir.exists()) {
        return 0;
    }

    int removed = 0;
    const QFileInfoList files = dir.entryInfoList(filters, QDir::Files | QDir::Hidden | QDir::NoSymLinks);
    for (int i = 0; i < files.size(); ++i) {
        if (QFile::remove(files.at(i).absoluteFilePath())) {
            ++removed;
        }
    }
    return removed;
}

int removeDirectoryTree(const QString &path)
{
    QDir dir(path);
    if (!dir.exists()) {
        return 0;
    }

    int removed = 0;
    const QFileInfoList entries = dir.entryInfoList(QDir::NoDotAndDotDot
            | QDir::Files | QDir::Dirs | QDir::Hidden | QDir::System);
    for (int i = 0; i < entries.size(); ++i) {
        const QFileInfo entry = entries.at(i);
        if (entry.isDir()) {
            removed += removeDirectoryTree(entry.absoluteFilePath());
            if (QDir().rmdir(entry.absoluteFilePath())) {
                ++removed;
            }
        } else if (QFile::remove(entry.absoluteFilePath())) {
            ++removed;
        }
    }
    if (QDir().rmdir(path)) {
        ++removed;
    }
    return removed;
}

QString fileSizeText(qint64 bytes)
{
    if (bytes <= 0) {
        return QString();
    }

    const double gb = bytes / 1073741824.0;
    if (gb >= 1.0) {
        return QString::fromLatin1("%1 GB").arg(gb, 0, 'f', gb >= 10.0 ? 0 : 1);
    }
    const double mb = bytes / 1048576.0;
    if (mb >= 1.0) {
        return QString::fromLatin1("%1 MB").arg(mb, 0, 'f', mb >= 10.0 ? 0 : 1);
    }
    const double kb = bytes / 1024.0;
    if (kb >= 1.0) {
        return QString::fromLatin1("%1 KB").arg(kb, 0, 'f', kb >= 10.0 ? 0 : 1);
    }
    return QString::fromLatin1("%1 B").arg(bytes);
}

void updateChatAvatarSource(ArrayDataModel *model, const QString &photoSmallId, const QString &avatarSource)
{
    if (!model || photoSmallId.isEmpty() || avatarSource.isEmpty()) {
        return;
    }

    for (int i = 0; i < model->size(); ++i) {
        QVariantMap row = model->value(i).toMap();
        if (row.value(QString::fromLatin1("photoSmallId")).toString() != photoSmallId) {
            continue;
        }
        if (row.value(QString::fromLatin1("avatarSource")).toString() == avatarSource) {
            continue;
        }
        row.insert(QString::fromLatin1("avatarSource"), avatarSource);
        model->replace(i, QVariant(row));
    }
}

int updateChatUnreadText(ArrayDataModel *model, const QString &chatId, const QString &unreadText)
{
    if (!model || chatId.isEmpty()) {
        return 0;
    }

    int updated = 0;
    for (int i = 0; i < model->size(); ++i) {
        QVariantMap row = model->value(i).toMap();
        if (row.value(QString::fromLatin1("chatId")).toString() != chatId
                || row.value(QString::fromLatin1("unreadText")).toString() == unreadText) {
            continue;
        }
        row.insert(QString::fromLatin1("unreadText"), unreadText);
        model->replace(i, QVariant(row));
        ++updated;
    }
    return updated;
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

void updateMessageAvatarSource(ArrayDataModel *model, const QString &photoSmallId, const QString &avatarSource)
{
    if (!model || photoSmallId.isEmpty() || avatarSource.isEmpty()) {
        return;
    }

    for (int i = 0; i < model->size(); ++i) {
        QVariantMap row = model->value(i).toMap();
        if (row.value(QString::fromLatin1("senderPhotoSmallId")).toString() != photoSmallId) {
            continue;
        }
        if (row.value(QString::fromLatin1("senderAvatarSource")).toString() == avatarSource) {
            continue;
        }
#ifndef QT_NO_DEBUG
        appendLog(QString::fromLatin1("MSG_AVATAR_APPLY row=%1 id=%2 senderKey=%3 photoId=%4")
                .arg(i)
                .arg(row.value(QString::fromLatin1("messageId")).toString())
                .arg(messageRowSenderKey(row))
                .arg(photoSmallId));
#endif
        row.insert(QString::fromLatin1("senderAvatarSource"), avatarSource);
        model->replace(i, QVariant(row));
    }
}

int updateMessageMediaSource(ArrayDataModel *model, const QString &fileId, const QString &source, const QString &localPath)
{
    if (!model || fileId.isEmpty() || source.isEmpty()) {
        return 0;
    }

    int updated = 0;
    for (int i = 0; i < model->size(); ++i) {
        QVariantMap row = model->value(i).toMap();
        bool changed = compactAlbumSlots(&row);
        if (row.value(QString::fromLatin1("fileId")).toString() == fileId) {
            if (row.value(QString::fromLatin1("mediaSource")).toString() != source) {
                row.insert(QString::fromLatin1("mediaSource"), source);
                changed = true;
            }
            if (!localPath.isEmpty()
                    && row.value(QString::fromLatin1("mediaLocalPath")).toString() != localPath) {
                row.insert(QString::fromLatin1("mediaLocalPath"), localPath);
                changed = true;
            }
        }
        if (updateAlbumSlotMediaSource(&row, fileId, source, localPath)) {
            changed = true;
        }
        if (!changed) {
            continue;
        }
        compactAlbumSlots(&row);
        model->replace(i, QVariant(row));
        ++updated;
    }
    return updated;
}

int updateLatestOutgoingPhotoMediaFallback(ArrayDataModel *model, const QString &fileId,
        const QString &source, const QString &localPath)
{
    if (!model || source.isEmpty()) {
        return 0;
    }

    for (int i = model->size() - 1; i >= 0; --i) {
        QVariantMap row = model->value(i).toMap();
        if (!row.value(QString::fromLatin1("outgoing")).toBool()
                || row.value(QString::fromLatin1("mediaType")).toString() != QString::fromLatin1("photo")) {
            continue;
        }

        bool changed = compactAlbumSlots(&row);
        const QString rowFileId = row.value(QString::fromLatin1("fileId")).toString().trimmed();
        int slot = albumSlotIndexForMessage(row, QString(), fileId);
        const bool directFileEmpty = rowFileId.isEmpty();
        const bool directFileMatch = !fileId.trimmed().isEmpty() && rowFileId == fileId.trimmed();
        if (!directFileEmpty && !directFileMatch && slot < 0) {
            continue;
        }

        if ((directFileEmpty || directFileMatch)
                && row.value(QString::fromLatin1("mediaSource")).toString().isEmpty()) {
            row.insert(QString::fromLatin1("mediaSource"), source);
            changed = true;
        }
        if (!fileId.isEmpty() && directFileEmpty) {
            row.insert(QString::fromLatin1("fileId"), fileId);
            changed = true;
        }
        if ((directFileEmpty || directFileMatch)
                && !localPath.isEmpty()
                && row.value(QString::fromLatin1("mediaLocalPath")).toString().isEmpty()) {
            row.insert(QString::fromLatin1("mediaLocalPath"), localPath);
            changed = true;
        }

        int count = normalizedAlbumCount(row);
        if (count <= 0 && (directFileEmpty || directFileMatch)
                && !row.value(QString::fromLatin1("mediaSource")).toString().isEmpty()) {
            count = 1;
            row.insert(QString::fromLatin1("albumCount"), count);
            setAlbumSlot(&row, 0,
                    row.value(QString::fromLatin1("messageId")).toString(),
                    row.value(QString::fromLatin1("fileId")).toString(),
                    row.value(QString::fromLatin1("mediaSource")).toString(),
                    row.value(QString::fromLatin1("mediaLocalPath")).toString());
            changed = true;
        }
        if (count > 0) {
            slot = albumSlotIndexForMessage(row, QString(), fileId);
            if (slot < 0 && (directFileEmpty || directFileMatch)) {
                slot = 0;
            }
            if (slot >= 0) {
                changed = updateAlbumSlot(&row, slot,
                        row.value(albumMessageIdKey(slot)).toString().isEmpty()
                                ? row.value(QString::fromLatin1("messageId")).toString()
                                : row.value(albumMessageIdKey(slot)).toString(),
                        fileId,
                        source,
                        localPath) || changed;
            }
        }

        if (!changed) {
            return 0;
        }
        compactAlbumSlots(&row);
        model->replace(i, QVariant(row));
        return 1;
    }
    appendLog(QString::fromLatin1("message media fallback ignored: id=%1 path=%2 rows=%3")
            .arg(fileId)
            .arg(localPath)
            .arg(model->size()));
    return 0;
}

bool isMediaFallbackText(const QString &text, const QString &mediaType, const QString &fileName)
{
    const QString trimmed = text.trimmed();
    if (trimmed.isEmpty()) {
        return false;
    }
    if (trimmed == QString::fromLatin1("[message]")
            || trimmed == QString::fromLatin1("[messagePhoto]")
            || trimmed == QString::fromLatin1("[messageDocument]")) {
        return true;
    }
    if (mediaType == QString::fromLatin1("photo")
            && trimmed == QString::fromLatin1("Photo")) {
        return true;
    }
    if (mediaType == QString::fromLatin1("document")
            && (trimmed == QString::fromLatin1("File")
                || (!fileName.isEmpty() && trimmed == fileName))) {
        return true;
    }
    return false;
}

QString normalizedMessageTextForLine(const QString &line, const QString &mediaType,
        const QString &contentType, const QString &fileName)
{
    QString text = jsonStringValue(line, QString::fromLatin1("text"));
    if (isMediaFallbackText(text, mediaType, fileName)) {
        text.clear();
    }
    if (text.isEmpty()) {
        return (mediaType == QString::fromLatin1("photo") || mediaType == QString::fromLatin1("document"))
                ? QString()
                : (contentType.isEmpty() ? QString::fromLatin1("[message]") : contentType);
    }
    return text;
}

int updateExistingMessageMediaInfoFromLine(ArrayDataModel *model, const QString &line,
        const QString &currentChatId, const QMap<QString, QString> *mediaFileSources)
{
    if (!model || currentChatId.isEmpty() || !isMessageEventLine(line)) {
        return 0;
    }

    bool chatOk = false;
    const qint64 chatId = jsonIntegerValue(line, QString::fromLatin1("chat_id"), &chatOk);
    const QString chatIdText = chatOk ? QString::number(chatId) : QString();
    if (chatIdText != currentChatId) {
        return 0;
    }

    bool messageOk = false;
    const qint64 messageId = jsonIntegerValue(line, QString::fromLatin1("id"), &messageOk);
    const QString messageIdText = messageOk ? QString::number(messageId) : QString();
    if (messageIdText.isEmpty()) {
        return 0;
    }

    QString contentType = jsonStringValue(line, QString::fromLatin1("content_type"));
    if (contentType.isEmpty()) {
        contentType = jsonStringValue(line, QString::fromLatin1("@type"));
    }
    const QString mediaType = jsonStringValue(line, QString::fromLatin1("media_type"));
    bool albumOk = false;
    const qint64 mediaAlbumId = jsonIntegerValue(line, QString::fromLatin1("media_album_id"), &albumOk);
    const QString mediaAlbumIdText = albumOk && mediaAlbumId != 0 ? QString::number(mediaAlbumId) : QString();

    bool fileOk = false;
    const qint64 fileId = jsonIntegerValue(line, QString::fromLatin1("file_id"), &fileOk);
    const QString fileIdText = fileOk && fileId > 0 ? QString::number(fileId) : QString();
    bool fileSizeOk = false;
    const qint64 fileSize = jsonIntegerValue(line, QString::fromLatin1("file_size"), &fileSizeOk);
    const QString fileSizeValue = fileSizeOk && fileSize > 0 ? QString::number(fileSize) : QString();
    const QString fileName = jsonStringValue(line, QString::fromLatin1("file_name"));
    const QString incomingText = normalizedMessageTextForLine(line, mediaType, contentType, fileName);
    QString mediaSource = jsonStringValue(line, QString::fromLatin1("media_source"));
    const QString mediaLocalPath = jsonStringValue(line, QString::fromLatin1("media_local_path"));
    if (mediaSource.isEmpty() && mediaFileSources && !fileIdText.isEmpty()) {
        mediaSource = mediaFileSources->value(fileIdText);
    }

    int updated = 0;
    for (int i = 0; i < model->size(); ++i) {
        QVariantMap row = model->value(i).toMap();
        if (row.value(QString::fromLatin1("chatId")).toString() != currentChatId) {
            continue;
        }

        const bool directMessage = row.value(QString::fromLatin1("messageId")).toString() == messageIdText;
        const int albumSlot = albumSlotIndexForMessage(row, messageIdText, fileIdText);
        const bool albumMessage = !mediaAlbumIdText.isEmpty()
                && row.value(QString::fromLatin1("mediaAlbumId")).toString() == mediaAlbumIdText
                && albumSlot >= 0;
        if (!directMessage && !albumMessage) {
            continue;
        }

        bool changed = false;
        if (directMessage && !contentType.isEmpty()
                && row.value(QString::fromLatin1("contentType")).toString() != contentType) {
            row.insert(QString::fromLatin1("contentType"), contentType);
            changed = true;
        }
        if (directMessage && !mediaType.isEmpty()
                && row.value(QString::fromLatin1("mediaType")).toString() != mediaType) {
            row.insert(QString::fromLatin1("mediaType"), mediaType);
            changed = true;
        }
        if (directMessage && !mediaAlbumIdText.isEmpty()
                && row.value(QString::fromLatin1("mediaAlbumId")).toString() != mediaAlbumIdText) {
            row.insert(QString::fromLatin1("mediaAlbumId"), mediaAlbumIdText);
            changed = true;
        }
        if (directMessage && !fileIdText.isEmpty()
                && row.value(QString::fromLatin1("fileId")).toString() != fileIdText) {
            row.insert(QString::fromLatin1("fileId"), fileIdText);
            changed = true;
        }
        if (directMessage && !fileName.isEmpty()
                && row.value(QString::fromLatin1("fileName")).toString() != fileName) {
            row.insert(QString::fromLatin1("fileName"), fileName);
            changed = true;
        }
        if (directMessage && !fileSizeValue.isEmpty()
                && row.value(QString::fromLatin1("fileSize")).toString() != fileSizeValue) {
            row.insert(QString::fromLatin1("fileSize"), fileSizeValue);
            row.insert(QString::fromLatin1("fileSizeText"), fileSizeText(fileSize));
            changed = true;
        }
        if (directMessage && !mediaSource.isEmpty()
                && row.value(QString::fromLatin1("mediaSource")).toString() != mediaSource) {
            row.insert(QString::fromLatin1("mediaSource"), mediaSource);
            changed = true;
        }
        if (directMessage && !mediaLocalPath.isEmpty()
                && row.value(QString::fromLatin1("mediaLocalPath")).toString() != mediaLocalPath) {
            row.insert(QString::fromLatin1("mediaLocalPath"), mediaLocalPath);
            changed = true;
        }
        if (albumSlot >= 0) {
            changed = updateAlbumSlot(&row, albumSlot, messageIdText, fileIdText,
                    mediaSource, mediaLocalPath) || changed;
        }

        const QString existingText = row.value(QString::fromLatin1("text")).toString();
        if (!incomingText.isEmpty()
                && (existingText.trimmed().isEmpty()
                    || isMediaFallbackText(existingText, mediaType, fileName))) {
            row.insert(QString::fromLatin1("text"), incomingText);
            changed = true;
        } else if (incomingText.isEmpty()
                && (mediaType == QString::fromLatin1("photo") || mediaType == QString::fromLatin1("document"))
                && isMediaFallbackText(existingText, mediaType, fileName)) {
            row.insert(QString::fromLatin1("text"), QString());
            changed = true;
        }

        if (changed) {
            refreshAlbumDisplayFields(&row);
            model->replace(i, QVariant(row));
            ++updated;
        }
    }
    return updated;
}

bool replacePendingOutgoingDuplicate(ArrayDataModel *model, const QVariantMap &row)
{
    if (!model || !row.value(QString::fromLatin1("outgoing")).toBool()) {
        return false;
    }

    const QString rowText = row.value(QString::fromLatin1("text")).toString().trimmed();
    if (rowText.isEmpty()) {
        return false;
    }

    const QString rowChatId = row.value(QString::fromLatin1("chatId")).toString();
    const qint64 rowDate = row.value(QString::fromLatin1("dateValue")).toLongLong();
    for (int i = model->size() - 1; i >= 0; --i) {
        QVariantList indexPath;
        indexPath << i;
        const QVariantMap existing = model->data(indexPath).toMap();
        if (!existing.value(QString::fromLatin1("outgoing")).toBool()) {
            continue;
        }
        if (existing.value(QString::fromLatin1("chatId")).toString() != rowChatId) {
            continue;
        }
        if (existing.value(QString::fromLatin1("text")).toString().trimmed() != rowText) {
            continue;
        }

        const QString existingState = existing.value(QString::fromLatin1("sendingState")).toString();
        const QString rowState = row.value(QString::fromLatin1("sendingState")).toString();
        const QString existingId = existing.value(QString::fromLatin1("messageId")).toString();
        const QString rowId = row.value(QString::fromLatin1("messageId")).toString();
        const qint64 existingDate = existing.value(QString::fromLatin1("dateValue")).toLongLong();
        const qint64 diff = rowDate > existingDate ? rowDate - existingDate : existingDate - rowDate;
        const bool looksLikePendingPair = !existingState.isEmpty()
                || !rowState.isEmpty()
                || existingId.startsWith(QLatin1Char('-'))
                || rowId.startsWith(QLatin1Char('-'))
                || existingDate == 0
                || rowDate == 0;
        if (looksLikePendingPair && diff <= 600) {
            model->replace(i, QVariant(row));
            return true;
        }
    }
    return false;
}

int reconcileOutgoingMessageId(ArrayDataModel *model, const QString &chatId,
        const QString &oldMessageId, const QString &newMessageId)
{
    if (!model || chatId.trimmed().isEmpty()
            || oldMessageId.trimmed().isEmpty()
            || newMessageId.trimmed().isEmpty()
            || oldMessageId == newMessageId) {
        return 0;
    }

    int oldIndex = -1;
    int newIndex = -1;
    for (int i = 0; i < model->size(); ++i) {
        const QVariantMap row = model->value(i).toMap();
        if (row.value(QString::fromLatin1("chatId")).toString() != chatId
                || !row.value(QString::fromLatin1("outgoing")).toBool()) {
            continue;
        }

        const QString id = row.value(QString::fromLatin1("messageId")).toString();
        if (id == oldMessageId) {
            oldIndex = i;
        } else if (id == newMessageId) {
            newIndex = i;
        }
    }

    if (oldIndex >= 0 && newIndex >= 0 && oldIndex != newIndex) {
        model->removeAt(oldIndex);
        updateMessageGroupMarkers(model);
        return -1;
    }

    if (oldIndex >= 0) {
        QVariantMap row = model->value(oldIndex).toMap();
        row.insert(QString::fromLatin1("messageId"), newMessageId);
        row.insert(QString::fromLatin1("sendingState"), QString());
        model->replace(oldIndex, QVariant(row));
        updateMessageGroupMarkers(model);
        return 1;
    }

    return 0;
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

bool appendChatRowFromLine(ArrayDataModel *model, const QString &line, QStringList *seenIds,
        const QMap<QString, QString> *photoFileSources = 0)
{
    if (!model || !isChatEventLine(line)) {
        return false;
    }

    bool idOk = false;
    const qint64 chatId = jsonIntegerValue(line, QString::fromLatin1("id"), &idOk);
    const QString chatIdText = idOk ? QString::number(chatId) : QString();

    QString title = jsonStringValue(line, QString::fromLatin1("title"));
    if (title.isEmpty()) {
        title = QString::fromLatin1("Untitled chat");
    }

    QString lastText = jsonStringValue(line, QString::fromLatin1("last_text"));
    if (lastText.isEmpty()) {
        const QString contentType = jsonStringValue(line, QString::fromLatin1("last_content_type"));
        if (!contentType.isEmpty()) {
            lastText = contentType;
        }
    }
    if (lastText.isEmpty()) {
        lastText = QString::fromLatin1("No recent messages");
    }

    bool unreadOk = false;
    const qint64 unread = jsonIntegerValue(line, QString::fromLatin1("unread_count"), &unreadOk);
    bool dateOk = false;
    const qint64 lastDate = jsonIntegerValue(line, QString::fromLatin1("last_date"), &dateOk);
    bool photoOk = false;
    const qint64 photoSmallId = jsonIntegerValue(line, QString::fromLatin1("photo_small_id"), &photoOk);
    const QString photoSmallIdText = photoOk && photoSmallId > 0 ? QString::number(photoSmallId) : QString();
    const bool muted = jsonBoolValue(line, QString::fromLatin1("muted"));
    const bool lastOutgoing = jsonBoolValue(line, QString::fromLatin1("last_outgoing"));
    QString avatarSource;
    if (photoFileSources && !photoSmallIdText.isEmpty()) {
        avatarSource = photoFileSources->value(photoSmallIdText);
    }
    if (avatarSource.isEmpty() && title == QString::fromLatin1("Telegram")) {
        avatarSource = QString::fromLatin1("asset:///icons/telegram.png");
    }

    QVariantMap row;
    row.insert(QString::fromLatin1("title"), title);
    row.insert(QString::fromLatin1("lastText"), lastText);
    row.insert(QString::fromLatin1("chatId"), chatIdText);
    row.insert(QString::fromLatin1("chatType"), jsonStringValue(line, QString::fromLatin1("chat_type")));
    row.insert(QString::fromLatin1("dateText"), dateOk ? formatChatDate(lastDate) : QString());
    row.insert(QString::fromLatin1("dateValue"), dateOk ? lastDate : 0);
    row.insert(QString::fromLatin1("unreadText"), (unreadOk && unread > 0) ? QString::number(unread) : QString());
    row.insert(QString::fromLatin1("photoSmallId"), photoSmallIdText);
    row.insert(QString::fromLatin1("avatarSource"), avatarSource);
    row.insert(QString::fromLatin1("avatarInitials"), avatarInitials(title));
    row.insert(QString::fromLatin1("avatarCircleSource"), avatarCircleSourceForText(title));
    row.insert(QString::fromLatin1("muted"), muted);
    row.insert(QString::fromLatin1("lastOutgoing"), lastOutgoing);

    const bool inserted = upsertChatRowNewestFirst(model, row);
    if (seenIds && !chatIdText.isEmpty() && !seenIds->contains(chatIdText)) {
        seenIds->append(chatIdText);
    }
    return inserted;
}

int loadChatCacheIntoModel(ArrayDataModel *model, QStringList *seenIds, QMap<QString, QString> *cacheLines,
        const QMap<QString, QString> *photoFileSources)
{
    if (!model) {
        return 0;
    }

    QFile file(QString::fromLatin1(kChatCachePath));
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return 0;
    }

    QTime timer;
    timer.start();
    int loaded = 0;
    while (!file.atEnd()) {
        const QByteArray bytes = file.readLine();
        const QString line = QString::fromUtf8(bytes.constData(), bytes.size()).trimmed();
        if (!isChatEventLine(line)) {
            continue;
        }
        const QString chatId = chatEventIdText(line);
        if (chatId.isEmpty()) {
            continue;
        }
        if (cacheLines) {
            cacheLines->insert(chatId, line);
        }
        if (appendChatRowFromLine(model, line, seenIds, photoFileSources)) {
            ++loaded;
        }
    }
    if (loaded > 0) {
        appendLog(QString::fromLatin1("chat cache load count=%1 elapsed_ms=%2")
                .arg(loaded).arg(timer.elapsed()));
    }
    return loaded;
}

void writeChatCacheLines(const QMap<QString, QString> &lines)
{
    if (lines.isEmpty()) {
        return;
    }

    QTime timer;
    timer.start();
    ensureLogDir();
    QFile file(QString::fromLatin1(kChatCachePath));
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        appendLog(QString::fromLatin1("chat cache write failed"));
        return;
    }

    for (QMap<QString, QString>::const_iterator it = lines.constBegin(); it != lines.constEnd(); ++it) {
        if (isChatEventLine(it.value())) {
            file.write(it.value().toUtf8());
            file.write("\n");
        }
    }
    file.flush();
    appendLog(QString::fromLatin1("chat cache write count=%1 elapsed_ms=%2")
            .arg(lines.size()).arg(timer.elapsed()));
}

QString messageCachePathForChat(const QString &chatId)
{
    const QByteArray digest = QCryptographicHash::hash(chatId.toUtf8(), QCryptographicHash::Md5).toHex();
    return QString::fromLatin1(kLogDir) + QString::fromLatin1("/message_cache_")
            + QString::fromLatin1(digest.constData()) + QString::fromLatin1(".jsonl");
}

QString jsonNumberOrZero(const QString &value)
{
    const QString trimmed = value.trimmed();
    return trimmed.isEmpty() ? QString::fromLatin1("0") : trimmed;
}

QString messageRowToEventLine(const QVariantMap &row)
{
    QString line = QString::fromLatin1("{\"type\":\"message\"");
    line += QString::fromLatin1(",\"chat_id\":") + jsonNumberOrZero(row.value(QString::fromLatin1("chatId")).toString());
    line += QString::fromLatin1(",\"id\":") + jsonNumberOrZero(row.value(QString::fromLatin1("messageId")).toString());
    line += QString::fromLatin1(",\"date\":") + QString::number(row.value(QString::fromLatin1("dateValue")).toLongLong());
    line += QString::fromLatin1(",\"outgoing\":")
            + (row.value(QString::fromLatin1("outgoing")).toBool() ? QString::fromLatin1("true") : QString::fromLatin1("false"));
    line += QString::fromLatin1(",\"sender_user_id\":")
            + jsonNumberOrZero(row.value(QString::fromLatin1("senderUserId")).toString());
    const QString senderChatId = row.value(QString::fromLatin1("senderChatId")).toString();
    if (!senderChatId.trimmed().isEmpty()) {
        line += QString::fromLatin1(",\"sender_chat_id\":") + jsonNumberOrZero(senderChatId);
    }
    line += QString::fromLatin1(",\"sender_name\":\"")
            + jsonEscapedFull(row.value(QString::fromLatin1("sender")).toString()) + QString::fromLatin1("\"");
    const QString senderPhotoId = row.value(QString::fromLatin1("senderPhotoSmallId")).toString();
    if (!senderPhotoId.trimmed().isEmpty()) {
        line += QString::fromLatin1(",\"sender_photo_small_id\":") + jsonNumberOrZero(senderPhotoId);
    }
    line += QString::fromLatin1(",\"content_type\":\"")
            + jsonEscapedFull(row.value(QString::fromLatin1("contentType")).toString()) + QString::fromLatin1("\"");
    line += QString::fromLatin1(",\"text\":\"")
            + jsonEscapedFull(row.value(QString::fromLatin1("text")).toString()) + QString::fromLatin1("\"");
    const QString mediaType = row.value(QString::fromLatin1("mediaType")).toString();
    if (!mediaType.isEmpty()) {
        line += QString::fromLatin1(",\"media_type\":\"") + jsonEscapedFull(mediaType) + QString::fromLatin1("\"");
    }
    const QString mediaAlbumId = row.value(QString::fromLatin1("mediaAlbumId")).toString();
    if (!mediaAlbumId.trimmed().isEmpty()) {
        line += QString::fromLatin1(",\"media_album_id\":") + jsonNumberOrZero(mediaAlbumId);
    }
    const QString fileId = row.value(QString::fromLatin1("fileId")).toString();
    if (!fileId.trimmed().isEmpty()) {
        line += QString::fromLatin1(",\"file_id\":") + jsonNumberOrZero(fileId);
    }
    const QString fileName = row.value(QString::fromLatin1("fileName")).toString();
    if (!fileName.isEmpty()) {
        line += QString::fromLatin1(",\"file_name\":\"") + jsonEscapedFull(fileName) + QString::fromLatin1("\"");
    }
    const QString fileSize = row.value(QString::fromLatin1("fileSize")).toString();
    if (!fileSize.trimmed().isEmpty()) {
        line += QString::fromLatin1(",\"file_size\":") + jsonNumberOrZero(fileSize);
    }
    const QString mediaSource = row.value(QString::fromLatin1("mediaSource")).toString();
    if (!mediaSource.isEmpty()) {
        line += QString::fromLatin1(",\"media_source\":\"") + jsonEscapedFull(mediaSource) + QString::fromLatin1("\"");
    }
    const QString mediaLocalPath = row.value(QString::fromLatin1("mediaLocalPath")).toString();
    if (!mediaLocalPath.isEmpty()) {
        line += QString::fromLatin1(",\"media_local_path\":\"") + jsonEscapedFull(mediaLocalPath) + QString::fromLatin1("\"");
    }
    const int albumCount = normalizedAlbumCount(row);
    if (albumCount > 0) {
        line += QString::fromLatin1(",\"album_count\":") + QString::number(albumCount);
        for (int i = 0; i < albumCount; ++i) {
            const QString albumMessageId = row.value(albumMessageIdKey(i)).toString();
            if (!albumMessageId.trimmed().isEmpty()) {
                line += QString::fromLatin1(",\"") + albumEventMessageIdKey(i)
                        + QString::fromLatin1("\":") + jsonNumberOrZero(albumMessageId);
            }
            const QString albumFileId = row.value(albumFileIdKey(i)).toString();
            if (!albumFileId.trimmed().isEmpty()) {
                line += QString::fromLatin1(",\"") + albumEventFileIdKey(i)
                        + QString::fromLatin1("\":") + jsonNumberOrZero(albumFileId);
            }
            const QString albumSource = row.value(albumMediaSourceKey(i)).toString();
            if (!albumSource.isEmpty()) {
                line += QString::fromLatin1(",\"") + albumEventMediaSourceKey(i)
                        + QString::fromLatin1("\":\"") + jsonEscapedFull(albumSource) + QString::fromLatin1("\"");
            }
            const QString albumLocalPath = row.value(albumMediaLocalPathKey(i)).toString();
            if (!albumLocalPath.isEmpty()) {
                line += QString::fromLatin1(",\"") + albumEventMediaLocalPathKey(i)
                        + QString::fromLatin1("\":\"") + jsonEscapedFull(albumLocalPath) + QString::fromLatin1("\"");
            }
        }
    }
    const QString replyText = row.value(QString::fromLatin1("replyText")).toString();
    if (!replyText.isEmpty()) {
        line += QString::fromLatin1(",\"reply_text\":\"") + jsonEscapedFull(replyText) + QString::fromLatin1("\"");
    }
    const QString replySender = row.value(QString::fromLatin1("replySender")).toString();
    if (!replySender.isEmpty()) {
        line += QString::fromLatin1(",\"reply_sender\":\"") + jsonEscapedFull(replySender) + QString::fromLatin1("\"");
    }
    const QString replySenderUserId = row.value(QString::fromLatin1("replySenderUserId")).toString();
    if (!replySenderUserId.trimmed().isEmpty()) {
        line += QString::fromLatin1(",\"reply_sender_user_id\":") + jsonNumberOrZero(replySenderUserId);
    }
    const QString replySenderChatId = row.value(QString::fromLatin1("replySenderChatId")).toString();
    if (!replySenderChatId.trimmed().isEmpty()) {
        line += QString::fromLatin1(",\"reply_sender_chat_id\":") + jsonNumberOrZero(replySenderChatId);
    }
    const QString replyId = row.value(QString::fromLatin1("replyMessageId")).toString();
    if (!replyId.trimmed().isEmpty()) {
        line += QString::fromLatin1(",\"reply_to_message_id\":") + jsonNumberOrZero(replyId);
    }
    const QString sendingState = row.value(QString::fromLatin1("sendingState")).toString();
    if (!sendingState.isEmpty()) {
        line += QString::fromLatin1(",\"sending_state\":\"") + jsonEscapedFull(sendingState) + QString::fromLatin1("\"");
    }
    line += QString::fromLatin1("}");
    return line;
}

void writeMessageCacheFromModel(ArrayDataModel *model, const QString &chatId)
{
    if (!model || chatId.trimmed().isEmpty()) {
        return;
    }

    QTime timer;
    timer.start();
    ensureLogDir();
    QFile file(messageCachePathForChat(chatId));
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        appendLog(QString::fromLatin1("message cache write failed chat=%1").arg(chatId));
        return;
    }

    int written = 0;
    for (int i = 0; i < model->size(); ++i) {
        QVariantMap row = model->value(i).toMap();
        if (row.value(QString::fromLatin1("chatId")).toString() != chatId) {
            continue;
        }
        compactAlbumSlots(&row);
        file.write(messageRowToEventLine(row).toUtf8());
        file.write("\n");
        ++written;
    }
    file.flush();
    appendLog(QString::fromLatin1("message cache write chat=%1 count=%2 elapsed_ms=%3")
            .arg(chatId).arg(written).arg(timer.elapsed()));
}

bool appendMessageRowFromLine(ArrayDataModel *model, const QString &line, const QString &currentChatId,
        QStringList *seenIds, bool chronological, const QMap<QString, QString> *photoFileSources = 0,
        const QMap<QString, QString> *mediaFileSources = 0)
{
    if (!model || currentChatId.isEmpty() || !isMessageEventLine(line)) {
        return false;
    }

    bool chatOk = false;
    const qint64 chatId = jsonIntegerValue(line, QString::fromLatin1("chat_id"), &chatOk);
    const QString chatIdText = chatOk ? QString::number(chatId) : QString();
    if (chatIdText != currentChatId) {
        return false;
    }

    bool messageOk = false;
    const qint64 messageId = jsonIntegerValue(line, QString::fromLatin1("id"), &messageOk);
    const QString messageIdText = messageOk ? QString::number(messageId) : QString();
    if (seenIds && !messageIdText.isEmpty() && seenIds->contains(messageIdText)) {
        const int updated = updateExistingMessageMediaInfoFromLine(model, line, currentChatId, mediaFileSources);
        if (updated > 0) {
            appendLog(QString::fromLatin1("message media metadata merged id=%1 rows=%2")
                    .arg(messageIdText).arg(updated));
        }
        return false;
    }

    QString contentType = jsonStringValue(line, QString::fromLatin1("content_type"));
    if (contentType.isEmpty()) {
        contentType = jsonStringValue(line, QString::fromLatin1("@type"));
    }
    const QString mediaType = jsonStringValue(line, QString::fromLatin1("media_type"));
    bool albumOk = false;
    const qint64 mediaAlbumId = jsonIntegerValue(line, QString::fromLatin1("media_album_id"), &albumOk);
    const QString mediaAlbumIdText = albumOk && mediaAlbumId != 0 ? QString::number(mediaAlbumId) : QString();

    bool senderOk = false;
    const qint64 senderUserId = jsonIntegerValue(line, QString::fromLatin1("sender_user_id"), &senderOk);
    const QString senderUserIdText = senderOk && senderUserId != 0 ? QString::number(senderUserId) : QString();
    bool senderChatOk = false;
    const qint64 senderChatId = jsonIntegerValue(line, QString::fromLatin1("sender_chat_id"), &senderChatOk);
    const QString senderChatIdText = senderChatOk && senderChatId != 0 ? QString::number(senderChatId) : QString();
    QString sender = jsonStringValue(line, QString::fromLatin1("sender_name"));
    if (sender.isEmpty()) {
        if (!senderUserIdText.isEmpty()) {
            sender = QString("user %1").arg(senderUserIdText);
        } else if (!senderChatIdText.isEmpty()) {
            sender = QString("chat %1").arg(senderChatIdText);
        } else {
            sender = QString::fromLatin1("Telegram");
        }
    }
    const QString senderKey = !senderUserIdText.isEmpty()
            ? QString::fromLatin1("u:%1").arg(senderUserIdText)
            : (!senderChatIdText.isEmpty()
                    ? QString::fromLatin1("c:%1").arg(senderChatIdText)
                    : QString::fromLatin1("n:%1").arg(sender));

    bool dateOk = false;
    const qint64 date = jsonIntegerValue(line, QString::fromLatin1("date"), &dateOk);
    const bool outgoing = jsonBoolValue(line, QString::fromLatin1("outgoing"),
            jsonBoolValue(line, QString::fromLatin1("is_outgoing")));
    const QString sendingState = jsonStringValue(line, QString::fromLatin1("sending_state"));
    bool senderPhotoOk = false;
    const qint64 senderPhotoSmallId = jsonIntegerValue(line, QString::fromLatin1("sender_photo_small_id"), &senderPhotoOk);
    const QString senderPhotoSmallIdText = senderPhotoOk && senderPhotoSmallId > 0 ? QString::number(senderPhotoSmallId) : QString();
    QString senderAvatarSource;
    if (photoFileSources && !senderPhotoSmallIdText.isEmpty()) {
        senderAvatarSource = photoFileSources->value(senderPhotoSmallIdText);
    }
    bool fileOk = false;
    const qint64 fileId = jsonIntegerValue(line, QString::fromLatin1("file_id"), &fileOk);
    const QString fileIdText = fileOk && fileId > 0 ? QString::number(fileId) : QString();
    bool fileSizeOk = false;
    const qint64 fileSize = jsonIntegerValue(line, QString::fromLatin1("file_size"), &fileSizeOk);
    const QString fileSizeValue = fileSizeOk && fileSize > 0 ? QString::number(fileSize) : QString();
    const QString fileName = jsonStringValue(line, QString::fromLatin1("file_name"));
    const QString text = normalizedMessageTextForLine(line, mediaType, contentType, fileName);
    QString mediaSource = jsonStringValue(line, QString::fromLatin1("media_source"));
    const QString mediaLocalPath = jsonStringValue(line, QString::fromLatin1("media_local_path"));
    if (mediaSource.isEmpty() && mediaFileSources && !fileIdText.isEmpty()) {
        mediaSource = mediaFileSources->value(fileIdText);
    }

    QVariantMap row;
    row.insert(QString::fromLatin1("messageId"), messageIdText);
    row.insert(QString::fromLatin1("chatId"), chatIdText);
    row.insert(QString::fromLatin1("sender"), sender);
    row.insert(QString::fromLatin1("senderUserId"), senderUserIdText);
    row.insert(QString::fromLatin1("senderChatId"), senderChatIdText);
    row.insert(QString::fromLatin1("senderKey"), senderKey);
    row.insert(QString::fromLatin1("senderColor"), senderColorForText(sender));
    row.insert(QString::fromLatin1("senderInitials"), avatarInitials(sender));
    row.insert(QString::fromLatin1("senderPhotoSmallId"), senderPhotoSmallIdText);
    row.insert(QString::fromLatin1("senderAvatarSource"), senderAvatarSource);
    row.insert(QString::fromLatin1("senderAvatarCircleSource"), avatarCircleSourceForText(sender));
    row.insert(QString::fromLatin1("text"), text);
    row.insert(QString::fromLatin1("contentType"), contentType);
    row.insert(QString::fromLatin1("mediaType"), mediaType);
    row.insert(QString::fromLatin1("mediaAlbumId"), mediaAlbumIdText);
    row.insert(QString::fromLatin1("fileId"), fileIdText);
    row.insert(QString::fromLatin1("fileName"), fileName);
    row.insert(QString::fromLatin1("fileSize"), fileSizeValue);
    row.insert(QString::fromLatin1("fileSizeText"), fileSizeText(fileSize));
    row.insert(QString::fromLatin1("mediaSource"), mediaSource);
    row.insert(QString::fromLatin1("mediaLocalPath"), mediaLocalPath);
    row.insert(QString::fromLatin1("dateText"), dateOk ? formatChatDate(date) : QString());
    row.insert(QString::fromLatin1("dateValue"), dateOk ? date : 0);
    row.insert(QString::fromLatin1("outgoing"), outgoing);
    row.insert(QString::fromLatin1("sendingState"), sendingState);
    QString replyText = jsonStringValue(line, QString::fromLatin1("reply_text"));
    if (replyText.isEmpty()) {
        replyText = jsonStringValue(line, QString::fromLatin1("reply_to_text"));
    }
    if (replyText.isEmpty()) {
        replyText = jsonStringValue(line, QString::fromLatin1("reply_preview"));
    }
    QString replySender = jsonStringValue(line, QString::fromLatin1("reply_sender"));
    if (replySender.isEmpty()) {
        replySender = jsonStringValue(line, QString::fromLatin1("reply_to_sender"));
    }
    bool replySenderUserOk = false;
    const qint64 replySenderUserId = jsonIntegerValue(line, QString::fromLatin1("reply_sender_user_id"), &replySenderUserOk);
    const QString replySenderUserIdText = replySenderUserOk && replySenderUserId != 0 ? QString::number(replySenderUserId) : QString();
    bool replySenderChatOk = false;
    const qint64 replySenderChatId = jsonIntegerValue(line, QString::fromLatin1("reply_sender_chat_id"), &replySenderChatOk);
    const QString replySenderChatIdText = replySenderChatOk && replySenderChatId != 0 ? QString::number(replySenderChatId) : QString();
    bool replyMessageOk = false;
    const qint64 replyMessageId = jsonIntegerValue(line, QString::fromLatin1("reply_to_message_id"), &replyMessageOk);
    const QString replyMessageIdText = replyMessageOk && replyMessageId != 0 ? QString::number(replyMessageId) : QString();

    row.insert(QString::fromLatin1("replyText"), replyText);
    row.insert(QString::fromLatin1("replySender"), replySender);
    row.insert(QString::fromLatin1("replySenderUserId"), replySenderUserIdText);
    row.insert(QString::fromLatin1("replySenderChatId"), replySenderChatIdText);
    row.insert(QString::fromLatin1("replyMessageId"), replyMessageIdText);
    row.insert(QString::fromLatin1("replyColor"), senderColorForText(replySender.isEmpty() ? sender : replySender));
    row.insert(QString::fromLatin1("showSenderAvatar"), !outgoing);
    row.insert(QString::fromLatin1("showSenderName"), !outgoing);
    readCachedAlbumFields(&row, line);

#ifndef QT_NO_DEBUG
    appendLog(QString::fromLatin1("MSG_ROW_PARSE id=%1 date=%2 out=%3 senderKey=%4 sender=\"%5\" photoId=%6 chronological=%7")
            .arg(messageIdText)
            .arg(dateOk ? date : 0)
            .arg(debugBoolText(outgoing))
            .arg(senderKey)
            .arg(sender.left(80))
            .arg(senderPhotoSmallIdText)
            .arg(debugBoolText(chronological)));
#endif

    if (replacePendingOutgoingDuplicate(model, row)) {
        appendSeenMessageIdsForRow(seenIds, row);
        updateMessageGroupMarkers(model);
        return false;
    }

    if (mergePhotoAlbumRow(model, row)) {
        appendSeenMessageIdsForRow(seenIds, row);
        updateMessageGroupMarkers(model);
        return false;
    }

    if (chronological) {
        insertMessageRowChronological(model, row);
    } else {
        model->append(QVariant(row));
    }
    appendSeenMessageIdsForRow(seenIds, row);
    updateMessageGroupMarkers(model);
    return true;
}

int loadMessageCacheIntoModel(ArrayDataModel *model, const QString &chatId, QStringList *seenIds,
        const QMap<QString, QString> *photoFileSources, const QMap<QString, QString> *mediaFileSources)
{
    if (!model || chatId.trimmed().isEmpty()) {
        return 0;
    }

    QFile file(messageCachePathForChat(chatId));
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return 0;
    }

    QTime timer;
    timer.start();
    int loaded = 0;
    while (!file.atEnd()) {
        const QByteArray bytes = file.readLine();
        const QString line = QString::fromUtf8(bytes.constData(), bytes.size()).trimmed();
        if (appendMessageRowFromLine(model, line, chatId, seenIds, true, photoFileSources, mediaFileSources)) {
            ++loaded;
        }
    }
    if (loaded > 0) {
        appendLog(QString::fromLatin1("message cache load chat=%1 count=%2 elapsed_ms=%3")
                .arg(chatId).arg(loaded).arg(timer.elapsed()));
    }
    return loaded;
}

int updateMessageSenderInfo(ArrayDataModel *model, const QString &senderUserId, const QString &senderChatId,
        const QString &senderName, const QString &photoSmallId, const QMap<QString, QString> *photoFileSources)
{
    if (!model || senderName.trimmed().isEmpty()) {
        return 0;
    }

    int updated = 0;
    for (int i = 0; i < model->size(); ++i) {
        QVariantMap row = model->value(i).toMap();
        const bool userMatch = !senderUserId.trimmed().isEmpty()
                && row.value(QString::fromLatin1("senderUserId")).toString() == senderUserId;
        const bool chatMatch = !senderChatId.trimmed().isEmpty()
                && row.value(QString::fromLatin1("senderChatId")).toString() == senderChatId;
        const bool replyUserMatch = !senderUserId.trimmed().isEmpty()
                && row.value(QString::fromLatin1("replySenderUserId")).toString() == senderUserId;
        const bool replyChatMatch = !senderChatId.trimmed().isEmpty()
                && row.value(QString::fromLatin1("replySenderChatId")).toString() == senderChatId;
        if (!userMatch && !chatMatch && !replyUserMatch && !replyChatMatch) {
            continue;
        }

        if (userMatch || chatMatch) {
            row.insert(QString::fromLatin1("sender"), senderName);
            row.insert(QString::fromLatin1("senderColor"), senderColorForText(senderName));
            row.insert(QString::fromLatin1("senderInitials"), avatarInitials(senderName));
            row.insert(QString::fromLatin1("senderAvatarCircleSource"), avatarCircleSourceForText(senderName));
            if (!photoSmallId.trimmed().isEmpty()) {
                row.insert(QString::fromLatin1("senderPhotoSmallId"), photoSmallId);
                const QString avatarSource = photoFileSources ? photoFileSources->value(photoSmallId) : QString();
                if (!avatarSource.isEmpty()) {
                    row.insert(QString::fromLatin1("senderAvatarSource"), avatarSource);
                }
            }
        }
        if (replyUserMatch || replyChatMatch) {
            row.insert(QString::fromLatin1("replySender"), senderName);
            row.insert(QString::fromLatin1("replyColor"), senderColorForText(senderName));
        }
        model->replace(i, QVariant(row));
        ++updated;
    }
    if (updated > 0) {
        updateMessageGroupMarkers(model);
    }
    return updated;
}

int updateMessageReplyPreview(ArrayDataModel *model, const QString &chatId, const QString &messageId,
        const QString &replySender, const QString &replyText, const QString &replySenderUserId,
        const QString &replySenderChatId)
{
    if (!model || chatId.trimmed().isEmpty() || messageId.trimmed().isEmpty()) {
        return 0;
    }
    if (replySender.trimmed().isEmpty() && replyText.trimmed().isEmpty()) {
        return 0;
    }

    for (int i = 0; i < model->size(); ++i) {
        QVariantMap row = model->value(i).toMap();
        if (row.value(QString::fromLatin1("chatId")).toString() != chatId
                || row.value(QString::fromLatin1("messageId")).toString() != messageId) {
            continue;
        }

        row.insert(QString::fromLatin1("replySender"), replySender);
        row.insert(QString::fromLatin1("replyText"), replyText);
        row.insert(QString::fromLatin1("replySenderUserId"), replySenderUserId);
        row.insert(QString::fromLatin1("replySenderChatId"), replySenderChatId);
        row.insert(QString::fromLatin1("replyColor"),
                senderColorForText(replySender.trimmed().isEmpty()
                    ? row.value(QString::fromLatin1("sender")).toString()
                    : replySender));
        model->replace(i, QVariant(row));
        return 1;
    }
    return 0;
}

int appendChatRowsFromText(ArrayDataModel *model, const QString &text)
{
    if (!model) {
        return 0;
    }

    QStringList seenIds;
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

QString backendVersionDiagnosticSummary(const QString &text)
{
    if (text.contains(QString::fromLatin1("ERR unknown_command"))) {
        return QString::fromLatin1("LIMITATION_BACKEND_VERSION_COMMAND_UNSUPPORTED");
    }

    const QStringList prefixes = QStringList()
            << QString::fromLatin1("tdlib_version=")
            << QString::fromLatin1("TDLIB_VERSION ")
            << QString::fromLatin1("td_json_client_execute getOption(version):");
    for (int i = 0; i < prefixes.count(); ++i) {
        const QString prefix = prefixes.at(i);
        const int start = text.indexOf(prefix);
        if (start >= 0) {
            const int valueStart = start + prefix.length();
            int valueEnd = text.indexOf(QLatin1Char('\n'), valueStart);
            if (valueEnd < 0) {
                valueEnd = text.length();
            }
            const QString value = text.mid(valueStart, valueEnd - valueStart).trimmed();
            if (!value.isEmpty()) {
                return QString("TDLIB_VERSION_OBSERVED %1").arg(value);
            }
        }
    }

    if (text.contains(QString::fromLatin1("\"library_versions\""))) {
        return QString::fromLatin1("BACKEND_LIBRARY_VERSIONS_FIELD_OBSERVED_NO_TDLIB_VERSION_OPTION");
    }

    if (text.contains(QString::fromLatin1("BACKEND_READY"))
            || text.contains(QString::fromLatin1("\"backend_ready\""))) {
        return QString::fromLatin1("BACKEND_READY_NO_VERSION_OUTPUT");
    }

    return QString::fromLatin1("NO_BACKEND_VERSION_OUTPUT");
}
}

ApplicationUI::ApplicationUI() :
        QObject(),
        m_chatModel(new ArrayDataModel(this)),
        m_messageModel(new ArrayDataModel(this)),
        m_mainMenuModel(new ArrayDataModel(this)),
        m_contactModel(new ArrayDataModel(this)),
        m_backend(0),
        m_wakeNetwork(new QNetworkAccessManager(this)),
        m_wakePollReply(0),
        m_backendPollTimer(new QTimer(this)),
        m_autoRefreshTimer(new QTimer(this)),
        m_messageCacheWriteTimer(new QTimer(this)),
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
        m_uiTick(0)
{
    // a previous app instance (or its backend) still running would hold the
    // TDLib database lock and break every auth request in this instance
    reapStaleProcessFromPidFile(QString::fromLatin1(kAppPidFilePath),
            QStringList() << QString::fromLatin1("TGXBB10"));
    reapStaleProcessFromPidFile(QString::fromLatin1(kWrapperPidFilePath),
            QStringList() << QString::fromLatin1("tdlib_wrapper") << QString::fromLatin1("td_backend"));
    writePidToFile(QString::fromLatin1(kAppPidFilePath), static_cast<qint64>(getpid()));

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

    m_wakeHeartbeatTimer->setSingleShot(true);
    connect(m_wakeHeartbeatTimer, SIGNAL(timeout()), this, SLOT(onWakeHeartbeat()));

    m_wakeReconnectTimer->setSingleShot(true);
    connect(m_wakeReconnectTimer, SIGNAL(timeout()), this, SLOT(onWakeReconnect()));

    connect(Application::instance(), SIGNAL(thumbnail()), this, SLOT(onAppThumbnail()));
    connect(Application::instance(), SIGNAL(fullscreen()), this, SLOT(onAppFullscreen()));

    appendMenuItem(m_mainMenuModel, "연락처", "텔레그램 연락처", "asset:///icons/contacts.png", "contacts");
    appendMenuItem(m_mainMenuModel, "전화", "통화 목록", "asset:///icons/calls.png", "calls");
    appendMenuItem(m_mainMenuModel, "저장한 메시지", "나에게 보내기", "asset:///icons/bookmark.png", "saved");
    appendMenuItem(m_mainMenuModel, "설정", "알림 및 계정", "asset:///icons/settings.png", "settings");
    appendMenuItem(m_mainMenuModel, "친구 초대", "초대 링크 보내기", "asset:///icons/user.png", "invite");
    appendMenuItem(m_mainMenuModel, "도움말", "도움말과 정보", "asset:///icons/info.png", "help");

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
    qml->setContextProperty("mainMenuModel", m_mainMenuModel);
    qml->setContextProperty("contactModel", m_contactModel);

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

QString ApplicationUI::notificationMode() const
{
    return storedNotificationMode();
}

QString ApplicationUI::setNotificationMode(const QString &mode) const
{
    const QString normalized = normalizedNotificationMode(mode);
    if (normalized.isEmpty()) {
        writeSetting(kLastNotificationErrorKey, QString::fromLatin1("Invalid notification mode"));
        return QString::fromLatin1("Invalid notification mode");
    }

    writeSetting(kNotificationModeKey, normalized);
    appendLog(QString("push.settings notificationMode=%1").arg(normalized));
    return QString::fromLatin1("Notification mode saved");
}

QString ApplicationUI::privatePushVpsUrl() const
{
    return storedString(kPrivatePushVpsUrlKey);
}

QString ApplicationUI::setPrivatePushVpsUrl(const QString &url) const
{
    const QString trimmed = url.trimmed();
    if (!isValidPushUrl(trimmed)) {
        writeSetting(kLastNotificationErrorKey,
                QString::fromLatin1("Invalid VPS URL"));
        return QString::fromLatin1("Invalid VPS URL");
    }

    writeSetting(kPrivatePushVpsUrlKey, trimmed);
    appendLog(QString("push.settings privatePushVpsUrl=%1")
            .arg(trimmed.isEmpty() ? QString::fromLatin1("<empty>") : trimmed));
    return trimmed.isEmpty()
            ? QString::fromLatin1("VPS URL cleared")
            : QString::fromLatin1("VPS URL saved");
}

QString ApplicationUI::privatePushDeviceId() const
{
    return storedString(kPrivatePushDeviceIdKey);
}

QString ApplicationUI::setPrivatePushDeviceId(const QString &deviceId) const
{
    const QString trimmed = deviceId.trimmed();
    if (!isSafeDeviceId(trimmed)) {
        writeSetting(kLastNotificationErrorKey,
                QString::fromLatin1("Invalid device id"));
        return QString::fromLatin1("Invalid device id");
    }

    writeSetting(kPrivatePushDeviceIdKey, trimmed);
    appendLog(QString("push.settings deviceId=%1").arg(maskedDeviceId(trimmed)));
    return trimmed.isEmpty()
            ? QString::fromLatin1("Device id cleared")
            : QString::fromLatin1("Device id saved");
}

QString ApplicationUI::privatePushDeviceSecretMasked() const
{
    return maskedSecret(storedString(kPrivatePushDeviceSecretKey));
}

QString ApplicationUI::privatePushSimplePushEndpoint() const
{
    return storedString(kPrivatePushSimplePushEndpointKey);
}

QString ApplicationUI::privatePushWakeWebSocketUrl() const
{
    return storedString(kPrivatePushWakeWebSocketUrlKey);
}

QString ApplicationUI::privatePushPairingStatus() const
{
    const QString deviceId = privatePushDeviceId();
    const QString url = privatePushVpsUrl();
    const QString secret = storedString(kPrivatePushDeviceSecretKey);
    const QString endpoint = privatePushSimplePushEndpoint();
    const QString wakeUrl = privatePushWakeWebSocketUrl();
    if (deviceId.isEmpty() && secret.isEmpty()
            && endpoint.isEmpty() && wakeUrl.isEmpty()) {
        return QString::fromLatin1("unpaired");
    }
    if (deviceId.isEmpty() || url.isEmpty() || secret.isEmpty()
            || endpoint.isEmpty() || wakeUrl.isEmpty()) {
        return QString::fromLatin1("incomplete pairing");
    }
    return QString::fromLatin1("%1 secret=%2 endpoint=set wake=set")
            .arg(maskedDeviceId(deviceId), maskedSecret(secret));
}

QString ApplicationUI::pairPrivatePushWithMockResponse(const QString &vpsUrl,
        const QString &pairingCode,
        const QString &mockResponse) const
{
    ensureLogDir();
    const QString trimmedUrl = vpsUrl.trimmed();
    const QString trimmedCode = pairingCode.trimmed();
    const QString response = mockResponse.trimmed();
    appendLog(QString::fromLatin1("push.settings mock_pair requested vps=%1 code_len=%2 response_len=%3")
            .arg(urlSummary(trimmedUrl))
            .arg(trimmedCode.length())
            .arg(response.length()));
    clearPrivatePushCredentialSettings();

    if (trimmedUrl.isEmpty() || !isValidPushUrl(trimmedUrl)) {
        return privatePushPairingFailure(QString::fromLatin1("Invalid VPS URL"));
    }
    if (!isSafePairingCode(trimmedCode)) {
        return privatePushPairingFailure(QString::fromLatin1("Invalid pairing code"));
    }
    if (isExpiredOrInvalidPairingCode(trimmedCode)) {
        return privatePushPairingFailure(QString::fromLatin1("Pairing code expired or invalid"));
    }
    if (response.isEmpty()) {
        return privatePushPairingFailure(QString::fromLatin1("Missing mock pairing response"));
    }
    QString parseError;
    QMap<QString, QString> parsedResponse;
    if (!parseStrictFlatJsonObject(response, &parsedResponse, &parseError)) {
        return privatePushPairingFailure(QString::fromLatin1("Invalid pairing response JSON: %1")
                .arg(parseError));
    }

    QString responseError;
    if (jsonStringField(parsedResponse, QString::fromLatin1("error"), false, &responseError, &parseError)
            && !responseError.trimmed().isEmpty()) {
        return privatePushPairingFailure(QString::fromLatin1("Pairing failed: %1")
                .arg(responseError.trimmed().left(96)));
    }
    if (!parseError.isEmpty()) {
        return privatePushPairingFailure(QString::fromLatin1("Invalid pairing response: %1")
                .arg(parseError));
    }

    QString status;
    if (jsonStringField(parsedResponse, QString::fromLatin1("status"), false, &status, &parseError)
            && (status.trimmed().toLower() == QString::fromLatin1("expired")
                    || status.trimmed().toLower() == QString::fromLatin1("invalid"))) {
        return privatePushPairingFailure(QString::fromLatin1("Pairing failed: %1")
                .arg(status.trimmed().left(96)));
    }
    if (!parseError.isEmpty()) {
        return privatePushPairingFailure(QString::fromLatin1("Invalid pairing response: %1")
                .arg(parseError));
    }

    QString deviceId;
    QString deviceSecret;
    QString simplePushEndpoint;
    QString wakeWebSocketUrl;
    if (!jsonStringField(parsedResponse, QString::fromLatin1("device_id"), true, &deviceId, &parseError)
            || !jsonStringField(parsedResponse, QString::fromLatin1("device_secret"), true, &deviceSecret, &parseError)
            || !jsonStringField(parsedResponse, QString::fromLatin1("simple_push_endpoint"), true, &simplePushEndpoint, &parseError)
            || !jsonStringField(parsedResponse, QString::fromLatin1("wake_websocket_url"), true, &wakeWebSocketUrl, &parseError)) {
        return privatePushPairingFailure(QString::fromLatin1("Invalid pairing response: %1")
                .arg(parseError));
    }

    deviceId = deviceId.trimmed();
    deviceSecret = deviceSecret.trimmed();
    simplePushEndpoint = simplePushEndpoint.trimmed();
    wakeWebSocketUrl = wakeWebSocketUrl.trimmed();
    if (deviceId.isEmpty() || !isSafeDeviceId(deviceId)) {
        return privatePushPairingFailure(QString::fromLatin1("Invalid paired device id"));
    }
    if (!isSafeSecretValue(deviceSecret)) {
        return privatePushPairingFailure(QString::fromLatin1("Invalid paired device secret"));
    }
    if (!isValidSimplePushEndpoint(simplePushEndpoint)) {
        return privatePushPairingFailure(QString::fromLatin1("Invalid paired Simple Push endpoint"));
    }
    if (!isValidWakeWebSocketUrl(wakeWebSocketUrl)) {
        return privatePushPairingFailure(QString::fromLatin1("Invalid paired wake WebSocket URL"));
    }

    writeSetting(kNotificationModeKey, QString::fromLatin1("private_vps_push"));
    writeSetting(kPrivatePushVpsUrlKey, trimmedUrl);
    writeSetting(kPrivatePushDeviceIdKey, deviceId);
    writeSetting(kPrivatePushDeviceSecretKey, deviceSecret);
    writeSetting(kPrivatePushSimplePushEndpointKey, simplePushEndpoint);
    writeSetting(kPrivatePushWakeWebSocketUrlKey, wakeWebSocketUrl);
    writeSetting(kSimplePushRegistrationStatusKey, QString::fromLatin1("not_registered"));
    writeSetting(kLastNotificationErrorKey, QString::fromLatin1("none"));
    appendLog(QString::fromLatin1("push.settings mock_pair result=ok deviceId=%1 secret=%2 simplePush=%3 wake=%4")
            .arg(maskedDeviceId(deviceId), maskedSecret(deviceSecret),
                    endpointSummary(simplePushEndpoint), urlSummary(wakeWebSocketUrl)));
    return QString::fromUtf8("개인 VPS 푸시가 모의 응답으로 연결되었습니다.");
}

QString ApplicationUI::clearPrivatePushPairing() const
{
    const QString oldDeviceId = privatePushDeviceId();
    clearPrivatePushCredentialSettings();
    writeSetting(kLastNotificationErrorKey, QString::fromLatin1("none"));
    appendLog(QString::fromLatin1("push.settings pairing cleared deviceId=%1")
            .arg(maskedDeviceId(oldDeviceId)));
    return QString::fromUtf8("개인 VPS 푸시 연결을 지웠습니다.");
}

int ApplicationUI::privatePushHeartbeatSeconds() const
{
    const int seconds = storedInt(kPrivatePushHeartbeatSecondsKey,
            kDefaultPrivatePushHeartbeatSeconds);
    if (seconds < 30 || seconds > 86400) {
        return kDefaultPrivatePushHeartbeatSeconds;
    }
    return seconds;
}

QString ApplicationUI::setPrivatePushHeartbeatSeconds(int seconds) const
{
    if (seconds < 30 || seconds > 86400) {
        writeSetting(kLastNotificationErrorKey,
                QString::fromLatin1("Invalid heartbeat interval"));
        return QString::fromLatin1("Invalid heartbeat interval");
    }

    writeSetting(kPrivatePushHeartbeatSecondsKey, seconds);
    appendLog(QString("push.settings heartbeatSeconds=%1").arg(seconds));
    return QString::fromLatin1("Heartbeat interval saved");
}

QString ApplicationUI::simplePushRegistrationStatus() const
{
    return storedString(kSimplePushRegistrationStatusKey,
            QString::fromLatin1("not_registered"));
}

void ApplicationUI::setSimplePushRegistrationStatus(const QString &status) const
{
    const QString trimmed = status.trimmed().left(128);
    writeSetting(kSimplePushRegistrationStatusKey,
            trimmed.isEmpty() ? QString::fromLatin1("not_registered") : trimmed);
}

QString ApplicationUI::registerSimplePushEndpoint(const QString &endpoint)
{
    ensureLogDir();
    const QString trimmed = endpoint.trimmed();
    appendLog(QString("push.simple_register requested endpoint=%1")
            .arg(endpointSummary(trimmed)));

    if (!isValidSimplePushEndpoint(trimmed)) {
        setSimplePushRegistrationStatus(QString::fromLatin1("invalid_endpoint"));
        setLastNotificationError(QString::fromLatin1("Invalid Simple Push endpoint"));
        appendLog(QString::fromLatin1("push.simple_register result: ERR invalid_endpoint"));
        return QString::fromLatin1("ERR invalid_endpoint");
    }

    if (!m_backend || m_backend->state() == QProcess::NotRunning) {
        setSimplePushRegistrationStatus(QString::fromLatin1("backend_not_running"));
        setLastNotificationError(QString::fromLatin1("Simple Push registration requires active td_backend"));
        appendLog(QString::fromLatin1("push.simple_register result: ERR backend_not_running"));
        return QString::fromLatin1("ERR backend_not_running");
    }

    const QString command = QString::fromLatin1("register_simple_push %1\n").arg(trimmed);
    m_simplePushRegistrationPending = true;
    setSimplePushRegistrationStatus(QString::fromLatin1("pending_backend_response"));
    m_backend->write(command.toLocal8Bit());
    if (!m_backend->waitForBytesWritten(100)) {
        const QString error = QString::fromLatin1("Simple Push command write failed");
        m_simplePushRegistrationPending = false;
        setSimplePushRegistrationStatus(QString::fromLatin1("write_failed"));
        setLastNotificationError(error);
        appendLog(QString("push.simple_register result: ERR write_failed %1")
                .arg(m_backend->errorString().left(120)));
        return QString::fromLatin1("ERR write_failed");
    }

    appendLog(QString::fromLatin1("push.simple_register command sent: register_simple_push <endpoint>"));
    return QString::fromLatin1("OK command_sent register_simple_push");
}

QString ApplicationUI::startWakeChannel()
{
    ensureLogDir();
    if (storedNotificationMode() != QString::fromLatin1("private_vps_push")) {
        setWakeConnectionState(QString::fromLatin1("disconnected"),
                QString::fromLatin1("mode_not_private_vps_push"));
        return QString::fromLatin1("Wake channel is disabled for current notification mode");
    }

    const QString deviceId = privatePushDeviceId();
    const QString deviceSecret = storedString(kPrivatePushDeviceSecretKey);
    const QString wakeUrl = privatePushWakeWebSocketUrl();
    if (deviceId.isEmpty() || deviceSecret.isEmpty() || !isValidWakeWebSocketUrl(wakeUrl)) {
        const QString error = QString::fromLatin1("Wake channel requires paired device credentials");
        setWakeLastError(error);
        setWakeConnectionState(QString::fromLatin1("error"), QString::fromLatin1("missing_credentials"));
        return error;
    }

    const QString httpsUrl = wakeHttpsUrlFromWebSocketUrl(wakeUrl);
    if (httpsUrl.isEmpty()) {
        const QString error = QString::fromLatin1("Wake channel URL cannot use HTTPS fallback");
        setWakeLastError(error);
        setWakeConnectionState(QString::fromLatin1("error"), QString::fromLatin1("invalid_wake_url"));
        return error;
    }

    m_wakeStopRequested = false;
    m_wakeBackoffIndex = 0;
    m_wakeCurrentBackoffSeconds = 0;
    writeSetting(kPrivatePushTransportKey, QString::fromLatin1("poll_fallback"));
    setWakeLastError(QString::fromLatin1("none"));
    appendLog(QString::fromLatin1("push.wake_channel start transport=poll_fallback websocket=unavailable wake=%1 deviceId=%2 heartbeat=%3")
            .arg(urlSummary(wakeUrl), maskedDeviceId(deviceId))
            .arg(privatePushHeartbeatSeconds()));
    beginWakePoll();
    return QString::fromLatin1("Wake channel started with HTTPS long-poll fallback");
}

QString ApplicationUI::stopWakeChannel()
{
    m_wakeStopRequested = true;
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
    m_wakeCurrentBackoffSeconds = 0;
    writeSetting(kWakeReconnectBackoffSecondsKey, 0);
    setWakeConnectionState(QString::fromLatin1("disconnected"), QString::fromLatin1("stopped_by_user"));
    appendLog(QString::fromLatin1("push.wake_channel stopped"));
    return QString::fromLatin1("Wake channel stopped");
}

QString ApplicationUI::simulateTelegramWake(const QString &mockWakeJson)
{
    QString payload = mockWakeJson.trimmed();
    if (payload.isEmpty()) {
        payload = QString::fromLatin1("{\"type\":\"telegram_wake\",\"id\":\"local-test\",\"source\":\"settings_test\",\"version\":\"local\"}");
    }
    appendLog(QString::fromLatin1("push.wake_channel simulate payload_len=%1").arg(payload.length()));
    handleWakePayload(payload);
    return QString::fromLatin1("telegram_wake simulated");
}

QString ApplicationUI::wakeConnectionState() const
{
    return storedString(kWakeConnectionStateKey, QString::fromLatin1("disconnected"));
}

QString ApplicationUI::wakeLastAck() const
{
    return storedString(kWakeLastAckKey, QString::fromLatin1("none"));
}

QString ApplicationUI::wakeLastError() const
{
    return storedString(kWakeLastErrorKey, QString::fromLatin1("none"));
}

int ApplicationUI::wakeReconnectBackoffSeconds() const
{
    return storedInt(kWakeReconnectBackoffSecondsKey, 0);
}

QString ApplicationUI::lastWakeTime() const
{
    return storedString(kLastWakeTimeKey, QString::fromLatin1("never"));
}

void ApplicationUI::setLastWakeTime(const QString &time) const
{
    writeSetting(kLastWakeTimeKey,
            time.trimmed().isEmpty() ? QString::fromLatin1("never") : time.trimmed().left(128));
}

QString ApplicationUI::lastTelegramSyncTime() const
{
    return storedString(kLastTelegramSyncTimeKey, QString::fromLatin1("never"));
}

void ApplicationUI::setLastTelegramSyncTime(const QString &time) const
{
    writeSetting(kLastTelegramSyncTimeKey,
            time.trimmed().isEmpty() ? QString::fromLatin1("never") : time.trimmed().left(128));
}

QString ApplicationUI::lastNotificationError() const
{
    return storedString(kLastNotificationErrorKey, QString::fromLatin1("none"));
}

void ApplicationUI::setLastNotificationError(const QString &error) const
{
    const QString trimmed = error.trimmed().left(256);
    writeSetting(kLastNotificationErrorKey,
            trimmed.isEmpty() ? QString::fromLatin1("none") : trimmed);
}

QString ApplicationUI::sendTestLocalNotification() const
{
    // no parent because this method is const; the object must outlive the
    // call anyway so the hub entry is delivered
    bb::platform::Notification *notification = new bb::platform::Notification();
    notification->setTitle(QString::fromLatin1("TGXBB10"));
    notification->setBody(QString::fromLatin1("Local BB10 notification test"));
    bb::system::InvokeRequest invokeRequest;
    invokeRequest.setTarget(ppsNotifyTargetForBuild());
    invokeRequest.setAction(QString::fromLatin1("bb.action.OPEN"));
    invokeRequest.setMimeType(QString::fromLatin1("text/plain"));
    notification->setInvokeRequest(invokeRequest);
    connect(notification, SIGNAL(error(bb::platform::NotificationError::Type)),
            this, SLOT(onNotificationError(bb::platform::NotificationError::Type)));
    notification->notify();

    setLastNotificationError(QString::fromLatin1("none"));
    appendLog(QString::fromLatin1("push.notify local_test posted target=%1")
            .arg(ppsNotifyTargetForBuild()));
    return QString::fromLatin1("Local BB10 notification sent");
}

#ifndef QT_NO_DEBUG
QString ApplicationUI::sendDebugInvalidLocalNotification() const
{
    QString error;
    const bool ok = writePpsNotification(QString::fromLatin1(kPpsNotifyControlPath),
            QString::fromLatin1("tgxbb10:debug-invalid"),
            QString::fromLatin1("TGXBB10"),
            QString::fromLatin1("Invalid notification target test"),
            QString(),
            QString(),
            localNotificationPayload(),
            &error);
    if (ok) {
        error = QString::fromLatin1("Invalid notification target unexpectedly accepted");
    }
    setLastNotificationError(error);
    appendLog(QString::fromLatin1("push.pps debug_invalid result=%1 error=%2")
            .arg(ok ? QString::fromLatin1("unexpected_ok") : QString::fromLatin1("fail"),
                    error));
    return error;
}
#endif

int ApplicationUI::notificationDedupWindowDays() const
{
    const int days = storedInt(kNotificationDedupWindowDaysKey, kDefaultDedupWindowDays);
    if (days < 1 || days > 365) {
        return kDefaultDedupWindowDays;
    }
    return days;
}

QString ApplicationUI::setNotificationDedupWindowDays(int days) const
{
    if (days < 1 || days > 365) {
        writeSetting(kLastNotificationErrorKey,
                QString::fromLatin1("Invalid dedup retention days"));
        return QString::fromLatin1("Invalid dedup retention days");
    }

    writeSetting(kNotificationDedupWindowDaysKey, days);
    appendLog(QString("push.settings dedupWindowDays=%1").arg(days));
    return QString::fromLatin1("Dedup retention saved");
}

int ApplicationUI::notificationDedupMaxEntries() const
{
    const int entries = storedInt(kNotificationDedupMaxEntriesKey, kDefaultDedupMaxEntries);
    if (entries < 1 || entries > 50000) {
        return kDefaultDedupMaxEntries;
    }
    return entries;
}

QString ApplicationUI::setNotificationDedupMaxEntries(int entries) const
{
    if (entries < 1 || entries > 50000) {
        writeSetting(kLastNotificationErrorKey,
                QString::fromLatin1("Invalid dedup max entries"));
        return QString::fromLatin1("Invalid dedup max entries");
    }

    writeSetting(kNotificationDedupMaxEntriesKey, entries);
    appendLog(QString("push.settings dedupMaxEntries=%1").arg(entries));
    return QString::fromLatin1("Dedup max entries saved");
}

void ApplicationUI::beginWakePoll()
{
    if (m_wakeStopRequested) {
        return;
    }
    if (m_wakePollReply) {
        appendLog(QString::fromLatin1("push.wake_channel poll skipped active_reply=yes"));
        return;
    }

    const QString deviceId = privatePushDeviceId();
    const QString deviceSecret = storedString(kPrivatePushDeviceSecretKey);
    const QString wakeUrl = privatePushWakeWebSocketUrl();
    const QString httpsUrl = wakeHttpsUrlFromWebSocketUrl(wakeUrl);
    if (deviceId.isEmpty() || deviceSecret.isEmpty() || httpsUrl.isEmpty()) {
        scheduleWakeReconnect(QString::fromLatin1("missing_credentials"));
        return;
    }

    QUrl url(httpsUrl);
    QNetworkRequest request(url);
    request.setRawHeader("Accept", "application/json");
    request.setRawHeader("X-TGXBB10-Transport", "poll_fallback");
    request.setRawHeader("X-TGXBB10-Heartbeat-Seconds",
            QByteArray::number(privatePushHeartbeatSeconds()));
    addWakeAuthHeaders(&request, QString::fromLatin1("GET"), url, deviceId, deviceSecret);

    setWakeConnectionState(QString::fromLatin1("connecting"), QString::fromLatin1("poll_fallback"));
    m_wakePollReply = m_wakeNetwork->get(request);
    connect(m_wakePollReply, SIGNAL(finished()), this, SLOT(onWakePollFinished()));
    appendLog(QString::fromLatin1("push.wake_channel poll begin transport=poll_fallback wake=%1 deviceId=%2 auth=hmac_sha256")
            .arg(urlSummary(httpsUrl), maskedDeviceId(deviceId)));
}

void ApplicationUI::scheduleWakeReconnect(const QString &reason)
{
    if (m_wakeStopRequested) {
        return;
    }
    const int backoffCount = sizeof(kWakeBackoffSeconds) / sizeof(kWakeBackoffSeconds[0]);
    if (m_wakeBackoffIndex < 0 || m_wakeBackoffIndex >= backoffCount) {
        m_wakeBackoffIndex = backoffCount - 1;
    }
    const int seconds = kWakeBackoffSeconds[m_wakeBackoffIndex];
    if (m_wakeBackoffIndex < backoffCount - 1) {
        ++m_wakeBackoffIndex;
    }
    m_wakeCurrentBackoffSeconds = seconds;
    writeSetting(kWakeReconnectBackoffSecondsKey, seconds);
    setWakeConnectionState(QString::fromLatin1("error"), reason.left(96));
    setWakeLastError(reason);
    if (m_wakeReconnectTimer) {
        m_wakeReconnectTimer->start(seconds * 1000);
    }
    appendLog(QString::fromLatin1("push.wake_channel reconnect scheduled backoff=%1 reason=%2")
            .arg(seconds)
            .arg(reason.left(120)));
}

void ApplicationUI::handleWakePayload(const QString &payload)
{
    QString parseError;
    QMap<QString, QString> fields;
    if (!parseStrictFlatJsonObject(payload.trimmed(), &fields, &parseError)) {
        setWakeLastError(QString::fromLatin1("Invalid wake payload JSON: %1").arg(parseError).left(256));
        appendLog(QString::fromLatin1("push.wake_channel payload rejected invalid_json error=%1")
                .arg(parseError.left(120)));
        return;
    }

    QString type;
    if (!jsonStringField(fields, QString::fromLatin1("type"), true, &type, &parseError)) {
        setWakeLastError(QString::fromLatin1("Invalid wake payload: %1").arg(parseError).left(256));
        appendLog(QString::fromLatin1("push.wake_channel payload rejected missing_type"));
        return;
    }

    if (type == QString::fromLatin1("telegram_wake")) {
        QString wakeId;
        jsonStringField(fields, QString::fromLatin1("id"), false, &wakeId, &parseError);
        if (wakeId.trimmed().isEmpty()) {
            wakeId = QString::fromLatin1("missing-id");
        }
        const QString now = QDateTime::currentDateTimeUtc()
                .toString(QString::fromLatin1("yyyy-MM-dd'T'HH:mm:ss'Z'"));
        setLastWakeTime(now);
        setWakeConnectionState(QString::fromLatin1("connected"), QString::fromLatin1("telegram_wake"));
        setWakeLastError(QString::fromLatin1("none"));
        setWakeLastAck(QString::fromLatin1("wake_received id=%1").arg(wakeId.left(64)));
        appendLog(QString::fromLatin1("push.wake_channel telegram_wake received id_len=%1 source=%2 version_len=%3")
                .arg(wakeId.length())
                .arg(fields.value(QString::fromLatin1("source")).left(32))
                .arg(fields.value(QString::fromLatin1("version")).length()));
        sendWakeAck(wakeId, QString::fromLatin1("wake_received"));

        // Telegram sync after wake: bring the backend up (or poke it) so the
        // pending updates stream in as message_new events, which the normal
        // notification path turns into Hub notifications
        if (!m_authorized && m_authStateKnown) {
            setLastNotificationError(QString::fromLatin1("wake ignored: not authorized"));
            return;
        }
        if (!m_backend || m_backend->state() == QProcess::NotRunning) {
            startBackend();
        } else {
            m_chatsRequested = false;
            m_silentChatRefresh = true;
            requestChatsFromBackend(false);
        }
        setBackendPollInterval(kBackendPollActiveMs);
        setLastTelegramSyncTime(now);
        sendWakeAck(wakeId, QString::fromLatin1("sync_started"));
        return;
    }

    if (type == QString::fromLatin1("pong") || type == QString::fromLatin1("wake_pong")) {
        const QString now = QDateTime::currentDateTimeUtc()
                .toString(QString::fromLatin1("yyyy-MM-dd'T'HH:mm:ss'Z'"));
        setWakeConnectionState(QString::fromLatin1("connected"), QString::fromLatin1("pong"));
        setWakeLastAck(QString::fromLatin1("pong %1").arg(now));
        appendLog(QString::fromLatin1("push.wake_channel pong received"));
        return;
    }

    setWakeLastError(QString::fromLatin1("Unsupported wake payload type"));
    appendLog(QString::fromLatin1("push.wake_channel payload ignored type=%1").arg(type.left(64)));
}

void ApplicationUI::sendWakeAck(const QString &wakeId, const QString &status)
{
    const QString deviceId = privatePushDeviceId();
    const QString deviceSecret = storedString(kPrivatePushDeviceSecretKey);
    const QString httpsUrl = wakeHttpsUrlFromWebSocketUrl(privatePushWakeWebSocketUrl());
    if (deviceId.isEmpty() || deviceSecret.isEmpty() || httpsUrl.isEmpty()) {
        setWakeLastAck(QString::fromLatin1("ack_ready id=%1 status=%2")
                .arg(wakeId.left(64), status.left(64)));
        appendLog(QString::fromLatin1("push.wake_channel wake_ack ready no_transport id_len=%1 status=%2")
                .arg(wakeId.length())
                .arg(status.left(64)));
        return;
    }

    QUrl url(httpsUrl);
    QNetworkRequest request(url);
    request.setRawHeader("Content-Type", "application/json");
    request.setRawHeader("Accept", "application/json");
    request.setRawHeader("X-TGXBB10-Transport", "poll_fallback");
    addWakeAuthHeaders(&request, QString::fromLatin1("POST"), url, deviceId, deviceSecret);

    const QByteArray body = wakeAckPayload(wakeId, status).toUtf8();
    QNetworkReply *reply = m_wakeNetwork->post(request, body);
    connect(reply, SIGNAL(finished()), this, SLOT(onWakeAckFinished()));
    setWakeLastAck(QString::fromLatin1("ack_sent id=%1 status=%2")
            .arg(wakeId.left(64), status.left(64)));
    appendLog(QString::fromLatin1("push.wake_channel wake_ack sent id_len=%1 status=%2")
            .arg(wakeId.length())
            .arg(status.left(64)));
}

void ApplicationUI::setWakeConnectionState(const QString &state, const QString &detail)
{
    const QString normalized = state.trimmed().isEmpty()
            ? QString::fromLatin1("disconnected")
            : state.trimmed().left(64);
    writeSetting(kWakeConnectionStateKey, normalized);
    if (!detail.trimmed().isEmpty()) {
        appendLog(QString::fromLatin1("push.wake_channel state=%1 detail=%2")
                .arg(normalized, detail.trimmed().left(120)));
    }
}

void ApplicationUI::setWakeLastAck(const QString &ack)
{
    const QString trimmed = ack.trimmed().left(256);
    writeSetting(kWakeLastAckKey,
            trimmed.isEmpty() ? QString::fromLatin1("none") : trimmed);
}

void ApplicationUI::setWakeLastError(const QString &error)
{
    const QString trimmed = error.trimmed().left(256);
    writeSetting(kWakeLastErrorKey,
            trimmed.isEmpty() ? QString::fromLatin1("none") : trimmed);
    if (!trimmed.isEmpty() && trimmed != QString::fromLatin1("none")) {
        writeSetting(kLastNotificationErrorKey, trimmed);
    }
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

void ApplicationUI::maybeNotifyNewMessage(const QString &line, const QString &chatIdText)
{
    if (chatIdText.isEmpty()) {
        return;
    }
    if (jsonBoolValue(line, QString::fromLatin1("outgoing"), false)) {
        return;
    }
    if (!m_appBackgrounded && chatIdText == m_currentChatId) {
        return;
    }

    QString chatTitle;
    bool muted = false;
    for (int i = 0; i < m_chatModel->size(); ++i) {
        const QVariantMap row = m_chatModel->value(i).toMap();
        if (row.value(QString::fromLatin1("chatId")).toString() == chatIdText) {
            chatTitle = row.value(QString::fromLatin1("title")).toString();
            muted = row.value(QString::fromLatin1("muted")).toBool();
            break;
        }
    }
    if (muted) {
        return;
    }

    bool idOk = false;
    const qint64 messageId = jsonIntegerValue(line, QString::fromLatin1("id"), &idOk);
    const QString dedupKey = chatIdText + QString::fromLatin1(":")
            + (idOk ? QString::number(messageId) : QString::fromLatin1("0"));
    if (m_notifiedMessageKeys.contains(dedupKey)) {
        return;
    }
    m_notifiedMessageKeys.append(dedupKey);
    const int maxEntries = qMax(100, notificationDedupMaxEntries());
    while (m_notifiedMessageKeys.size() > maxEntries) {
        m_notifiedMessageKeys.removeFirst();
    }

    const QString sender = jsonStringValue(line, QString::fromLatin1("sender_name"));
    QString preview = jsonStringValue(line, QString::fromLatin1("text")).simplified();
    if (preview.isEmpty()) {
        const QString mediaType = jsonStringValue(line, QString::fromLatin1("media_type"));
        if (mediaType == QString::fromLatin1("photo")) {
            preview = QString::fromUtf8("사진");
        } else if (mediaType == QString::fromLatin1("video")) {
            preview = QString::fromUtf8("동영상");
        } else if (mediaType == QString::fromLatin1("document")) {
            preview = QString::fromUtf8("파일");
        } else {
            preview = QString::fromUtf8("새 메시지");
        }
    }
    if (preview.length() > 120) {
        preview = preview.left(120) + QString::fromLatin1("...");
    }

    const QString title = !chatTitle.isEmpty() ? chatTitle
            : (!sender.isEmpty() ? sender : QString::fromLatin1("Telegram"));
    const QString subtitle = (!sender.isEmpty() && sender != title)
            ? sender + QString::fromLatin1(": ") + preview
            : preview;

    // the raw /pps/services/notify/control write is silently ignored by the
    // notification service for third-party apps, so use the platform API
    bb::platform::Notification *notification = new bb::platform::Notification(this);
    notification->setTitle(title);
    notification->setBody(subtitle);
    bb::system::InvokeRequest invokeRequest;
    invokeRequest.setTarget(ppsNotifyTargetForBuild());
    invokeRequest.setAction(QString::fromLatin1("bb.action.OPEN"));
    invokeRequest.setMimeType(QString::fromLatin1("text/plain"));
    notification->setInvokeRequest(invokeRequest);
    connect(notification, SIGNAL(error(bb::platform::NotificationError::Type)),
            this, SLOT(onNotificationError(bb::platform::NotificationError::Type)));
    notification->notify();
    // keep the object alive long enough for the Hub to consume it, then free it
    QTimer::singleShot(8000, notification, SLOT(deleteLater()));
    appendLog(QString::fromLatin1("push.notify message posted chat=%1 id=%2")
            .arg(chatIdText)
            .arg(idOk ? QString::number(messageId) : QString::fromLatin1("?")));
}

void ApplicationUI::onNotificationError(bb::platform::NotificationError::Type errorType)
{
    setLastNotificationError(QString::fromLatin1("notification error code=%1")
            .arg(static_cast<int>(errorType)));
    appendLog(QString::fromLatin1("push.notify ERROR code=%1").arg(static_cast<int>(errorType)));
}

void ApplicationUI::scheduleMessageCacheWrite()
{
    if (m_currentChatId.isEmpty() || !m_messageCacheWriteTimer) {
        return;
    }
    m_messageCacheWriteTimer->start();
}

void ApplicationUI::onMessageCacheFlush()
{
    if (!m_currentChatId.isEmpty()) {
        writeMessageCacheFromModel(m_messageModel, m_currentChatId);
    }
}

void ApplicationUI::autoLogoutCachedUi()
{
    if (m_authorized) {
        return;
    }
    if (!hasCachedChats() && !QFile::exists(QString::fromLatin1(kChatCachePath))) {
        return;
    }

    appendLog("auto logout: backend unauthorized while cached chats present, purging cached UI");
    removeFileIfPresent(QString::fromLatin1(kChatCachePath));
    removeFileIfPresent(QString::fromLatin1(kAvatarSourceCachePath));
    removeFilesMatching(QString::fromLatin1(kLogDir),
            QStringList() << QString::fromLatin1("message_cache_*.jsonl"));
    removeDirectoryTree(QString::fromLatin1(kLogDir) + QString::fromLatin1("/avatars"));
    removeDirectoryTree(QString::fromLatin1(kLogDir) + QString::fromLatin1("/media-thumbs"));

    m_currentChatId.clear();
    m_chatCacheLines.clear();
    m_seenChatIds.clear();
    m_seenMessageIds.clear();
    m_requestedPhotoFileIds.clear();
    m_requestedMediaFileIds.clear();
    m_photoFileSources.clear();
    m_mediaFileSources.clear();
    m_pendingMediaSavePaths.clear();
    m_chatModel->clear();
    m_messageModel->clear();
    m_chatCount = 0;
    m_messageCount = 0;
    emit chatCacheReadyChanged();
    emit messageCountChanged();
}

void ApplicationUI::stopBackendForAuthAction(const QString &reason)
{
    if (m_backendPollTimer) {
        m_backendPollTimer->stop();
    }

    if (m_backend && m_backend->state() != QProcess::NotRunning) {
        appendLog(QString("auth action '%1': stopping existing td_backend").arg(reason));
        stopBackend(m_backend);
    }

    if (m_backend) {
        m_backend->deleteLater();
        m_backend = 0;
    }

    m_backendReady = false;
    m_chatsRequested = false;
    m_loadingChats = false;
    m_historyRequested = false;
    m_loadingHistory = false;
}

void ApplicationUI::startTelegram()
{
    startBackend();
}

void ApplicationUI::requestContacts()
{
    if (!m_backend || m_backend->state() == QProcess::NotRunning) {
        startBackend();
        return;
    }
    if (!m_authorized) {
        return;
    }
    m_backend->write("contacts\n");
    appendLog("async send command: contacts");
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

QString ApplicationUI::storageUsageSummary() const
{
    struct Entry {
        const char *label;
        const char *dir;
    };
    static const Entry entries[] = {
        { "미디어 파일", "/tdlib-files" },
        { "메시지 DB", "/tdlib-db" },
        { "섬네일", "/media-thumbs" },
        { "아바타", "/avatars" }
    };

    QString summary;
    for (unsigned int i = 0; i < sizeof(entries) / sizeof(entries[0]); ++i) {
        qint64 total = 0;
        QDirIterator it(QString::fromLatin1(kLogDir) + QString::fromLatin1(entries[i].dir),
                QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            it.next();
            total += it.fileInfo().size();
        }
        if (!summary.isEmpty()) {
            summary += QString::fromLatin1("\n");
        }
        summary += QString::fromUtf8("%1: %2 MB")
                .arg(QString::fromUtf8(entries[i].label))
                .arg(QString::number(total / (1024.0 * 1024.0), 'f', 1));
    }
    return summary;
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
    m_messageModel->clear();
    m_seenMessageIds.clear();
    m_messageCount = 0;
    m_messageCount = loadMessageCacheIntoModel(m_messageModel, m_currentChatId, &m_seenMessageIds,
            &m_photoFileSources, &m_mediaFileSources);
    emit messageCountChanged();
    ++m_messageRevision;
    emit messageRevisionChanged();
    m_historyRequested = false;
    m_loadingHistory = false;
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

QString ApplicationUI::loadOlderMessages()
{
    if (m_currentChatId.isEmpty() || !m_backend || m_backend->state() == QProcess::NotRunning
            || !m_authorized) {
        return QString();
    }
    if (m_loadingHistory) {
        return QString::fromLatin1("BUSY");
    }
    if (m_messageModel->size() <= 0) {
        return QString();
    }

    const QVariantMap oldestRow = m_messageModel->value(0).toMap();
    const QString oldestId = oldestRow.value(QString::fromLatin1("messageId")).toString().trimmed();
    if (oldestId.isEmpty()) {
        return QString();
    }

    m_loadingHistory = true;
    const QString command = QString("history_more %1 %2 50\n").arg(m_currentChatId, oldestId);
    m_backend->write(command.toLocal8Bit());
    appendLog(QString("async send command: history_more %1 from=%2").arg(m_currentChatId, oldestId));
    return QString::fromLatin1("LOADING");
}

void ApplicationUI::closeCurrentChat()
{
    if (m_messageCacheWriteTimer) {
        m_messageCacheWriteTimer->stop();
    }
    if (!m_currentChatId.isEmpty() && m_backend && m_backend->state() != QProcess::NotRunning) {
        writeMessageCacheFromModel(m_messageModel, m_currentChatId);
        const QString command = QString("close %1\n").arg(m_currentChatId);
        m_backend->write(command.toLocal8Bit());
        m_backend->waitForBytesWritten(100);
        appendLog(QString("async send command: %1").arg(command.trimmed()));
    }

    m_currentChatId.clear();
    m_messageModel->clear();
    m_seenMessageIds.clear();
    m_messageCount = 0;
    m_historyRequested = false;
    m_loadingHistory = false;
    emit messageCountChanged();
}

void ApplicationUI::refreshCurrentChat()
{
    if (m_currentChatId.isEmpty()) {
        setStatusText(QString::fromLatin1("No chat is open."));
        return;
    }
    writeMessageCacheFromModel(m_messageModel, m_currentChatId);
    m_messageModel->clear();
    m_seenMessageIds.clear();
    m_messageCount = 0;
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
    const QString command = QString("send64 %1 %2\n")
            .arg(m_currentChatId)
            .arg(QString::fromLatin1(encoded.constData()));
    m_backend->write(command.toLocal8Bit());
    if (!m_backend->waitForBytesWritten(100)) {
        const QString message = QString::fromUtf8("메시지 전송 실패: %1").arg(m_backend->errorString());
        appendLog(message);
        setStatusText(message);
        return message;
    }

    appendLog(QString("async send command: send64 %1 <text>").arg(m_currentChatId));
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
    const QString command = QString("send64 %1 %2 %3\n")
            .arg(m_currentChatId, replyId, QString::fromLatin1(encoded.constData()));
    m_backend->write(command.toLocal8Bit());
    appendLog(QString("async send command: send64 %1 reply=%2 <text>").arg(m_currentChatId, replyId));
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

QString ApplicationUI::sendCurrentChatPhoto(const QString &pathOrSource, const QString &caption)
{
    return sendCurrentChatLocalMedia(pathOrSource, caption, QString::fromLatin1("sendphoto64"),
            QString::fromUtf8("사진을 전송 중입니다..."));
}

QString ApplicationUI::sendCurrentChatPhotoAlbum(const QStringList &pathOrSources, const QString &caption)
{
    if (pathOrSources.size() <= 0) {
        return QString::fromUtf8("보낼 사진을 선택해 주세요.");
    }
    if (pathOrSources.size() == 1) {
        return sendCurrentChatPhoto(pathOrSources.first(), caption);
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

    QStringList encodedPaths;
    const int maxAlbumPhotos = qMin(pathOrSources.size(), kMaxAlbumItems);
    for (int i = 0; i < maxAlbumPhotos; ++i) {
        const QString path = localPathFromPathOrSource(pathOrSources.at(i));
        const QFileInfo fileInfo(path);
        if (path.isEmpty() || !fileInfo.exists() || !fileInfo.isFile()) {
            const QString message = QString::fromUtf8("선택한 사진을 찾을 수 없습니다.");
            appendLog(QString::fromLatin1("send album source missing: %1").arg(path));
            setStatusText(message);
            return message;
        }
        encodedPaths.append(QString::fromLatin1(fileInfo.absoluteFilePath().toUtf8().toBase64().constData()));
    }
    if (encodedPaths.size() < 2) {
        return QString::fromUtf8("묶음 전송에는 사진이 2장 이상 필요합니다.");
    }

    const QByteArray encodedCaption = caption.trimmed().toUtf8().toBase64();
    QString command = QString::fromLatin1("sendphotoalbum64 %1 %2")
            .arg(m_currentChatId, encodedPaths.join(QString::fromLatin1(",")));
    if (!caption.trimmed().isEmpty()) {
        command += QString::fromLatin1(" ") + QString::fromLatin1(encodedCaption.constData());
    }
    command += QLatin1Char('\n');

    m_backend->write(command.toLocal8Bit());
    if (!m_backend->waitForBytesWritten(100)) {
        const QString message = QString::fromUtf8("사진 묶음 전송 실패: %1").arg(m_backend->errorString());
        appendLog(message);
        setStatusText(message);
        return message;
    }

    appendLog(QString::fromLatin1("async send command: sendphotoalbum64 %1 count=%2")
            .arg(m_currentChatId).arg(encodedPaths.size()));
    return QString::fromLatin1("SEND_QUEUED");
}

QString ApplicationUI::sendCurrentChatFile(const QString &pathOrSource, const QString &caption)
{
    return sendCurrentChatLocalMedia(pathOrSource, caption, QString::fromLatin1("sendfile64"),
            QString::fromUtf8("파일을 전송 중입니다..."));
}

QString ApplicationUI::sendCurrentChatVideo(const QString &pathOrSource, const QString &caption)
{
    return sendCurrentChatLocalMedia(pathOrSource, caption, QString::fromLatin1("sendvideo64"),
            QString::fromUtf8("동영상을 전송 중입니다..."));
}

QString ApplicationUI::sendCurrentChatLocalMedia(const QString &pathOrSource, const QString &caption,
        const QString &commandName, const QString &busyMessage)
{
    const QString path = localPathFromPathOrSource(pathOrSource);
    if (path.isEmpty()) {
        return QString::fromUtf8("보낼 파일을 선택해 주세요.");
    }
    const QFileInfo fileInfo(path);
    if (!fileInfo.exists() || !fileInfo.isFile()) {
        const QString message = QString::fromUtf8("선택한 파일을 찾을 수 없습니다.");
        appendLog(QString::fromLatin1("send media source missing: %1").arg(path));
        setStatusText(message);
        return message;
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

    const QByteArray encodedPath = fileInfo.absoluteFilePath().toUtf8().toBase64();
    const QByteArray encodedCaption = caption.trimmed().toUtf8().toBase64();
    QString command = QString::fromLatin1("%1 %2 %3")
            .arg(commandName)
            .arg(m_currentChatId)
            .arg(QString::fromLatin1(encodedPath.constData()));
    if (!caption.trimmed().isEmpty()) {
        command += QString::fromLatin1(" ") + QString::fromLatin1(encodedCaption.constData());
    }
    command += QLatin1Char('\n');

    m_backend->write(command.toLocal8Bit());
    if (!m_backend->waitForBytesWritten(100)) {
        const QString message = QString::fromUtf8("첨부 전송 실패: %1").arg(m_backend->errorString());
        appendLog(message);
        setStatusText(message);
        return message;
    }

    appendLog(QString::fromLatin1("async send command: %1 %2 <path> (%3)")
            .arg(commandName, m_currentChatId, busyMessage));
    return QString::fromLatin1("SEND_QUEUED");
}

QString ApplicationUI::downloadMediaFile(const QString &fileId)
{
    const QString trimmedFileId = fileId.trimmed();
    if (trimmedFileId.isEmpty()) {
        return QString::fromUtf8("다운로드할 파일 정보가 없습니다.");
    }
    if (!m_backend || m_backend->state() == QProcess::NotRunning) {
        startBackend();
        return QString::fromUtf8("텔레그램에 연결 중입니다...");
    }
    if (!m_authorized) {
        setStatusText(QString::fromUtf8("로그인이 필요합니다."));
        return QString::fromUtf8("로그인이 필요합니다.");
    }

    const QString command = QString("download %1\n").arg(trimmedFileId);
    m_backend->write(command.toLocal8Bit());
    if (!m_backend->waitForBytesWritten(100)) {
        const QString message = QString::fromUtf8("파일 다운로드 요청 실패: %1").arg(m_backend->errorString());
        appendLog(message);
        setStatusText(message);
        return message;
    }

    if (!m_requestedMediaFileIds.contains(trimmedFileId)) {
        m_requestedMediaFileIds.append(trimmedFileId);
    }
    appendLog(QString("async send command: download %1 (manual media)").arg(trimmedFileId));
    setStatusText(QString::fromUtf8("파일 다운로드를 시작했습니다."));
    return QString::fromUtf8("파일 다운로드를 시작했습니다.");
}

QString ApplicationUI::downloadMediaFileTo(const QString &fileId, const QString &destinationPathOrUrl)
{
    const QString trimmedFileId = fileId.trimmed();
    const QString destinationPath = localPathFromPathOrSource(destinationPathOrUrl);
    if (trimmedFileId.isEmpty() || destinationPath.isEmpty()) {
        return QString::fromUtf8("저장할 파일 정보가 없습니다.");
    }

    const QString cachedSource = m_mediaFileSources.value(trimmedFileId);
    if (!cachedSource.isEmpty() && localPathExistsFromSource(cachedSource)) {
        return copyMediaFileTo(cachedSource, destinationPath);
    }

    m_pendingMediaSavePaths.insert(trimmedFileId, destinationPath);
    const QString result = downloadMediaFile(trimmedFileId);
    if (result == QString::fromUtf8("파일 다운로드를 시작했습니다.")) {
        const QString message = QString::fromUtf8("다운로드 중입니다. 완료되면 선택한 위치에 저장합니다.");
        setStatusText(message);
        appendLog(QString::fromLatin1("pending media save: file=%1 dest=%2")
                .arg(trimmedFileId, destinationPath));
        return message;
    }

    m_pendingMediaSavePaths.remove(trimmedFileId);
    return result;
}

QString ApplicationUI::copyMediaFileTo(const QString &sourcePathOrUrl, const QString &destinationPathOrUrl)
{
    const QString sourcePath = localPathFromPathOrSource(sourcePathOrUrl);
    const QString destinationPath = localPathFromPathOrSource(destinationPathOrUrl);
    if (sourcePath.isEmpty() || destinationPath.isEmpty()) {
        return QString::fromUtf8("저장할 파일 정보가 없습니다.");
    }

    const QFileInfo sourceInfo(sourcePath);
    if (!sourceInfo.exists()) {
        const QString message = QString::fromUtf8("파일이 아직 다운로드되지 않았습니다.");
        appendLog(QString::fromLatin1("copy media source missing: %1").arg(sourcePath));
        setStatusText(message);
        return message;
    }

    const QFileInfo destinationInfo(destinationPath);
    QDir().mkpath(destinationInfo.absolutePath());
    if (destinationInfo.exists() && !QFile::remove(destinationInfo.absoluteFilePath())) {
        const QString message = QString::fromUtf8("기존 파일을 덮어쓸 수 없습니다.");
        appendLog(QString::fromLatin1("copy media remove failed: %1").arg(destinationInfo.absoluteFilePath()));
        setStatusText(message);
        return message;
    }

    if (!QFile::copy(sourceInfo.absoluteFilePath(), destinationInfo.absoluteFilePath())) {
        const QString message = QString::fromUtf8("파일 저장에 실패했습니다.");
        appendLog(QString::fromLatin1("copy media failed: %1 -> %2")
                .arg(sourceInfo.absoluteFilePath()).arg(destinationInfo.absoluteFilePath()));
        setStatusText(message);
        return message;
    }

    const QString message = QString::fromUtf8("저장 완료: %1").arg(destinationInfo.absoluteFilePath());
    appendLog(QString::fromLatin1("copy media saved: %1 -> %2")
            .arg(sourceInfo.absoluteFilePath()).arg(destinationInfo.absoluteFilePath()));
    setStatusText(message);
    return message;
}

QString ApplicationUI::clearCachedData()
{
    ensureLogDir();

    int removed = 0;
    removed += removeFileIfPresent(QString::fromLatin1(kChatCachePath));
    removed += removeFileIfPresent(QString::fromLatin1(kAvatarSourceCachePath));
    removed += removeFilesMatching(QString::fromLatin1(kLogDir),
            QStringList() << QString::fromLatin1("message_cache_*.jsonl"));
    removed += removeDirectoryTree(QString::fromLatin1(kLogDir) + QString::fromLatin1("/avatars"));

    m_chatCacheLines.clear();
    m_seenChatIds.clear();
    m_seenMessageIds.clear();
    m_requestedPhotoFileIds.clear();
    m_requestedMediaFileIds.clear();
    m_photoFileSources.clear();
    m_mediaFileSources.clear();
    m_pendingMediaSavePaths.clear();

    m_chatModel->clear();
    m_messageModel->clear();
    m_chatCount = 0;
    m_messageCount = 0;
    emit chatCacheReadyChanged();
    emit messageCountChanged();

    const QString message = QString::fromUtf8("저장된 대화 데이터를 삭제했습니다.");
    appendLog(QString::fromLatin1("local cached data cleared removed=%1").arg(removed));
    setStatusText(message);

    if (m_authorized && m_backend && m_backend->state() != QProcess::NotRunning) {
        m_chatsRequested = false;
        requestChatsFromBackend(false);
    }

    return message;
}

void ApplicationUI::logUiEvent(const QString &message)
{
#ifdef QT_NO_DEBUG
    Q_UNUSED(message);
#else
    appendLog(QString::fromLatin1("UI_EVENT %1").arg(message.left(512)));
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

QString ApplicationUI::openLocalFile(const QString &pathOrSource)
{
    const QString path = localPathFromPathOrSource(pathOrSource);
    if (path.isEmpty()) {
        return QString::fromUtf8("열 파일 정보가 없습니다.");
    }

    const QFileInfo info(path);
    if (!info.exists()) {
        const QString message = QString::fromUtf8("파일이 아직 다운로드되지 않았습니다.");
        appendLog(QString::fromLatin1("open local file missing: %1").arg(path));
        setStatusText(message);
        return message;
    }

    const bool opened = QDesktopServices::openUrl(QUrl::fromLocalFile(info.absoluteFilePath()));
    if (!opened) {
        const QString message = QString::fromUtf8("이 파일을 열 수 없습니다.");
        appendLog(QString::fromLatin1("open local file failed: %1").arg(info.absoluteFilePath()));
        setStatusText(message);
        return message;
    }

    appendLog(QString::fromLatin1("open local file: %1").arg(info.absoluteFilePath()));
    setStatusText(QString::fromUtf8("파일을 여는 중입니다..."));
    return QString::fromUtf8("파일을 여는 중입니다...");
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
    } else if (normalized == QString::fromLatin1("leave")) {
        command = QString("leave %1\n").arg(m_currentChatId);
        message = QString::fromUtf8("대화방에서 나가는 중입니다...");
    } else if (normalized == QString::fromLatin1("delete")) {
        command = QString("delete_chat %1\n").arg(m_currentChatId);
        message = QString::fromUtf8("대화방을 삭제하는 중입니다...");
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

void ApplicationUI::onDeferredStartup()
{
    startTelegram();
    if (storedNotificationMode() == QString::fromLatin1("private_vps_push")
            && privatePushPairingStatus() != QString::fromLatin1("unpaired")) {
        startWakeChannel();
    }
}

int ApplicationUI::loadCachedChatsIntoEmptyModel(bool updateStatus)
{
    if (!m_chatModel || m_chatModel->size() > 0) {
        return 0;
    }

    const int cachedChats = loadChatCacheIntoModel(m_chatModel, &m_seenChatIds, &m_chatCacheLines, &m_photoFileSources);
    if (cachedChats > 0) {
        m_chatCount = m_chatModel->size();
        appendLog(QString("loaded cached chats after auth: %1").arg(cachedChats));
        emit chatCacheReadyChanged();
        if (updateStatus) {
            setStatusText(QString("Loaded %1 cached chats.").arg(m_chatCount));
        }
    }
    return cachedChats;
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
    }
}

void ApplicationUI::startBackend()
{
    if (m_backend && m_backend->state() != QProcess::NotRunning) {
        if (!m_authorized) {
            m_backend->write("state\n");
            m_backend->write("params\n");
            m_backend->write("state\n");
            m_backend->waitForBytesWritten(100);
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

    m_backend->write("state\n");
    m_backend->write("params\n");
    m_backend->write("state\n");
    m_backend->waitForBytesWritten(100);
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
        m_backend->write("state\n");
        m_backend->write("params\n");
        m_backend->write("state\n");
        m_backend->waitForBytesWritten(100);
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
        m_backend->write("state\n");
        m_backend->write("params\n");
        m_backend->write("state\n");
        m_backend->waitForBytesWritten(100);
        return;
    }

    if (m_historyRequested && m_currentChatId == chatId) {
        setStatusText(QString::fromLatin1("Loading chat history..."));
        return;
    }

    m_historyRequested = true;
    m_loadingHistory = true;
    setStatusText(QString::fromLatin1("Loading chat history..."));

    const QString command = clear
            ? QString("open %1\n").arg(chatId)
            : QString("history %1 50\n").arg(chatId);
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
    const QString trimmedMessageId = messageId.trimmed();
    if (m_currentChatId.isEmpty() || trimmedMessageId.isEmpty()
            || trimmedMessageId.startsWith(QLatin1Char('-'))) {
        return;
    }

    updateChatUnreadText(m_chatModel, m_currentChatId, QString());
    if (!m_backend || m_backend->state() == QProcess::NotRunning || !m_authorized) {
        return;
    }

    const QString command = QString::fromLatin1("read %1 %2\n").arg(m_currentChatId, trimmedMessageId);
    m_backend->write(command.toLocal8Bit());
    if (!m_backend->waitForBytesWritten(50)) {
        appendLog(QString::fromLatin1("async read write warning: %1").arg(m_backend->errorString()));
    } else {
        appendLog(QString::fromLatin1("async send command: read %1 %2").arg(m_currentChatId, trimmedMessageId));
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

void ApplicationUI::handleBackendText(const QString &text)
{
    if (m_simplePushRegistrationPending) {
        if (text.contains(QString::fromLatin1("ERR unknown_command"))) {
            m_simplePushRegistrationPending = false;
            setSimplePushRegistrationStatus(QString::fromLatin1("unsupported: ERR unknown_command"));
            setLastNotificationError(QString::fromLatin1("Simple Push backend command unsupported"));
            appendLog(QString::fromLatin1("push.simple_register result: ERR unknown_command"));
        } else if (text.contains(QString::fromLatin1("OK register_simple_push"))
                || text.contains(QString::fromLatin1("OK registerDevice"))
                || text.contains(QString::fromLatin1("TD_OK registerDevice"))) {
            m_simplePushRegistrationPending = false;
            setSimplePushRegistrationStatus(QString::fromLatin1("registered"));
            setLastNotificationError(QString::fromLatin1("none"));
            appendLog(QString::fromLatin1("push.simple_register result: OK"));
        } else if (text.contains(QString::fromLatin1("ERR "))) {
            const QString error = firstBackendErrorLine(text);
            m_simplePushRegistrationPending = false;
            setSimplePushRegistrationStatus(QString::fromLatin1("error: ") + error.left(96));
            setLastNotificationError(QString::fromLatin1("Simple Push backend error"));
            appendLog(QString("push.simple_register result: %1").arg(error));
        }
    }

    if (m_backendVersionDiagnosticPending) {
        const QString summary = backendVersionDiagnosticSummary(text);
        if (summary != QString::fromLatin1("NO_BACKEND_VERSION_OUTPUT")) {
            appendLog(QString("backend version diagnostic result: %1").arg(summary));
            if (summary != QString::fromLatin1("BACKEND_READY_NO_VERSION_OUTPUT")) {
                m_backendVersionDiagnosticPending = false;
            }
        }
    }

    if (text.contains(QString::fromLatin1("BACKEND_READY"))) {
        m_backendReady = true;
    }

    if (textHasAuthReady(text)) {
        setAuthStateKnown(true);
        setAuthorized(true);
        if (!m_currentChatId.isEmpty() && !m_loadingHistory && m_messageCount <= 0) {
            requestHistoryFromBackend(m_currentChatId, true);
        } else if (!m_loadingChats) {
            const int cachedChats = loadCachedChatsIntoEmptyModel(true);
            requestChatsFromBackend(cachedChats <= 0 && m_chatCount <= 0);
        }
        return;
    }

    if (textHasAuthWait(text)) {
        setAuthStateKnown(true);
        setAuthorized(false);
        setStatusText(QString::fromLatin1("Login is required."));
        autoLogoutCachedUi();
    }

    if (textHasBackendFailure(text)) {
        setAuthStateKnown(true);
        setStatusText(QString::fromLatin1("Telegram backend reported an error."));
        appendLog("ASYNC_BACKEND_TEXT_FAILURE_BEGIN");
        appendLog(text);
        appendLog("ASYNC_BACKEND_TEXT_FAILURE_END");
    }
}

void ApplicationUI::handleBackendEvents(const QString &text)
{
    bool sawMessageAppend = false;
    const QStringList lines = text.split(QLatin1Char('\n'));
    for (int i = 0; i < lines.count(); ++i) {
        const QString line = lines.at(i).trimmed();
        if (line.isEmpty()) {
            continue;
        }

        if (line.contains(QString::fromLatin1("\"type\":\"backend_ready\""))) {
            m_backendReady = true;
        }

        if (line.contains(QString::fromLatin1("\"type\":\"td_diagnostic\""))) {
            const QString stage = jsonStringValue(line, QString::fromLatin1("stage"));
            const QString tdlibLog = jsonStringValue(line, QString::fromLatin1("tdlib_log"));
            setAuthStateKnown(true);
            setAuthorized(false);
            setStatusText(QString::fromLatin1("TDLib init diagnostic: %1").arg(stage.isEmpty()
                    ? QString::fromLatin1("check log") : stage));
            appendLog(QString::fromLatin1("TD_DIAGNOSTIC_EVENT %1").arg(line));
            if (!tdlibLog.isEmpty()) {
                appendLog(QString::fromLatin1("TDLIB_INTERNAL_LOG %1").arg(tdlibLog));
            }
            continue;
        }

        if (line.contains(QString::fromLatin1("\"type\":\"td_error\""))) {
            const QString extra = jsonStringValue(line, QString::fromLatin1("extra"));
            const QString message = jsonStringValue(line, QString::fromLatin1("message"));
            if (extra == QString::fromLatin1("params")) {
                setAuthStateKnown(true);
                setAuthorized(false);
                setStatusText(QString::fromLatin1("TDLib parameters error."));
                appendLog(QString::fromLatin1("TDLIB_PARAMS_ERROR %1").arg(message));
                continue;
            }
        }

        if (line.contains(QString::fromLatin1("\"type\":\"auth_state\""))) {
            const QString state = jsonStringValue(line, QString::fromLatin1("state"));
            if (state == QString::fromLatin1("Ready")) {
                setAuthStateKnown(true);
                setAuthorized(true);
                if (!m_currentChatId.isEmpty() && !m_loadingHistory && m_messageCount <= 0) {
                    requestHistoryFromBackend(m_currentChatId, true);
                } else if (!m_loadingChats) {
                    const int cachedChats = loadCachedChatsIntoEmptyModel(true);
                    requestChatsFromBackend(cachedChats <= 0 && m_chatCount <= 0);
                }
            } else if (state == QString::fromLatin1("WaitTdlibParameters")) {
                setStatusText(QString::fromLatin1("Preparing Telegram..."));
            } else if (state.startsWith(QString::fromLatin1("Wait"))) {
                setAuthStateKnown(true);
                setAuthorized(false);
                setStatusText(QString::fromLatin1("Login is required."));
                autoLogoutCachedUi();
            }
        }

        if (line.contains(QString::fromLatin1("\"type\":\"need\""))) {
            const QString need = jsonStringValue(line, QString::fromLatin1("what"));
            if (need == QString::fromLatin1("params")
                    || need == QString::fromLatin1("tdlib_parameters")
                    || line.contains(QString::fromLatin1("params"))) {
                setStatusText(QString::fromLatin1("Preparing Telegram..."));
            } else {
                setAuthStateKnown(true);
                setAuthorized(false);
                setStatusText(QString::fromLatin1("Login is required."));
                autoLogoutCachedUi();
            }
        }

        if (line.contains(QString::fromLatin1("\"type\":\"chats_begin\""))) {
            if (m_chatModel->size() == 0) {
                m_seenChatIds.clear();
                m_chatCount = 0;
            } else {
                m_chatCount = m_chatModel->size();
            }
            m_loadingChats = true;
            if (!m_silentChatRefresh) {
                setStatusText(QString::fromLatin1("Loading chats..."));
            }
            continue;
        }

        if (line.contains(QString::fromLatin1("\"type\":\"file\""))) {
            bool fileIdOk = false;
            const qint64 fileId = jsonIntegerValue(line, QString::fromLatin1("id"), &fileIdOk);
            const QString path = jsonStringValue(line, QString::fromLatin1("path"));
            if (fileIdOk) {
                const QString fileIdText = QString::number(fileId);
                const bool requestedMediaFile = m_requestedMediaFileIds.contains(fileIdText);
                const bool requestedProfilePhoto = m_requestedPhotoFileIds.contains(fileIdText);
                const QString mediaSource = localFileSourceForPath(path);
                if (!mediaSource.isEmpty()) {
                    m_mediaFileSources.insert(fileIdText, mediaSource);
                    int mediaUpdated = updateMessageMediaSource(m_messageModel, fileIdText, mediaSource, path);
                    if (mediaUpdated <= 0 && requestedMediaFile) {
                        mediaUpdated = updateLatestOutgoingPhotoMediaFallback(m_messageModel,
                                fileIdText, mediaSource, path);
                        if (mediaUpdated > 0) {
                            appendLog(QString::fromLatin1("message media fallback ready: id=%1 rows=%2 path=%3")
                                    .arg(fileIdText)
                                    .arg(mediaUpdated)
                                    .arg(path));
                        }
                    }
                    if (mediaUpdated > 0) {
                        appendLog(QString::fromLatin1("message media ready: id=%1 rows=%2 source=%3")
                                .arg(fileIdText)
                                .arg(mediaUpdated)
                                .arg(mediaSource));
                        scheduleMessageCacheWrite();
#ifdef TGXBB10_DEBUG_LAYOUT
                        appendMessageLayoutLog(QString::fromLatin1("media_ready"), m_currentChatId, m_messageModel);
#endif
                    } else {
                        appendLog(QString::fromLatin1("message media no row: id=%1 currentChat=%2 rows=%3 path=%4")
                                .arg(fileIdText, m_currentChatId)
                                .arg(m_messageModel ? m_messageModel->size() : 0)
                                .arg(path));
                    }
                } else {
                    appendLog(QString::fromLatin1("message media file ignored: id=%1 path=%2 exists=%3")
                            .arg(fileIdText, path)
                            .arg(QFileInfo(path).exists() ? QString::fromLatin1("yes") : QString::fromLatin1("no")));
                }

                if (!path.isEmpty() && m_pendingMediaSavePaths.contains(fileIdText)) {
                    const QString destinationPath = m_pendingMediaSavePaths.take(fileIdText);
                    appendLog(QString::fromLatin1("pending media save complete event: file=%1 source=%2 dest=%3")
                            .arg(fileIdText, path, destinationPath));
                    copyMediaFileTo(path, destinationPath);
                }

                const QString avatarSource = roundedAvatarSourceForLocalPath(path);
                if (!avatarSource.isEmpty() && requestedProfilePhoto) {
                    m_photoFileSources.insert(fileIdText, avatarSource);
                    updateChatAvatarSource(m_chatModel, fileIdText, avatarSource);
                    updateMessageAvatarSource(m_messageModel, fileIdText, avatarSource);
                    writeAvatarSourceCache(m_photoFileSources);
                    appendLog(QString("profile photo ready: id=%1 source=%2").arg(fileIdText).arg(avatarSource));
                } else if (!avatarSource.isEmpty() && requestedMediaFile) {
                    appendLog(QString::fromLatin1("profile photo skipped for media file: id=%1 path=%2")
                            .arg(fileIdText, path));
                }
            }
            continue;
        }

        if (line.contains(QString::fromLatin1("\"type\":\"contacts\""))) {
            const int arrayPos = line.indexOf(QString::fromLatin1("\"user_ids\":["));
            const int arrayEnd = arrayPos >= 0 ? line.indexOf(QLatin1Char(']'), arrayPos) : -1;
            m_contactModel->clear();
            if (arrayPos >= 0 && arrayEnd > arrayPos) {
                const QString idsText = line.mid(arrayPos + 12, arrayEnd - arrayPos - 12);
                const QStringList ids = idsText.split(QLatin1Char(','), QString::SkipEmptyParts);
                for (int idIndex = 0; idIndex < ids.count(); ++idIndex) {
                    const QString userId = ids.at(idIndex).trimmed();
                    if (userId.isEmpty()) {
                        continue;
                    }
                    QVariantMap row;
                    row.insert(QString::fromLatin1("userId"), userId);
                    row.insert(QString::fromLatin1("name"), QString());
                    m_contactModel->append(QVariant(row));
                }
            }
            appendLog(QString::fromLatin1("contacts received count=%1").arg(m_contactModel->size()));
            continue;
        }

        if (line.contains(QString::fromLatin1("\"type\":\"private_chat\""))) {
            bool chatOk = false;
            const qint64 chatId = jsonIntegerValue(line, QString::fromLatin1("chat_id"), &chatOk);
            const QString title = jsonStringValue(line, QString::fromLatin1("title"));
            if (chatOk && chatId != 0) {
                emit privateChatReady(QString::number(chatId), title);
            }
            continue;
        }

        if (isUserEventLine(line) || isSenderChatEventLine(line)) {
            bool idOk = false;
            const qint64 id = jsonIntegerValue(line, QString::fromLatin1("id"), &idOk);
            const QString idText = idOk && id != 0 ? QString::number(id) : QString();
            const QString name = jsonStringValue(line, QString::fromLatin1("name"));
            if (isUserEventLine(line) && !idText.isEmpty() && !name.isEmpty()) {
                for (int contactIndex = 0; contactIndex < m_contactModel->size(); ++contactIndex) {
                    QVariantMap contactRow = m_contactModel->value(contactIndex).toMap();
                    if (contactRow.value(QString::fromLatin1("userId")).toString() == idText) {
                        if (contactRow.value(QString::fromLatin1("name")).toString() != name) {
                            contactRow.insert(QString::fromLatin1("name"), name);
                            m_contactModel->replace(contactIndex, QVariant(contactRow));
                        }
                        break;
                    }
                }
            }
            bool photoOk = false;
            const qint64 photoSmallId = jsonIntegerValue(line, QString::fromLatin1("photo_small_id"), &photoOk);
            const QString photoIdText = photoOk && photoSmallId > 0 ? QString::number(photoSmallId) : QString();
            const bool userEvent = isUserEventLine(line);
            const int updated = updateMessageSenderInfo(m_messageModel,
                    userEvent ? idText : QString(),
                    userEvent ? QString() : idText,
                    name, photoIdText, &m_photoFileSources);
            if (!photoIdText.isEmpty() && !m_requestedPhotoFileIds.contains(photoIdText)
                    && m_backend && m_backend->state() != QProcess::NotRunning) {
                const QString command = QString("downloadp %1\n").arg(photoIdText);
                m_backend->write(command.toLocal8Bit());
                m_requestedPhotoFileIds.append(photoIdText);
                appendLog(QString("async send command: downloadp %1 (sender profile)").arg(photoIdText));
            }
            if (updated > 0 && !m_currentChatId.isEmpty()) {
                appendLog(QString::fromLatin1("message sender info updated rows=%1; cache write deferred").arg(updated));
            }
            continue;
        }

        if (isChatEventLine(line)) {
            const QString chatId = chatEventIdText(line);
            if (!chatId.isEmpty()) {
                m_chatCacheLines.insert(chatId, line);
            }
            const bool hadCachedChats = hasCachedChats();
            const bool inserted = appendChatRowFromLine(m_chatModel, line, &m_seenChatIds, &m_photoFileSources);
            Q_UNUSED(inserted);
            m_chatCount = m_chatModel->size();
            if (!hadCachedChats && m_chatCount > 0) {
                emit chatCacheReadyChanged();
            }
            bool photoOk = false;
            const qint64 photoSmallId = jsonIntegerValue(line, QString::fromLatin1("photo_small_id"), &photoOk);
            const QString photoIdText = photoOk && photoSmallId > 0 ? QString::number(photoSmallId) : QString();
            if (!photoIdText.isEmpty() && !m_requestedPhotoFileIds.contains(photoIdText)
                    && m_backend && m_backend->state() != QProcess::NotRunning) {
                const QString command = QString("downloadp %1\n").arg(photoIdText);
                m_backend->write(command.toLocal8Bit());
                m_requestedPhotoFileIds.append(photoIdText);
                appendLog(QString("async send command: downloadp %1 (chat photo)").arg(photoIdText));
            }
            if (!m_currentChatId.isEmpty() && chatId == m_currentChatId) {
                updateChatUnreadText(m_chatModel, chatId, QString());
            }
            continue;
        }

        if (line.contains(QString::fromLatin1("\"type\":\"chat_unread\""))) {
            bool chatOk = false;
            const qint64 chatId = jsonIntegerValue(line, QString::fromLatin1("chat_id"), &chatOk);
            bool unreadOk = false;
            const qint64 unread = jsonIntegerValue(line, QString::fromLatin1("unread_count"), &unreadOk);
            const QString chatIdText = chatOk ? QString::number(chatId) : QString();
            if (!chatIdText.isEmpty()) {
                const bool currentChat = chatIdText == m_currentChatId;
                updateChatUnreadText(m_chatModel, chatIdText,
                        currentChat || !unreadOk || unread <= 0 ? QString() : QString::number(unread));
                if (currentChat) {
                    markCurrentChatRead();
                }
            }
            continue;
        }

        if (line.contains(QString::fromLatin1("\"type\":\"chat_read\""))) {
            bool chatOk = false;
            const qint64 chatId = jsonIntegerValue(line, QString::fromLatin1("chat_id"), &chatOk);
            const QString chatIdText = chatOk ? QString::number(chatId) : QString();
            if (!chatIdText.isEmpty()) {
                updateChatUnreadText(m_chatModel, chatIdText, QString());
            }
            continue;
        }

        if (line.contains(QString::fromLatin1("\"type\":\"history_begin\""))) {
            bool chatOk = false;
            const qint64 chatId = jsonIntegerValue(line, QString::fromLatin1("chat_id"), &chatOk);
            if (chatOk && QString::number(chatId) == m_currentChatId) {
                const bool clear = jsonBoolValue(line, QString::fromLatin1("clear"), true);
                if (clear && m_messageModel->size() == 0) {
                    m_messageModel->clear();
                    m_seenMessageIds.clear();
                    m_messageCount = 0;
                    m_messageCount = loadMessageCacheIntoModel(m_messageModel, m_currentChatId, &m_seenMessageIds,
                            &m_photoFileSources, &m_mediaFileSources);
                    emit messageCountChanged();
                } else if (clear) {
                    appendLog(QString::fromLatin1("message cache reload skipped chat=%1 rows=%2")
                            .arg(m_currentChatId).arg(m_messageModel->size()));
                }
                m_loadingHistory = true;
                setStatusText(QString::fromLatin1("Loading chat history..."));
            }
            continue;
        }

        if (line.contains(QString::fromLatin1("\"type\":\"reply_preview\""))) {
            bool chatOk = false;
            const qint64 chatId = jsonIntegerValue(line, QString::fromLatin1("chat_id"), &chatOk);
            bool messageOk = false;
            const qint64 messageId = jsonIntegerValue(line, QString::fromLatin1("message_id"), &messageOk);
            bool replySenderUserOk = false;
            const qint64 replySenderUserId = jsonIntegerValue(line, QString::fromLatin1("reply_sender_user_id"), &replySenderUserOk);
            bool replySenderChatOk = false;
            const qint64 replySenderChatId = jsonIntegerValue(line, QString::fromLatin1("reply_sender_chat_id"), &replySenderChatOk);
            const QString chatIdText = chatOk ? QString::number(chatId) : QString();
            if (chatIdText == m_currentChatId && messageOk) {
                const int updated = updateMessageReplyPreview(m_messageModel, chatIdText, QString::number(messageId),
                        jsonStringValue(line, QString::fromLatin1("reply_sender")),
                        jsonStringValue(line, QString::fromLatin1("reply_text")),
                        replySenderUserOk && replySenderUserId != 0 ? QString::number(replySenderUserId) : QString(),
                        replySenderChatOk && replySenderChatId != 0 ? QString::number(replySenderChatId) : QString());
                if (updated > 0) {
                    appendLog(QString::fromLatin1("reply preview updated chat=%1 message=%2").arg(chatIdText).arg(messageId));
                }
            }
            continue;
        }

        if (line.contains(QString::fromLatin1("\"type\":\"message_send_succeeded\""))) {
            bool chatOk = false;
            const qint64 chatId = jsonIntegerValue(line, QString::fromLatin1("chat_id"), &chatOk);
            bool oldOk = false;
            const qint64 oldId = jsonIntegerValue(line, QString::fromLatin1("old_id"), &oldOk);
            bool newOk = false;
            const qint64 newId = jsonIntegerValue(line, QString::fromLatin1("new_id"), &newOk);
            const QString chatIdText = chatOk ? QString::number(chatId) : QString();
            const QString oldIdText = oldOk ? QString::number(oldId) : QString();
            const QString newIdText = newOk ? QString::number(newId) : QString();
            if (chatIdText == m_currentChatId && !oldIdText.isEmpty() && !newIdText.isEmpty()) {
                const int reconciled = reconcileOutgoingMessageId(m_messageModel, chatIdText, oldIdText, newIdText);
                if (reconciled != 0) {
                    m_seenMessageIds.removeAll(oldIdText);
                    if (!m_seenMessageIds.contains(newIdText)) {
                        m_seenMessageIds.append(newIdText);
                    }
                    if (reconciled < 0 && m_messageCount > 0) {
                        --m_messageCount;
                        emit messageCountChanged();
                    }
                    appendLog(QString::fromLatin1("message send id reconciled chat=%1 old=%2 new=%3 result=%4")
                            .arg(chatIdText, oldIdText, newIdText).arg(reconciled));
                }
            }
            continue;
        }

        if (line.contains(QString::fromLatin1("\"type\":\"messages_deleted\""))) {
            bool chatOk = false;
            const qint64 chatId = jsonIntegerValue(line, QString::fromLatin1("chat_id"), &chatOk);
            if (chatOk && QString::number(chatId) == m_currentChatId) {
                const int arrayPos = line.indexOf(QString::fromLatin1("\"message_ids\":["));
                const int arrayEnd = arrayPos >= 0 ? line.indexOf(QLatin1Char(']'), arrayPos) : -1;
                if (arrayPos >= 0 && arrayEnd > arrayPos) {
                    const QString idsText = line.mid(arrayPos + 15, arrayEnd - arrayPos - 15);
                    const QStringList ids = idsText.split(QLatin1Char(','), QString::SkipEmptyParts);
                    int removed = 0;
                    for (int idIndex = 0; idIndex < ids.count(); ++idIndex) {
                        const QString messageId = ids.at(idIndex).trimmed();
                        for (int rowIndex = m_messageModel->size() - 1; rowIndex >= 0; --rowIndex) {
                            const QVariantMap row = m_messageModel->value(rowIndex).toMap();
                            if (row.value(QString::fromLatin1("messageId")).toString() == messageId) {
                                m_messageModel->removeAt(rowIndex);
                                m_seenMessageIds.removeAll(messageId);
                                ++removed;
                            }
                        }
                    }
                    if (removed > 0) {
                        m_messageCount = qMax(0, m_messageCount - removed);
                        sawMessageAppend = true;
                        ++m_messageRevision;
                        emit messageRevisionChanged();
                        updateMessageGroupMarkers(m_messageModel);
                        scheduleMessageCacheWrite();
                        appendLog(QString::fromLatin1("messages deleted from ui chat=%1 count=%2")
                                .arg(m_currentChatId)
                                .arg(removed));
                    }
                }
            }
            continue;
        }

        if (line.contains(QString::fromLatin1("\"type\":\"message_update\""))) {
            bool chatOk = false;
            const qint64 chatId = jsonIntegerValue(line, QString::fromLatin1("chat_id"), &chatOk);
            bool idOk = false;
            const qint64 messageId = jsonIntegerValue(line, QString::fromLatin1("id"), &idOk);
            if (chatOk && idOk && QString::number(chatId) == m_currentChatId) {
                const QString newText = jsonStringValue(line, QString::fromLatin1("text"));
                const QString idText = QString::number(messageId);
                for (int rowIndex = 0; rowIndex < m_messageModel->size(); ++rowIndex) {
                    QVariantMap row = m_messageModel->value(rowIndex).toMap();
                    if (row.value(QString::fromLatin1("messageId")).toString() == idText) {
                        if (row.value(QString::fromLatin1("text")).toString() != newText) {
                            row.insert(QString::fromLatin1("text"), newText);
                            m_messageModel->replace(rowIndex, QVariant(row));
                            ++m_messageRevision;
                            emit messageRevisionChanged();
                            scheduleMessageCacheWrite();
                        }
                        break;
                    }
                }
            }
            continue;
        }

        const bool liveNewMessage = line.contains(QString::fromLatin1("\"type\":\"message_new\""))
                || line.contains(QString::fromLatin1("\"type\": \"message_new\""));
        bool messageLineChatOk = false;
        const qint64 messageLineChatId = jsonIntegerValue(line, QString::fromLatin1("chat_id"), &messageLineChatOk);
        if (liveNewMessage && messageLineChatOk) {
            maybeNotifyNewMessage(line, QString::number(messageLineChatId));
        }
        const bool currentMessageLine = isMessageEventLine(line)
                && messageLineChatOk
                && QString::number(messageLineChatId) == m_currentChatId;
        if (currentMessageLine) {
            const bool appended = appendMessageRowFromLine(m_messageModel, line, m_currentChatId, &m_seenMessageIds,
                    !liveNewMessage, &m_photoFileSources, &m_mediaFileSources);
            if (appended) {
                ++m_messageCount;
                sawMessageAppend = true;
            }
            bool readMessageOk = false;
            const qint64 readMessageId = jsonIntegerValue(line, QString::fromLatin1("id"), &readMessageOk);
            if (liveNewMessage && readMessageOk && readMessageId > 0) {
                markCurrentChatReadAtMessage(QString::number(readMessageId));
            }
            bool mediaFileOk = false;
            const qint64 mediaFileId = jsonIntegerValue(line, QString::fromLatin1("file_id"), &mediaFileOk);
            const QString mediaFileIdText = mediaFileOk && mediaFileId > 0 ? QString::number(mediaFileId) : QString();
            const QString mediaType = jsonStringValue(line, QString::fromLatin1("media_type"));
            if (mediaType == QString::fromLatin1("photo") && !mediaFileIdText.isEmpty()
                    && !m_requestedMediaFileIds.contains(mediaFileIdText)
                    && m_backend && m_backend->state() != QProcess::NotRunning) {
                const QString command = QString("download %1\n").arg(mediaFileIdText);
                m_backend->write(command.toLocal8Bit());
                m_requestedMediaFileIds.append(mediaFileIdText);
                appendLog(QString("async send command: download %1 (message photo)").arg(mediaFileIdText));
            }
            bool senderPhotoOk = false;
            const qint64 senderPhotoSmallId = jsonIntegerValue(line, QString::fromLatin1("sender_photo_small_id"), &senderPhotoOk);
            const QString senderPhotoIdText = senderPhotoOk && senderPhotoSmallId > 0 ? QString::number(senderPhotoSmallId) : QString();
            if (!senderPhotoIdText.isEmpty() && !m_requestedPhotoFileIds.contains(senderPhotoIdText)
                    && m_backend && m_backend->state() != QProcess::NotRunning) {
                const QString command = QString("downloadp %1\n").arg(senderPhotoIdText);
                m_backend->write(command.toLocal8Bit());
                m_requestedPhotoFileIds.append(senderPhotoIdText);
                appendLog(QString("async send command: downloadp %1 (sender photo)").arg(senderPhotoIdText));
            }
            continue;
        }

        if (line.contains(QString::fromLatin1("\"type\":\"history_end\""))) {
            bool chatOk = false;
            const qint64 chatId = jsonIntegerValue(line, QString::fromLatin1("chat_id"), &chatOk);
            if (chatOk && QString::number(chatId) == m_currentChatId) {
                m_loadingHistory = false;
                m_historyRequested = false;
#ifndef QT_NO_DEBUG
                appendMessageLayoutLog(m_messageModel,
                        QString::fromLatin1("history_end chat=%1").arg(m_currentChatId));
#endif
                if (m_messageCount > 0) {
                    if (m_messageCacheWriteTimer) {
                        m_messageCacheWriteTimer->stop();
                    }
                    writeMessageCacheFromModel(m_messageModel, m_currentChatId);
                    setStatusText(QString("Loaded %1 messages.").arg(m_messageCount));
                    markCurrentChatRead();
                } else {
                    setStatusText(QString::fromLatin1("No messages in this chat yet."));
                }
                emit messageCountChanged();
                ++m_messageRevision;
                emit messageRevisionChanged();
            }
            continue;
        }

        if (line.contains(QString::fromLatin1("\"type\":\"chats_end\""))) {
            m_loadingChats = false;
            m_chatsRequested = false;
            writeChatCacheLines(m_chatCacheLines);
            if (!m_silentChatRefresh) {
                if (m_chatCount > 0) {
                    setStatusText(QString("Loaded %1 chats.").arg(m_chatCount));
                } else {
                    setStatusText(QString::fromLatin1("No chats received yet."));
                }
            }
            m_silentChatRefresh = false;
        }
    }

    if (sawMessageAppend) {
        emit messageCountChanged();
    }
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

void ApplicationUI::onWakePollFinished()
{
    QNetworkReply *reply = qobject_cast<QNetworkReply *>(sender());
    if (!reply) {
        return;
    }
    if (reply != m_wakePollReply) {
        reply->deleteLater();
        return;
    }

    m_wakePollReply = 0;
    const bool stopped = m_wakeStopRequested;
    const int statusCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QNetworkReply::NetworkError networkError = reply->error();
    const QString errorString = reply->errorString();
    const QByteArray body = reply->readAll();
    const QString payload = QString::fromUtf8(body.constData(), body.size()).trimmed();
    reply->deleteLater();

    if (stopped) {
        return;
    }

    if (networkError != QNetworkReply::NoError) {
        scheduleWakeReconnect(QString::fromLatin1("poll_failed status=%1 error=%2")
                .arg(statusCode)
                .arg(errorString.left(96)));
        return;
    }

    m_wakeBackoffIndex = 0;
    m_wakeCurrentBackoffSeconds = 0;
    writeSetting(kWakeReconnectBackoffSecondsKey, 0);
    setWakeConnectionState(QString::fromLatin1("connected"), QString::fromLatin1("poll_ok"));
    setWakeLastError(QString::fromLatin1("none"));
    if (payload.isEmpty()) {
        const QString now = QDateTime::currentDateTimeUtc()
                .toString(QString::fromLatin1("yyyy-MM-dd'T'HH:mm:ss'Z'"));
        setWakeLastAck(QString::fromLatin1("heartbeat %1").arg(now));
        appendLog(QString::fromLatin1("push.wake_channel poll ok empty heartbeat"));
    } else {
        appendLog(QString::fromLatin1("push.wake_channel poll ok payload_len=%1").arg(payload.length()));
        handleWakePayload(payload);
    }

    if (m_wakeHeartbeatTimer) {
        m_wakeHeartbeatTimer->start(privatePushHeartbeatSeconds() * 1000);
    }
}

void ApplicationUI::onWakeAckFinished()
{
    QNetworkReply *reply = qobject_cast<QNetworkReply *>(sender());
    if (!reply) {
        return;
    }
    const int statusCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QNetworkReply::NetworkError networkError = reply->error();
    const QString errorString = reply->errorString();
    reply->deleteLater();

    if (networkError == QNetworkReply::NoError) {
        setWakeLastAck(QString::fromLatin1("ack_confirmed status=%1").arg(statusCode));
        appendLog(QString::fromLatin1("push.wake_channel wake_ack confirmed status=%1").arg(statusCode));
        return;
    }

    setWakeLastError(QString::fromLatin1("wake_ack_failed status=%1 error=%2")
            .arg(statusCode)
            .arg(errorString.left(96)));
    appendLog(QString::fromLatin1("push.wake_channel wake_ack failed status=%1 error=%2")
            .arg(statusCode)
            .arg(errorString.left(120)));
}

void ApplicationUI::onWakeHeartbeat()
{
    if (m_wakeStopRequested || m_wakePollReply) {
        return;
    }
    appendLog(QString::fromLatin1("push.wake_channel heartbeat poll"));
    beginWakePoll();
}

void ApplicationUI::onWakeReconnect()
{
    if (m_wakeStopRequested) {
        return;
    }
    appendLog(QString::fromLatin1("push.wake_channel reconnect firing backoff=%1")
            .arg(m_wakeCurrentBackoffSeconds));
    beginWakePoll();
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

QString ApplicationUI::runBackendVersionDiagnostic()
{
    ensureLogDir();
    const QString stamp = QDateTime::currentDateTimeUtc().toString(QString::fromLatin1("yyyy-MM-dd'T'HH:mm:ss'Z'"));

    QStringList packageReport;
    if (!packageFilesReady(&packageReport)) {
        appendLog(QString("backend version diagnostic requested at %1").arg(stamp));
        appendLog(packageReport.join(QString::fromLatin1("\n")));
        appendLog(QString::fromLatin1("backend version diagnostic result: FAIL_PACKAGE_INCOMPLETE"));
        return readTextFile(QString::fromLatin1(kLogPath));
    }

    m_backendVersionDiagnosticPending = true;
    if (m_backend && m_backend->state() != QProcess::NotRunning) {
        appendLog(QString("backend version diagnostic requested at %1").arg(stamp));
        appendLog(packageReport.join(QString::fromLatin1("\n")));
        requestBackendVersionFromActiveProcess();
        appendLog(QString::fromLatin1("backend version diagnostic path: active td_backend process"));
        return readTextFile(QString::fromLatin1(kLogPath));
    }

    startBackend();
    appendLog(QString("backend version diagnostic requested at %1").arg(stamp));
    appendLog(packageReport.join(QString::fromLatin1("\n")));
    appendLog(QString::fromLatin1("backend version diagnostic path: starting app td_backend process"));
    return readTextFile(QString::fromLatin1(kLogPath));
}

QString ApplicationUI::runTdlibWrapper() const
{
    resetTdlibWrapperLogs();

    QStringList report;
    report << "TGXBB10 tdlib_wrapper launcher";
    report << QString("launcher build: %1 %2").arg(QString::fromLatin1(__DATE__)).arg(QString::fromLatin1(__TIME__));
    report << QString("cwd: %1").arg(QDir::currentPath());
    report << QString("log: %1").arg(QString::fromLatin1(kTdlibWrapperLogPath));
    report << QString("export log: %1").arg(QString::fromLatin1(kTdlibWrapperExportLogPath));

    QString callerPath = QString::fromLatin1("app/native/gcc9-runtime/tdlib_wrapper");
    const QString tdlibDir = QString::fromLatin1("app/native/gcc9-runtime/tdlib-gcc9/lib");
    const QString tdlibPath = tdlibDir + QString::fromLatin1("/libtdjson.so.1.8.65");
    const QString tdlibShortPath = tdlibDir + QString::fromLatin1("/libtdjson.so");
    report << QString("tdlib_wrapper exists: %1").arg(QFile::exists(callerPath) ? "yes" : "no");
    report << QString("tdlib 1.8.65 exists: %1").arg(QFile::exists(tdlibPath) ? "yes" : "no");
    report << QString("tdlib short exists: %1").arg(QFile::exists(tdlibShortPath) ? "yes" : "no");
    appendTdlibWrapperLog(report.join(QString::fromLatin1("\n")));

    if (!QFile::exists(callerPath)) {
        appendTdlibWrapperLog(QString::fromLatin1("RESULT: FAIL_TDLIB_WRAPPER_MISSING"));
        return readTextFile(QString::fromLatin1(kTdlibWrapperLogPath));
    }
    if (!QFile::exists(tdlibPath)) {
        appendTdlibWrapperLog(QString::fromLatin1("RESULT: FAIL_TDLIB_GCC9_MISSING"));
        return readTextFile(QString::fromLatin1(kTdlibWrapperLogPath));
    }

    QStringList env = QProcess::systemEnvironment();
    const QString libraryPath = tdlibDir
            + QString::fromLatin1(":app/native/gcc9-runtime:app/native:app/native/lib:/usr/lib/qt4/lib");
    setEnvironmentValue(&env, QString::fromLatin1("LD_LIBRARY_PATH"), libraryPath);
    setEnvironmentValue(&env, QString::fromLatin1("OPENSSL_armcap"), QString::fromLatin1("0"));
    setEnvironmentValue(&env, QString::fromLatin1("TDLIB_WRAPPER_TDLIB_PATH"), tdlibPath);

    appendTdlibWrapperLog(QString("LD_LIBRARY_PATH: %1").arg(libraryPath));
    appendTdlibWrapperLog(QString("tdlib_wrapper launch begin: %1").arg(callerPath));

    QStringList args;
    args << QString::fromLatin1(kTdlibWrapperLogPath) << tdlibPath;

    QProcess caller;
    caller.setWorkingDirectory(QDir::currentPath());
    caller.setEnvironment(env);
    caller.setProcessChannelMode(QProcess::MergedChannels);
    caller.start(callerPath, args, QIODevice::ReadWrite);
    if (!caller.waitForStarted(5000)) {
        appendTdlibWrapperLog(QString("tdlib_wrapper start failed: %1").arg(caller.errorString()));
        appendTdlibWrapperLog(QString::fromLatin1("RESULT: FAIL_TDLIB_WRAPPER_START"));
        return readTextFile(QString::fromLatin1(kTdlibWrapperLogPath));
    }

    appendTdlibWrapperLog(QString::fromLatin1("tdlib_wrapper started"));
    if (!caller.waitForFinished(30000)) {
        appendTdlibWrapperLog(QString::fromLatin1("tdlib_wrapper timeout; kill"));
        caller.kill();
        caller.waitForFinished(3000);
        appendTdlibWrapperLog(QString::fromLatin1("RESULT: FAIL_TDLIB_WRAPPER_TIMEOUT"));
    }

    const QString output = QString::fromLocal8Bit(caller.readAll());
    QString callerError = caller.errorString();
    if (caller.exitStatus() == QProcess::NormalExit && caller.exitCode() == 0) {
        callerError = QString::fromLatin1("none");
    }
    appendTdlibWrapperLog(QString("tdlib_wrapper state=%1 exitCode=%2 exitStatus=%3 error=%4")
            .arg(processStateName(caller.state()))
            .arg(caller.exitCode())
            .arg(exitStatusName(caller.exitStatus()))
            .arg(callerError));
    appendTdlibWrapperLog(QString::fromLatin1("TDLIB_WRAPPER_OUTPUT_BEGIN"));
    appendTdlibWrapperLog(output.isEmpty() ? QString::fromLatin1("(empty)") : output);
    appendTdlibWrapperLog(QString::fromLatin1("TDLIB_WRAPPER_OUTPUT_END"));

    if (caller.exitStatus() == QProcess::NormalExit && caller.exitCode() == 0) {
        appendTdlibWrapperLog(QString::fromLatin1("RESULT: PASS_TDLIB_WRAPPER"));
    } else if (!readTextFile(QString::fromLatin1(kTdlibWrapperLogPath)).contains(QString::fromLatin1("RESULT:"))) {
        appendTdlibWrapperLog(QString::fromLatin1("RESULT: FAIL_TDLIB_WRAPPER"));
    }

    return readTextFile(QString::fromLatin1(kTdlibWrapperLogPath));
}

QString ApplicationUI::runTdlibSmokeTest() const
{
    resetLogs();

    QStringList report;
    report << "TGXBB10 TDLib backend smoke test";
    report << QString("launcher build: %1 %2").arg(QString::fromLatin1(__DATE__)).arg(QString::fromLatin1(__TIME__));
    report << QString("cwd: %1").arg(QDir::currentPath());
    report << QString("log: %1").arg(QString::fromLatin1(kLogPath));
    report << QString("export log: %1").arg(QString::fromLatin1(kExportLogPath));
    report << QString("backend events: %1").arg(QString::fromLatin1(kBackendEventsPath));
    appendLog(report.join("\n"));

    const QString backendPath = backendProgramPath();
    const QString backendName = backendProgramName(backendPath);
    const QString tdlibPath = QString::fromLatin1("app/native/libtdjson.so.1.8.61");
    const QString zlibPath = QString::fromLatin1("app/native/libz.so.2");
    report << QString("backend program: %1").arg(backendPath);
    report << QString("backend exists: %1").arg(QFile::exists(backendPath) ? "yes" : "no");
    report << QString("tdlib exists: %1").arg(QFile::exists(tdlibPath) ? "yes" : "no");
    report << QString("zlib exists: %1").arg(QFile::exists(zlibPath) ? "yes" : "no");
    appendLog(QString("backend exists: %1").arg(QFile::exists(backendPath) ? "yes" : "no"));
    appendLog(QString("tdlib exists: %1").arg(QFile::exists(tdlibPath) ? "yes" : "no"));
    appendLog(QString("zlib exists: %1").arg(QFile::exists(zlibPath) ? "yes" : "no"));

    if (!QFile::exists(backendPath)) {
        appendLog("RESULT: FAIL_NO_BACKEND");
        return readTextFile(QString::fromLatin1(kLogPath));
    }

    const QString smokeDataDir = QString::fromLatin1(kLogDir);
    const QString dbDir = smokeDataDir + QString::fromLatin1("/tdlib-db");
    const QString filesDir = smokeDataDir + QString::fromLatin1("/tdlib-files");
    ensureSmokeDataDir(dbDir);
    ensureSmokeDataDir(filesDir);

    QStringList env = QProcess::systemEnvironment();
    setEnvironmentValue(&env, QString::fromLatin1("LD_LIBRARY_PATH"), backendLibraryPath());
    setEnvironmentValue(&env, QString::fromLatin1("OPENSSL_armcap"), QString::fromLatin1("0"));
    setEnvironmentValue(&env, QString::fromLatin1("TD_BACKEND_MODE"), QString::fromLatin1("direct"));
    setEnvironmentValue(&env, QString::fromLatin1("TD_RAISE_RLIMIT"), QString::fromLatin1("0"));
    setEnvironmentValue(&env, QString::fromLatin1("TG_API_ID"), QString::fromLatin1("1"));
    setEnvironmentValue(&env, QString::fromLatin1("TG_API_HASH"), QString::fromLatin1("0123456789abcdef0123456789abcdef"));
    setEnvironmentValue(&env, QString::fromLatin1("TD_AUTO_SET_PARAMS"), QString::fromLatin1("1"));
    setEnvironmentValue(&env, QString::fromLatin1("TD_USE_FILE_DATABASE"), QString::fromLatin1("1"));
    setEnvironmentValue(&env, QString::fromLatin1("TD_USE_CHAT_INFO_DATABASE"), QString::fromLatin1("1"));
    setEnvironmentValue(&env, QString::fromLatin1("TD_USE_MESSAGE_DATABASE"), QString::fromLatin1("1"));
    setEnvironmentValue(&env, QString::fromLatin1("TD_USE_SECRET_CHATS"), QString::fromLatin1("0"));
    setEnvironmentValue(&env, QString::fromLatin1("TDLIB_DB_DIR"), dbDir);
    setEnvironmentValue(&env, QString::fromLatin1("TDLIB_FILES_DIR"), filesDir);
    setEnvironmentValue(&env, QString::fromLatin1("TDLIB_LOG_FILE"), QString::fromLatin1(kTdlibLogPath));
    setEnvironmentValue(&env, QString::fromLatin1("TDLIB_LOG_MIRROR_FILE"), QString::fromLatin1(kTdlibMirrorLogPath));
    setEnvironmentValue(&env, QString::fromLatin1("TDLIB_LOG_VERBOSITY"), QString::fromLatin1("2"));
    setEnvironmentValue(&env, QString::fromLatin1("BACKEND_LOG_STDERR"), QString::fromLatin1("1"));
    setEnvironmentValue(&env, QString::fromLatin1("BACKEND_EVENTS_FILE"), QString::fromLatin1(kBackendEventsPath));

    appendLog(QString("db dir: %1").arg(dbDir));
    appendLog(QString("files dir: %1").arg(filesDir));
    appendLog("backend launch begin");

    QProcess backend;
    backend.setWorkingDirectory(QDir::currentPath());
    backend.setEnvironment(env);
    backend.setProcessChannelMode(QProcess::MergedChannels);
    backend.start(backendPath, backendProgramArguments(backendPath), QIODevice::ReadWrite);
    if (!backend.waitForStarted(5000)) {
        const QString line = QString("%1 start failed: %2").arg(backendName, backend.errorString());
        appendLog(line);
        appendLog("RESULT: FAIL_BACKEND_START");
        return readTextFile(QString::fromLatin1(kLogPath));
    }

    appendLog(QString("%1 started").arg(backendName));
    backend.write("ping\n");
    backend.write("state\n");
    backend.write("params\n");
    backend.write("state\n");
    backend.write("version\n");
    if (!backend.waitForBytesWritten(3000)) {
        appendLog(QString("td_backend write warning: %1").arg(backend.errorString()));
    } else {
        appendLog(QString::fromLatin1("backend version diagnostic command sent: version"));
    }

    QByteArray output;
    QTime timer;
    timer.start();
    bool sawDecisionSignal = false;
    bool sawBackendReady = false;
    bool sawAuthSignal = false;
    int backendReadyAt = -1;
    while (timer.elapsed() < 15000) {
        if (backend.waitForReadyRead(250)) {
            output += backend.readAll();
            const QString text = QString::fromLocal8Bit(output);

            if (text.contains(QString::fromLatin1("BACKEND_READY"))
                    || text.contains(QString::fromLatin1("\"backend_ready\""))) {
                sawDecisionSignal = true;
                sawBackendReady = true;
                if (backendReadyAt < 0) {
                    backendReadyAt = timer.elapsed();
                }
            }

            if (text.contains(QString::fromLatin1("NEED "))
                    || text.contains(QString::fromLatin1("AUTH_STATE"))
                    || text.contains(QString::fromLatin1("\"auth_state\""))) {
                sawDecisionSignal = true;
                sawAuthSignal = true;
            }

            if (text.contains(QString::fromLatin1("FATAL "))
                    || text.contains(QString::fromLatin1("TD_ERROR"))
                    || text.contains(QString::fromLatin1("DB_LOCK busy"))) {
                sawDecisionSignal = true;
                break;
            }

            if (sawBackendReady && sawAuthSignal && backendReadyAt >= 0
                    && timer.elapsed() - backendReadyAt > 1500) {
                break;
            }

            if (sawBackendReady && backendReadyAt >= 0
                    && timer.elapsed() - backendReadyAt > 4000) {
                break;
            }
        }
        if (backend.state() == QProcess::NotRunning) {
            break;
        }
    }

    output += backend.readAll();
    appendLog(QString("td_backend decision signal: %1").arg(sawDecisionSignal ? "yes" : "no"));
    appendLog(QString("td_backend ready signal: %1").arg(sawBackendReady ? "yes" : "no"));
    appendLog(QString("td_backend auth signal: %1").arg(sawAuthSignal ? "yes" : "no"));

    if (backend.state() != QProcess::NotRunning) {
        backend.write("quit\n");
        backend.waitForBytesWritten(1000);
        if (!backend.waitForFinished(3000)) {
            appendLog("td_backend did not exit after quit; terminate");
            backend.terminate();
            if (!backend.waitForFinished(2000)) {
                appendLog("td_backend did not terminate; kill");
                backend.kill();
                backend.waitForFinished(2000);
            }
        }
    }

    output += backend.readAll();
    const QString backendText = QString::fromLocal8Bit(output);
    const QString eventsText = readTextFile(QString::fromLatin1(kBackendEventsPath));
    QString backendError = backend.errorString();
    if (backend.exitStatus() == QProcess::NormalExit && backend.exitCode() == 0) {
        backendError = QString::fromLatin1("none");
    }
    appendLog(QString("td_backend state=%1 exitCode=%2 exitStatus=%3 error=%4")
            .arg(processStateName(backend.state()))
            .arg(backend.exitCode())
            .arg(exitStatusName(backend.exitStatus()))
            .arg(backendError));
    appendLog("BACKEND_OUTPUT_BEGIN");
    appendLog(backendText.isEmpty() ? QString::fromLatin1("(empty)") : backendText);
    appendLog("BACKEND_OUTPUT_END");
    appendLog("BACKEND_EVENTS_BEGIN");
    appendLog(eventsText.isEmpty() ? QString::fromLatin1("(empty)") : eventsText);
    appendLog("BACKEND_EVENTS_END");

    const QString combined = backendText + QString::fromLatin1("\n") + eventsText;
    appendLog(QString("backend version diagnostic result: %1").arg(backendVersionDiagnosticSummary(combined)));
    QString result = QString::fromLatin1("FAIL_BACKEND_NO_READY");
    if (combined.contains(QString::fromLatin1("BACKEND_READY"))
            || combined.contains(QString::fromLatin1("\"backend_ready\""))) {
        result = QString::fromLatin1("PASS_BACKEND_READY");
    } else if (combined.contains(QString::fromLatin1("FATAL failed to load TDLib"))) {
        result = QString::fromLatin1("FAIL_TDLIB_DLOPEN");
    } else if (combined.contains(QString::fromLatin1("FATAL missing TG_API_ID/TG_API_HASH"))) {
        result = QString::fromLatin1("FAIL_MISSING_API_ENV");
    } else if (combined.contains(QString::fromLatin1("FATAL tdlib db locked"))
            || combined.contains(QString::fromLatin1("DB_LOCK busy"))
            || combined.contains(QString::fromLatin1("Can't lock file"))
            || combined.contains(QString::fromLatin1("params_lock_retry"))) {
        result = QString::fromLatin1("FAIL_TDLIB_DB_LOCKED");
    } else if (backend.exitStatus() == QProcess::CrashExit) {
        result = QString::fromLatin1("FAIL_BACKEND_CRASH");
    } else if (!combined.isEmpty()) {
        result = QString::fromLatin1("FAIL_BACKEND_OUTPUT_UNRECOGNIZED");
    }

    appendLog(QString("RESULT: %1").arg(result));
    return readTextFile(QString::fromLatin1(kLogPath));
}

QString ApplicationUI::submitAuthCode(const QString &code)
{
    stopBackendForAuthAction(QString::fromLatin1("submit_code"));
    resetLogs();

    QString cleanCode = code.trimmed();
    cleanCode.remove(' ');
    cleanCode.remove('-');

    appendLog("TGXBB10 Telegram auth code submit");
    appendLog(QString("launcher build: %1 %2").arg(QString::fromLatin1(__DATE__)).arg(QString::fromLatin1(__TIME__)));
    appendLog(QString("cwd: %1").arg(QDir::currentPath()));
    appendLog(QString("code length: %1").arg(cleanCode.length()));

    if (cleanCode.isEmpty()) {
        appendLog("RESULT: FAIL_CODE_EMPTY");
        return QString::fromLatin1("FAIL_CODE_EMPTY");
    }

    const QString backendPath = backendProgramPath();
    const QString backendName = backendProgramName(backendPath);
    const QString tdlibPath = QString::fromLatin1("app/native/libtdjson.so.1.8.61");
    const QString zlibPath = QString::fromLatin1("app/native/libz.so.2");
    appendLog(QString("backend program: %1").arg(backendPath));
    appendLog(QString("backend exists: %1").arg(QFile::exists(backendPath) ? "yes" : "no"));
    appendLog(QString("tdlib exists: %1").arg(QFile::exists(tdlibPath) ? "yes" : "no"));
    appendLog(QString("zlib exists: %1").arg(QFile::exists(zlibPath) ? "yes" : "no"));

    if (!QFile::exists(backendPath) || !QFile::exists(tdlibPath) || !QFile::exists(zlibPath)) {
        appendLog("RESULT: FAIL_PACKAGE_INCOMPLETE");
        return QString::fromLatin1("FAIL_PACKAGE_INCOMPLETE");
    }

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
        return QString::fromLatin1("FAIL_API_CONFIG_WRITE");
    }
    appendLog(QString("api env keys loaded: %1").arg(loadedKeys.isEmpty() ? QString::fromLatin1("(none)") : loadedKeys.join(QString::fromLatin1(","))));

    if (environmentValue(env, QString::fromLatin1("TG_API_ID")).isEmpty()
            || environmentValue(env, QString::fromLatin1("TG_API_HASH")).isEmpty()) {
        appendLog(QString("missing TG_API_ID/TG_API_HASH. expected env file: %1").arg(QString::fromLatin1(kTgxApiEnvPath)));
        appendLog("RESULT: FAIL_API_CONFIG_MISSING");
        return QString::fromLatin1("FAIL_API_CONFIG_MISSING");
    }

    appendLog("backend launch begin");
    QProcess backend;
    backend.setWorkingDirectory(QDir::currentPath());
    backend.setEnvironment(env);
    backend.setProcessChannelMode(QProcess::MergedChannels);
    backend.start(backendPath, backendProgramArguments(backendPath), QIODevice::ReadWrite);
    if (!backend.waitForStarted(5000)) {
        appendLog(QString("%1 start failed: %2").arg(backendName, backend.errorString()));
        appendLog("RESULT: FAIL_BACKEND_START");
        return QString::fromLatin1("FAIL_BACKEND_START");
    }

    QByteArray output;
    QTime timer;
    timer.start();
    bool sawBackendReady = false;
    bool sawNeedCode = false;
    bool sawFailure = false;

    appendLog(QString("%1 started").arg(backendName));
    backend.write("state\n");
    backend.write("params\n");
    backend.write("state\n");
    backend.waitForBytesWritten(3000);

    while (timer.elapsed() < 15000) {
        if (backend.waitForReadyRead(250)) {
            output += backend.readAll();
            const QString text = QString::fromLocal8Bit(output);
            if (text.contains(QString::fromLatin1("BACKEND_READY"))
                    || text.contains(QString::fromLatin1("\"backend_ready\""))) {
                sawBackendReady = true;
            }
            if (text.contains(QString::fromLatin1("NEED code"))
                    || text.contains(QString::fromLatin1("authorizationStateWaitCode"))
                    || text.contains(QString::fromLatin1("WaitCode"))) {
                sawNeedCode = true;
                break;
            }
            if (text.contains(QString::fromLatin1("FATAL "))
                    || text.contains(QString::fromLatin1("DB_LOCK busy"))) {
                sawFailure = true;
                break;
            }
            if (sawBackendReady && timer.elapsed() > 5000) {
                break;
            }
        }
        if (backend.state() == QProcess::NotRunning) {
            sawFailure = true;
            break;
        }
    }

    appendLog(QString("backend ready before code: %1").arg(sawBackendReady ? "yes" : "no"));
    appendLog(QString("backend need code before send: %1").arg(sawNeedCode ? "yes" : "no"));

    if (!sawFailure && backend.state() != QProcess::NotRunning) {
        const QString command = QString::fromLatin1("code ") + cleanCode + QString::fromLatin1("\n");
        appendLog("send command: code <redacted>");
        backend.write(command.toLocal8Bit());
        if (!backend.waitForBytesWritten(3000)) {
            appendLog(QString("code command write warning: %1").arg(backend.errorString()));
        }
    }

    bool sawOkCode = false;
    bool sawAuthReady = false;
    bool sawNeedPassword = false;
    timer.restart();
    while (!sawFailure && timer.elapsed() < 60000) {
        if (backend.waitForReadyRead(500)) {
            output += backend.readAll();
            const QString text = QString::fromLocal8Bit(output);
            if (text.contains(QString::fromLatin1("OK code"))
                    || text.contains(QString::fromLatin1("SEND checkAuthenticationCode"))
                    || text.contains(QString::fromLatin1("TD_OK checkCode"))) {
                sawOkCode = true;
            }
            if (text.contains(QString::fromLatin1("authorizationStateReady"))
                    || text.contains(QString::fromLatin1("\"state\":\"Ready\""))
                    || text.contains(QString::fromLatin1("AUTH_STATE Ready"))) {
                sawAuthReady = true;
                break;
            }
            if (text.contains(QString::fromLatin1("NEED password"))
                    || text.contains(QString::fromLatin1("authorizationStateWaitPassword"))
                    || text.contains(QString::fromLatin1("WaitPassword"))) {
                sawNeedPassword = true;
                break;
            }
            if (text.contains(QString::fromLatin1("FATAL "))
                    || text.contains(QString::fromLatin1("TD_ERROR"))
                    || text.contains(QString::fromLatin1("\"type\":\"td_error\""))) {
                sawFailure = true;
                break;
            }
        }
        if (backend.state() == QProcess::NotRunning) {
            sawFailure = true;
            break;
        }
    }

    output += backend.readAll();
    if (backend.state() != QProcess::NotRunning) {
        backend.write("quit\n");
        backend.waitForBytesWritten(1000);
        if (!backend.waitForFinished(3000)) {
            backend.terminate();
            if (!backend.waitForFinished(2000)) {
                backend.kill();
                backend.waitForFinished(2000);
            }
        }
    }

    output += backend.readAll();
    const QString backendText = QString::fromLocal8Bit(output);
    const QString eventsText = readTextFile(QString::fromLatin1(kBackendEventsPath));
    const QString combined = backendText + QString::fromLatin1("\n") + eventsText;

    if (combined.contains(QString::fromLatin1("OK code"))
            || combined.contains(QString::fromLatin1("SEND checkAuthenticationCode"))
            || combined.contains(QString::fromLatin1("TD_OK checkCode"))) {
        sawOkCode = true;
    }
    if (combined.contains(QString::fromLatin1("authorizationStateReady"))
            || combined.contains(QString::fromLatin1("\"state\":\"Ready\""))
            || combined.contains(QString::fromLatin1("AUTH_STATE Ready"))) {
        sawAuthReady = true;
    }
    if (combined.contains(QString::fromLatin1("NEED password"))
            || combined.contains(QString::fromLatin1("authorizationStateWaitPassword"))
            || combined.contains(QString::fromLatin1("WaitPassword"))) {
        sawNeedPassword = true;
    }

    appendLog(QString("code command accepted: %1").arg(sawOkCode ? "yes" : "no"));
    appendLog(QString("auth ready signal: %1").arg(sawAuthReady ? "yes" : "no"));
    appendLog(QString("need password signal: %1").arg(sawNeedPassword ? "yes" : "no"));
    appendLog(QString("td_backend exitCode=%1 exitStatus=%2")
            .arg(backend.exitCode())
            .arg(exitStatusName(backend.exitStatus())));
    appendLog("BACKEND_OUTPUT_BEGIN");
    appendLog(backendText.isEmpty() ? QString::fromLatin1("(empty)") : backendText);
    appendLog("BACKEND_OUTPUT_END");
    appendLog("BACKEND_EVENTS_BEGIN");
    appendLog(eventsText.isEmpty() ? QString::fromLatin1("(empty)") : eventsText);
    appendLog("BACKEND_EVENTS_END");

    QString result = QString::fromLatin1("FAIL_CODE_SUBMIT");
    if (sawAuthReady) {
        result = QString::fromLatin1("AUTH_READY");
    } else if (sawNeedPassword) {
        result = QString::fromLatin1("NEED_PASSWORD");
    } else if (combined.contains(QString::fromLatin1("PHONE_CODE_INVALID"))
            || combined.contains(QString::fromLatin1("CODE_INVALID"))
            || combined.contains(QString::fromLatin1("TD_ERROR checkCode"))) {
        result = QString::fromLatin1("FAIL_CODE_INVALID");
    } else if (combined.contains(QString::fromLatin1("PHONE_CODE_EXPIRED"))
            || combined.contains(QString::fromLatin1("CODE_EXPIRED"))) {
        result = QString::fromLatin1("FAIL_CODE_EXPIRED");
    } else if (combined.contains(QString::fromLatin1("FATAL missing TG_API_ID/TG_API_HASH"))) {
        result = QString::fromLatin1("FAIL_API_CONFIG_MISSING");
    } else if (combined.contains(QString::fromLatin1("DB_LOCK busy"))
            || combined.contains(QString::fromLatin1("FATAL tdlib db locked"))
            || combined.contains(QString::fromLatin1("Can't lock file"))
            || combined.contains(QString::fromLatin1("params_lock_retry"))) {
        result = QString::fromLatin1("FAIL_TDLIB_DB_LOCKED");
    } else if (combined.contains(QString::fromLatin1("TD_ERROR"))
            || combined.contains(QString::fromLatin1("\"type\":\"td_error\""))) {
        result = QString::fromLatin1("FAIL_TD_ERROR");
    } else if (sawOkCode) {
        result = QString::fromLatin1("CODE_SENT_NO_AUTH_SIGNAL");
    }

    appendLog(QString("RESULT: %1").arg(result));
    return result;
}

QString ApplicationUI::resetLoginData() const
{
    resetLogs();

    appendLog("TGXBB10 reset login data");
    appendLog(QString("launcher build: %1 %2").arg(QString::fromLatin1(__DATE__)).arg(QString::fromLatin1(__TIME__)));
    appendLog(QString("cwd: %1").arg(QDir::currentPath()));

    const QString dbDir = QString::fromLatin1(kLogDir) + QString::fromLatin1("/tdlib-db");
    const QString filesDir = QString::fromLatin1(kLogDir) + QString::fromLatin1("/tdlib-files");
    const bool dbRemoved = removePathRecursively(dbDir);
    const bool filesRemoved = removePathRecursively(filesDir);
    appendLog(QString("remove db dir: %1").arg(dbRemoved ? "ok" : "fail"));
    appendLog(QString("remove files dir: %1").arg(filesRemoved ? "ok" : "fail"));

    QDir().mkpath(dbDir);
    QDir().mkpath(filesDir);
    appendLog(QString("api config kept: %1 exists=%2")
            .arg(QString::fromLatin1(kTgxApiEnvPath))
            .arg(QFile::exists(QString::fromLatin1(kTgxApiEnvPath)) ? "yes" : "no"));

    const QString result = (dbRemoved && filesRemoved)
            ? QString::fromLatin1("LOGIN_DATA_RESET")
            : QString::fromLatin1("FAIL_RESET_LOGIN_DATA");
    appendLog(QString("RESULT: %1").arg(result));
    return result;
}

QString ApplicationUI::resendAuthCode() const
{
    resetLogs();

    appendLog("TGXBB10 Telegram auth code resend");
    appendLog(QString("launcher build: %1 %2").arg(QString::fromLatin1(__DATE__)).arg(QString::fromLatin1(__TIME__)));
    appendLog(QString("cwd: %1").arg(QDir::currentPath()));

    const QString backendPath = backendProgramPath();
    const QString backendName = backendProgramName(backendPath);
    const QString tdlibPath = QString::fromLatin1("app/native/libtdjson.so.1.8.61");
    const QString zlibPath = QString::fromLatin1("app/native/libz.so.2");
    appendLog(QString("backend program: %1").arg(backendPath));
    appendLog(QString("backend exists: %1").arg(QFile::exists(backendPath) ? "yes" : "no"));
    appendLog(QString("tdlib exists: %1").arg(QFile::exists(tdlibPath) ? "yes" : "no"));
    appendLog(QString("zlib exists: %1").arg(QFile::exists(zlibPath) ? "yes" : "no"));

    if (!QFile::exists(backendPath) || !QFile::exists(tdlibPath) || !QFile::exists(zlibPath)) {
        appendLog("RESULT: FAIL_PACKAGE_INCOMPLETE");
        return QString::fromLatin1("FAIL_PACKAGE_INCOMPLETE");
    }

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
        return QString::fromLatin1("FAIL_API_CONFIG_WRITE");
    }
    appendLog(QString("api env keys loaded: %1").arg(loadedKeys.isEmpty() ? QString::fromLatin1("(none)") : loadedKeys.join(QString::fromLatin1(","))));

    appendLog("backend launch begin");
    QProcess backend;
    backend.setWorkingDirectory(QDir::currentPath());
    backend.setEnvironment(env);
    backend.setProcessChannelMode(QProcess::MergedChannels);
    backend.start(backendPath, backendProgramArguments(backendPath), QIODevice::ReadWrite);
    if (!backend.waitForStarted(5000)) {
        appendLog(QString("%1 start failed: %2").arg(backendName, backend.errorString()));
        appendLog("RESULT: FAIL_BACKEND_START");
        return QString::fromLatin1("FAIL_BACKEND_START");
    }

    QByteArray output;
    QTime timer;
    timer.start();
    bool sawBackendReady = false;
    bool sawNeedCode = false;
    bool sawAuthReady = false;
    bool sawFailure = false;

    appendLog(QString("%1 started").arg(backendName));
    backend.write("state\n");
    backend.write("params\n");
    backend.write("state\n");
    backend.waitForBytesWritten(3000);

    while (timer.elapsed() < 15000) {
        if (backend.waitForReadyRead(250)) {
            output += backend.readAll();
            const QString text = QString::fromLocal8Bit(output);
            if (text.contains(QString::fromLatin1("BACKEND_READY"))
                    || text.contains(QString::fromLatin1("\"backend_ready\""))) {
                sawBackendReady = true;
            }
            if (text.contains(QString::fromLatin1("NEED code"))
                    || text.contains(QString::fromLatin1("authorizationStateWaitCode"))
                    || text.contains(QString::fromLatin1("WaitCode"))) {
                sawNeedCode = true;
                break;
            }
            if (text.contains(QString::fromLatin1("authorizationStateReady"))
                    || text.contains(QString::fromLatin1("\"state\":\"Ready\""))
                    || text.contains(QString::fromLatin1("AUTH_STATE Ready"))) {
                sawAuthReady = true;
                break;
            }
            if (text.contains(QString::fromLatin1("FATAL "))
                    || text.contains(QString::fromLatin1("TD_ERROR"))
                    || text.contains(QString::fromLatin1("DB_LOCK busy"))) {
                sawFailure = true;
                break;
            }
            if (sawBackendReady && timer.elapsed() > 5000) {
                break;
            }
        }
        if (backend.state() == QProcess::NotRunning) {
            sawFailure = true;
            break;
        }
    }

    appendLog(QString("backend ready before resend: %1").arg(sawBackendReady ? "yes" : "no"));
    appendLog(QString("backend need code before resend: %1").arg(sawNeedCode ? "yes" : "no"));
    appendLog(QString("auth ready before resend: %1").arg(sawAuthReady ? "yes" : "no"));

    if (!sawFailure && !sawAuthReady && backend.state() != QProcess::NotRunning) {
        appendLog("send command: resend");
        backend.write("resend\n");
        if (!backend.waitForBytesWritten(3000)) {
            appendLog(QString("resend command write warning: %1").arg(backend.errorString()));
        }
    }

    bool sawOkResend = false;
    timer.restart();
    while (!sawFailure && !sawAuthReady && timer.elapsed() < 60000) {
        if (backend.waitForReadyRead(500)) {
            output += backend.readAll();
            const QString text = QString::fromLocal8Bit(output);
            if (text.contains(QString::fromLatin1("OK resend"))
                    || text.contains(QString::fromLatin1("SEND resendAuthenticationCode"))
                    || text.contains(QString::fromLatin1("TD_OK resend"))) {
                sawOkResend = true;
            }
            if (text.contains(QString::fromLatin1("NEED code"))
                    || text.contains(QString::fromLatin1("CODE_INFO"))
                    || text.contains(QString::fromLatin1("code_info"))) {
                break;
            }
            if (text.contains(QString::fromLatin1("authorizationStateReady"))
                    || text.contains(QString::fromLatin1("\"state\":\"Ready\""))
                    || text.contains(QString::fromLatin1("AUTH_STATE Ready"))) {
                sawAuthReady = true;
                break;
            }
            if (text.contains(QString::fromLatin1("FATAL "))
                    || text.contains(QString::fromLatin1("TD_ERROR"))
                    || text.contains(QString::fromLatin1("\"type\":\"td_error\""))) {
                sawFailure = true;
                break;
            }
        }
        if (backend.state() == QProcess::NotRunning) {
            sawFailure = true;
            break;
        }
    }

    output += backend.readAll();
    if (backend.state() != QProcess::NotRunning) {
        backend.write("quit\n");
        backend.waitForBytesWritten(1000);
        if (!backend.waitForFinished(3000)) {
            backend.terminate();
            if (!backend.waitForFinished(2000)) {
                backend.kill();
                backend.waitForFinished(2000);
            }
        }
    }

    output += backend.readAll();
    const QString backendText = QString::fromLocal8Bit(output);
    const QString eventsText = readTextFile(QString::fromLatin1(kBackendEventsPath));
    const QString combined = backendText + QString::fromLatin1("\n") + eventsText;

    if (combined.contains(QString::fromLatin1("OK resend"))
            || combined.contains(QString::fromLatin1("SEND resendAuthenticationCode"))
            || combined.contains(QString::fromLatin1("TD_OK resend"))) {
        sawOkResend = true;
    }
    if (combined.contains(QString::fromLatin1("authorizationStateReady"))
            || combined.contains(QString::fromLatin1("\"state\":\"Ready\""))
            || combined.contains(QString::fromLatin1("AUTH_STATE Ready"))) {
        sawAuthReady = true;
    }

    appendLog(QString("resend command accepted: %1").arg(sawOkResend ? "yes" : "no"));
    appendLog(QString("auth ready signal: %1").arg(sawAuthReady ? "yes" : "no"));
    appendLog(QString("td_backend exitCode=%1 exitStatus=%2")
            .arg(backend.exitCode())
            .arg(exitStatusName(backend.exitStatus())));
    appendLog("BACKEND_OUTPUT_BEGIN");
    appendLog(backendText.isEmpty() ? QString::fromLatin1("(empty)") : backendText);
    appendLog("BACKEND_OUTPUT_END");
    appendLog("BACKEND_EVENTS_BEGIN");
    appendLog(eventsText.isEmpty() ? QString::fromLatin1("(empty)") : eventsText);
    appendLog("BACKEND_EVENTS_END");

    QString result = QString::fromLatin1("FAIL_RESEND_REQUEST");
    if (sawAuthReady) {
        result = QString::fromLatin1("ALREADY_AUTHORIZED");
    } else if (combined.contains(QString::fromLatin1("Authentication code can't be resend"))
            || combined.contains(QString::fromLatin1("RESEND_CODE_UNAVAILABLE"))
            || combined.contains(QString::fromLatin1("PHONE_CODE_EXPIRED"))) {
        result = QString::fromLatin1("FAIL_RESEND_UNAVAILABLE");
    } else if (combined.contains(QString::fromLatin1("DB_LOCK busy"))
            || combined.contains(QString::fromLatin1("FATAL tdlib db locked"))
            || combined.contains(QString::fromLatin1("Can't lock file"))
            || combined.contains(QString::fromLatin1("params_lock_retry"))) {
        result = QString::fromLatin1("FAIL_TDLIB_DB_LOCKED");
    } else if (combined.contains(QString::fromLatin1("TD_ERROR"))
            || combined.contains(QString::fromLatin1("\"type\":\"td_error\""))) {
        result = QString::fromLatin1("FAIL_TD_ERROR");
    } else if (sawOkResend
            || combined.contains(QString::fromLatin1("\"delivery\":\""))
            || combined.contains(QString::fromLatin1("CODE_INFO type="))) {
        result = codeRequestResult(QString::fromLatin1("RESEND_REQUESTED"), combined);
    }

    appendLog(QString("RESULT: %1").arg(result));
    return result;
}

QString ApplicationUI::requestSmsCode(const QString &phoneNumber) const
{
    return requestSmsCodeWithApi(phoneNumber, QString(), QString());
}

void ApplicationUI::requestSmsCodeAsync(const QString &phoneNumber)
{
    if (m_smsCodeRequestRunning) {
        m_smsCodeRequestResult = QString::fromLatin1("FAIL_SMS_BUSY");
        emit smsCodeRequestResultChanged();
        return;
    }

    stopBackendForAuthAction(QString::fromLatin1("request_phone_code"));

    m_smsCodeRequestRunning = true;
    m_smsCodeRequestResult.clear();
    emit smsCodeRequestResultChanged();

    SmsCodeRequestThread *worker = new SmsCodeRequestThread(this, phoneNumber);
    connect(worker, SIGNAL(finished()), this, SLOT(onSmsCodeRequestThreadFinished()));
    worker->start();
}

void ApplicationUI::resendAuthCodeAsync()
{
    if (m_smsCodeRequestRunning) {
        m_smsCodeRequestResult = QString::fromLatin1("FAIL_SMS_BUSY");
        emit smsCodeRequestResultChanged();
        return;
    }

    stopBackendForAuthAction(QString::fromLatin1("resend_auth_code"));

    m_smsCodeRequestRunning = true;
    m_smsCodeRequestResult.clear();
    emit smsCodeRequestResultChanged();

    ResendAuthCodeThread *worker = new ResendAuthCodeThread(this);
    connect(worker, SIGNAL(finished()), this, SLOT(onResendAuthCodeThreadFinished()));
    worker->start();
}

void ApplicationUI::onSmsCodeRequestThreadFinished()
{
    SmsCodeRequestThread *worker = static_cast<SmsCodeRequestThread *>(sender());
    const QString result = worker ? worker->result() : QString::fromLatin1("FAIL_SMS_REQUEST");
    m_smsCodeRequestRunning = false;
    m_smsCodeRequestResult = result;
    emit smsCodeRequestResultChanged();
    if (worker) {
        worker->deleteLater();
    }
}

void ApplicationUI::onResendAuthCodeThreadFinished()
{
    ResendAuthCodeThread *worker = static_cast<ResendAuthCodeThread *>(sender());
    const QString result = worker ? worker->result() : QString::fromLatin1("FAIL_RESEND_REQUEST");
    m_smsCodeRequestRunning = false;
    m_smsCodeRequestResult = result;
    emit smsCodeRequestResultChanged();
    if (worker) {
        worker->deleteLater();
    }
}

QString ApplicationUI::requestSmsCodeWithApi(const QString &phoneNumber, const QString &apiId, const QString &apiHash) const
{
    resetLogs();

    const QString cleanApiId = apiId.trimmed();
    const QString cleanApiHash = apiHash.trimmed();
    if (!cleanApiId.isEmpty() || !cleanApiHash.isEmpty()) {
        appendLog("api config input: yes");
        if (!isDecimalNumber(cleanApiId)) {
            appendLog("api id format warning: API ID must be decimal digits");
            appendLog("RESULT: FAIL_API_ID_FORMAT");
            return QString::fromLatin1("FAIL_API_ID_FORMAT");
        }
        if (!isApiHashValue(cleanApiHash)) {
            appendLog("api hash format warning: API HASH must be 32 hex characters");
            appendLog("RESULT: FAIL_API_HASH_FORMAT");
            return QString::fromLatin1("FAIL_API_HASH_FORMAT");
        }

        QString error;
        if (!writeApiEnvFile(cleanApiId, cleanApiHash, &error)) {
            appendLog(QString("api config write failed: %1").arg(error));
            appendLog("RESULT: FAIL_API_CONFIG_WRITE");
            return QString::fromLatin1("FAIL_API_CONFIG_WRITE");
        }
        appendLog(QString("api config saved: %1 id_len=%2 hash_len=%3")
                .arg(QString::fromLatin1(kTgxApiEnvPath))
                .arg(cleanApiId.length())
                .arg(cleanApiHash.length()));
    } else {
        appendLog("api config input: no");
    }

    QString phone = normalizePhoneNumber(phoneNumber);
    appendLog("TGXBB10 Telegram SMS auth request");
    appendLog(QString("launcher build: %1 %2").arg(QString::fromLatin1(__DATE__)).arg(QString::fromLatin1(__TIME__)));
    appendLog(QString("cwd: %1").arg(QDir::currentPath()));
    appendLog(QString("phone normalized: %1").arg(phone.isEmpty() ? QString::fromLatin1("(empty)") : phone));

    if (phone.isEmpty()) {
        appendLog("RESULT: FAIL_PHONE_EMPTY");
        return QString::fromLatin1("FAIL_PHONE_EMPTY");
    }

    if (!phone.startsWith(QString::fromLatin1("+"))) {
        appendLog("phone format warning: use international format, for example +821012345678");
        appendLog("RESULT: FAIL_PHONE_FORMAT");
        return QString::fromLatin1("FAIL_PHONE_FORMAT");
    }

    const QString backendPath = backendProgramPath();
    const QString backendName = backendProgramName(backendPath);
    const QString tdlibPath = QString::fromLatin1("app/native/libtdjson.so.1.8.61");
    const QString zlibPath = QString::fromLatin1("app/native/libz.so.2");
    appendLog(QString("backend program: %1").arg(backendPath));
    appendLog(QString("backend exists: %1").arg(QFile::exists(backendPath) ? "yes" : "no"));
    appendLog(QString("tdlib exists: %1").arg(QFile::exists(tdlibPath) ? "yes" : "no"));
    appendLog(QString("zlib exists: %1").arg(QFile::exists(zlibPath) ? "yes" : "no"));

    if (!QFile::exists(backendPath) || !QFile::exists(tdlibPath) || !QFile::exists(zlibPath)) {
        appendLog("RESULT: FAIL_PACKAGE_INCOMPLETE");
        return QString::fromLatin1("FAIL_PACKAGE_INCOMPLETE");
    }

    QString dbDir;
    QString filesDir;
    if (!m_authorized) {
        // TDLib persists an unfinished auth session (WaitCode for a previous
        // number) in tdlib-db and resumes it on the next start, which blocks
        // requesting a code for a different number; start every unauthorized
        // code request from a clean database
        const bool dbWiped = removePathRecursively(QString::fromLatin1(kLogDir)
                + QString::fromLatin1("/tdlib-db"));
        const bool filesWiped = removePathRecursively(QString::fromLatin1(kLogDir)
                + QString::fromLatin1("/tdlib-files"));
        appendLog(QString::fromLatin1("fresh auth request: tdlib-db wipe %1, tdlib-files wipe %2")
                .arg(dbWiped ? "ok" : "failed")
                .arg(filesWiped ? "ok" : "failed"));
    }
    prepareBackendDataDirs(&dbDir, &filesDir);
    appendLog(QString("db dir: %1").arg(dbDir));
    appendLog(QString("files dir: %1").arg(filesDir));

    QStringList env = QProcess::systemEnvironment();
    QStringList loadedKeys;
    prepareCommonBackendEnvironment(&env, dbDir, filesDir);
    if (!ensureApiEnvironment(&env, &loadedKeys)) {
        appendLog("RESULT: FAIL_API_CONFIG_WRITE");
        return QString::fromLatin1("FAIL_API_CONFIG_WRITE");
    }
    appendLog(QString("api env keys loaded: %1").arg(loadedKeys.isEmpty() ? QString::fromLatin1("(none)") : loadedKeys.join(QString::fromLatin1(","))));

    if (environmentValue(env, QString::fromLatin1("TG_API_ID")).isEmpty()
            || environmentValue(env, QString::fromLatin1("TG_API_HASH")).isEmpty()) {
        appendLog(QString("missing TG_API_ID/TG_API_HASH. expected env file: %1").arg(QString::fromLatin1(kTgxApiEnvPath)));
        appendLog("RESULT: FAIL_API_CONFIG_MISSING");
        return QString::fromLatin1("FAIL_API_CONFIG_MISSING");
    }

    setEnvironmentValue(&env, QString::fromLatin1("TG_PHONE_NUMBER"), phone);

    appendLog("backend launch begin");
    QProcess backend;
    backend.setWorkingDirectory(QDir::currentPath());
    backend.setEnvironment(env);
    backend.setProcessChannelMode(QProcess::MergedChannels);
    backend.start(backendPath, backendProgramArguments(backendPath), QIODevice::ReadWrite);
    if (!backend.waitForStarted(5000)) {
        appendLog(QString("%1 start failed: %2").arg(backendName, backend.errorString()));
        appendLog("RESULT: FAIL_BACKEND_START");
        return QString::fromLatin1("FAIL_BACKEND_START");
    }

    QByteArray output;
    QTime timer;
    timer.start();
    bool sawBackendReady = false;
    bool sawNeedPhone = false;
    bool sawAuthReady = false;
    bool sawFailure = false;

    appendLog(QString("%1 started").arg(backendName));
    backend.write("state\n");
    backend.write("params\n");
    backend.write("state\n");
    backend.waitForBytesWritten(3000);

    while (timer.elapsed() < 45000) {
        if (backend.waitForReadyRead(250)) {
            output += backend.readAll();
            const QString text = QString::fromLocal8Bit(output);
            if (text.contains(QString::fromLatin1("BACKEND_READY"))
                    || text.contains(QString::fromLatin1("\"backend_ready\""))) {
                sawBackendReady = true;
            }
            if (text.contains(QString::fromLatin1("NEED phone"))
                    || text.contains(QString::fromLatin1("authorizationStateWaitPhoneNumber"))
                    || text.contains(QString::fromLatin1("WaitPhoneNumber"))) {
                sawNeedPhone = true;
                break;
            }
            if (text.contains(QString::fromLatin1("authorizationStateReady"))
                    || text.contains(QString::fromLatin1("authorizationStateReadyInferred"))
                    || text.contains(QString::fromLatin1("\"state\":\"Ready\""))) {
                sawAuthReady = true;
                break;
            }
            if (text.contains(QString::fromLatin1("FATAL "))
                    || text.contains(QString::fromLatin1("TD_ERROR"))
                    || text.contains(QString::fromLatin1("DB_LOCK busy"))) {
                sawFailure = true;
                break;
            }
        }
        if (backend.state() == QProcess::NotRunning) {
            sawFailure = true;
            break;
        }
    }

    appendLog(QString("backend ready before phone: %1").arg(sawBackendReady ? "yes" : "no"));
    appendLog(QString("backend need phone before send: %1").arg(sawNeedPhone ? "yes" : "no"));
    appendLog(QString("auth ready before phone: %1").arg(sawAuthReady ? "yes" : "no"));

    if (!sawFailure && !sawAuthReady && sawNeedPhone && backend.state() != QProcess::NotRunning) {
        const QString command = QString::fromLatin1("phone ") + phone + QString::fromLatin1("\n");
        appendLog("send command: phone <redacted>");
        backend.write(command.toLocal8Bit());
        if (!backend.waitForBytesWritten(3000)) {
            appendLog(QString("phone command write warning: %1").arg(backend.errorString()));
        }
    }

    bool sawOkPhone = false;
    bool sawNeedCode = false;
    timer.restart();
    while (!sawFailure && !sawAuthReady && sawNeedPhone && timer.elapsed() < 45000) {
        if (backend.waitForReadyRead(500)) {
            output += backend.readAll();
            const QString text = QString::fromLocal8Bit(output);
            if (text.contains(QString::fromLatin1("OK phone"))
                    || text.contains(QString::fromLatin1("SEND setAuthenticationPhoneNumber"))) {
                sawOkPhone = true;
            }
            if (text.contains(QString::fromLatin1("NEED code"))
                    || text.contains(QString::fromLatin1("authorizationStateWaitCode"))
                    || text.contains(QString::fromLatin1("WaitCode"))
                    || text.contains(QString::fromLatin1("\"state\":\"WaitCode\""))) {
                sawNeedCode = true;
                break;
            }
            if (text.contains(QString::fromLatin1("authorizationStateReady"))
                    || text.contains(QString::fromLatin1("authorizationStateReadyInferred"))
                    || text.contains(QString::fromLatin1("\"state\":\"Ready\""))) {
                sawAuthReady = true;
                break;
            }
            if (text.contains(QString::fromLatin1("FATAL "))
                    || text.contains(QString::fromLatin1("TD_ERROR"))
                    || text.contains(QString::fromLatin1("\"type\":\"td_error\""))) {
                sawFailure = true;
                break;
            }
        }
        if (backend.state() == QProcess::NotRunning) {
            sawFailure = true;
            break;
        }
    }

    output += backend.readAll();
    if (backend.state() != QProcess::NotRunning) {
        backend.write("quit\n");
        backend.waitForBytesWritten(1000);
        if (!backend.waitForFinished(3000)) {
            backend.terminate();
            if (!backend.waitForFinished(2000)) {
                backend.kill();
                backend.waitForFinished(2000);
            }
        }
    }

    output += backend.readAll();
    const QString backendText = QString::fromLocal8Bit(output);
    const QString eventsText = readTextFile(QString::fromLatin1(kBackendEventsPath));
    const QString combined = backendText + QString::fromLatin1("\n") + eventsText;

    if (combined.contains(QString::fromLatin1("NEED code"))
            || combined.contains(QString::fromLatin1("authorizationStateWaitCode"))
            || combined.contains(QString::fromLatin1("WaitCode"))
            || combined.contains(QString::fromLatin1("\"state\":\"WaitCode\""))) {
        sawNeedCode = true;
    }
    if (combined.contains(QString::fromLatin1("OK phone"))
            || combined.contains(QString::fromLatin1("SEND setAuthenticationPhoneNumber"))) {
        sawOkPhone = true;
    }
    if (combined.contains(QString::fromLatin1("authorizationStateReady"))
            || combined.contains(QString::fromLatin1("authorizationStateReadyInferred"))
            || combined.contains(QString::fromLatin1("\"state\":\"Ready\""))) {
        sawAuthReady = true;
    }

    appendLog(QString("phone command accepted: %1").arg(sawOkPhone ? "yes" : "no"));
    appendLog(QString("need code signal: %1").arg(sawNeedCode ? "yes" : "no"));
    appendLog(QString("auth ready signal: %1").arg(sawAuthReady ? "yes" : "no"));
    appendLog(QString("td_backend exitCode=%1 exitStatus=%2")
            .arg(backend.exitCode())
            .arg(exitStatusName(backend.exitStatus())));
    appendLog("BACKEND_OUTPUT_BEGIN");
    appendLog(backendText.isEmpty() ? QString::fromLatin1("(empty)") : backendText);
    appendLog("BACKEND_OUTPUT_END");
    appendLog("BACKEND_EVENTS_BEGIN");
    appendLog(eventsText.isEmpty() ? QString::fromLatin1("(empty)") : eventsText);
    appendLog("BACKEND_EVENTS_END");

    QString result = QString::fromLatin1("FAIL_SMS_REQUEST");
    if (sawNeedCode) {
        result = codeRequestResult(QString::fromLatin1("CODE_REQUESTED"), combined);
    } else if (sawAuthReady) {
        result = QString::fromLatin1("ALREADY_AUTHORIZED");
    } else if (combined.contains(QString::fromLatin1("\"stage\":\"params_stuck\""))
            || combined.contains(QString::fromLatin1("WARN params_stuck"))) {
        result = QString::fromLatin1("FAIL_TDLIB_PARAMS_STUCK");
    } else if (combined.contains(QString::fromLatin1("auth_not_waiting_phone"))) {
        result = QString::fromLatin1("FAIL_AUTH_NOT_READY_FOR_PHONE");
    } else if (combined.contains(QString::fromLatin1("PHONE_NUMBER_INVALID"))) {
        result = QString::fromLatin1("FAIL_PHONE_NUMBER_INVALID");
    } else if (combined.contains(QString::fromLatin1("FATAL missing TG_API_ID/TG_API_HASH"))) {
        result = QString::fromLatin1("FAIL_API_CONFIG_MISSING");
    } else if (combined.contains(QString::fromLatin1("DB_LOCK busy"))
            || combined.contains(QString::fromLatin1("FATAL tdlib db locked"))
            || combined.contains(QString::fromLatin1("Can't lock file"))
            || combined.contains(QString::fromLatin1("params_lock_retry"))) {
        result = QString::fromLatin1("FAIL_TDLIB_DB_LOCKED");
    } else if (sawOkPhone) {
        result = QString::fromLatin1("FAIL_PHONE_NO_CODE_SIGNAL");
    } else if (combined.contains(QString::fromLatin1("TD_ERROR"))
            || combined.contains(QString::fromLatin1("\"type\":\"td_error\""))) {
        result = QString::fromLatin1("FAIL_TD_ERROR");
    }

    appendLog(QString("RESULT: %1").arg(result));
    return result;
}

QString ApplicationUI::logout()
{
    resetLogs();

    appendLog("TGXBB10 logout");
    appendLog(QString("launcher build: %1 %2").arg(QString::fromLatin1(__DATE__)).arg(QString::fromLatin1(__TIME__)));
    appendLog(QString("cwd: %1").arg(QDir::currentPath()));

    if (m_backendPollTimer) {
        m_backendPollTimer->stop();
    }
    if (m_backend && m_backend->state() != QProcess::NotRunning) {
        appendLog("logout: stopping td_backend");
        stopBackend(m_backend);
    }
    if (m_backend) {
        m_backend->deleteLater();
        m_backend = 0;
    }

    const QString dbDir = QString::fromLatin1(kLogDir) + QString::fromLatin1("/tdlib-db");
    const QString filesDir = QString::fromLatin1(kLogDir) + QString::fromLatin1("/tdlib-files");
    const bool dbRemoved = removePathRecursively(dbDir);
    const bool filesRemoved = removePathRecursively(filesDir);
    QFile::remove(QString::fromLatin1(kAvatarSourceCachePath));
    QDir().mkpath(dbDir);
    QDir().mkpath(filesDir);

    removeFileIfPresent(QString::fromLatin1(kChatCachePath));
    removeFilesMatching(QString::fromLatin1(kLogDir),
            QStringList() << QString::fromLatin1("message_cache_*.jsonl"));
    removeDirectoryTree(QString::fromLatin1(kLogDir) + QString::fromLatin1("/avatars"));
    removeDirectoryTree(QString::fromLatin1(kLogDir) + QString::fromLatin1("/media-thumbs"));

    m_currentChatId.clear();
    m_chatCacheLines.clear();
    m_seenChatIds.clear();
    m_seenMessageIds.clear();
    m_requestedPhotoFileIds.clear();
    m_requestedMediaFileIds.clear();
    m_photoFileSources.clear();
    m_mediaFileSources.clear();
    m_pendingMediaSavePaths.clear();
    m_chatModel->clear();
    m_messageModel->clear();
    m_backendEventsOffset = 0;
    m_backendReady = false;
    m_chatsRequested = false;
    m_loadingChats = false;
    m_historyRequested = false;
    m_loadingHistory = false;
    m_chatCount = 0;
    m_messageCount = 0;
    emit chatCacheReadyChanged();
    emit messageCountChanged();

    setAuthorized(false);
    setAuthStateKnown(true);
    setStatusText(QString::fromUtf8("로그인이 필요합니다."));

    appendLog(QString("remove db dir: %1").arg(dbRemoved ? "ok" : "fail"));
    appendLog(QString("remove files dir: %1").arg(filesRemoved ? "ok" : "fail"));
    appendLog(QString("api config kept: %1 exists=%2")
            .arg(QString::fromLatin1(kTgxApiEnvPath))
            .arg(QFile::exists(QString::fromLatin1(kTgxApiEnvPath)) ? "yes" : "no"));

    const QString result = (dbRemoved && filesRemoved)
            ? QString::fromLatin1("LOGGED_OUT")
            : QString::fromLatin1("LOGOUT_PARTIAL_RESET");
    appendLog(QString("RESULT: %1").arg(result));
    return result;
}

bool ApplicationUI::isAuthorized() const
{
    return m_authorized;

    appendLog("TGXBB10 auth state check");

    QStringList packageReport;
    if (!packageFilesReady(&packageReport)) {
        appendLog(packageReport.join(QString::fromLatin1("\n")));
        appendLog("AUTH_CHECK_RESULT: package_incomplete");
        return false;
    }

    QString dbDir;
    QString filesDir;
    prepareBackendDataDirs(&dbDir, &filesDir);

    QStringList env = QProcess::systemEnvironment();
    QStringList loadedKeys;
    prepareCommonBackendEnvironment(&env, dbDir, filesDir);
    if (!ensureApiEnvironment(&env, &loadedKeys)) {
        appendLog("AUTH_CHECK_RESULT: api_config_failed");
        return false;
    }

    QProcess backend;
    const QString backendPath = backendProgramPath();
    backend.setWorkingDirectory(QDir::currentPath());
    backend.setEnvironment(env);
    backend.setProcessChannelMode(QProcess::MergedChannels);
    backend.start(backendPath, backendProgramArguments(backendPath), QIODevice::ReadWrite);
    if (!backend.waitForStarted(5000)) {
        appendLog(QString("auth check backend start failed: %1").arg(backend.errorString()));
        appendLog("AUTH_CHECK_RESULT: backend_start_failed");
        return false;
    }

    QByteArray output;
    QTime timer;
    timer.start();
    bool ready = false;
    bool waitingForLogin = false;
    bool failed = false;

    backend.write("state\n");
    backend.write("params\n");
    backend.write("state\n");
    backend.waitForBytesWritten(3000);

    while (timer.elapsed() < 20000) {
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

    output += backend.readAll();
    stopBackend(&backend);

    const QString backendText = QString::fromLocal8Bit(output);
    const QString eventsText = readTextFile(QString::fromLatin1(kBackendEventsPath));
    const QString combined = backendText + QString::fromLatin1("\n") + eventsText;
    if (textHasAuthReady(combined)) {
        ready = true;
    }
    if (textHasAuthWait(combined)) {
        waitingForLogin = true;
    }
    if (textHasBackendFailure(combined)) {
        failed = true;
    }

    appendLog(QString("auth check ready: %1").arg(ready ? "yes" : "no"));
    appendLog(QString("auth check waiting_login: %1").arg(waitingForLogin ? "yes" : "no"));
    appendLog(QString("auth check failed_signal: %1").arg(failed ? "yes" : "no"));
    appendLog(QString("AUTH_CHECK_RESULT: %1").arg(ready ? "ready" : "not_ready"));
    return ready;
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
