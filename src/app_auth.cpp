/*
 * Copyright (c) 2011-2015 BlackBerry Limited.
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 */

#include "applicationui.hpp"
#include "app_internal.hpp"

#include <bb/cascades/ArrayDataModel>

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QStringList>
#include <QTextStream>
#include <QThread>
#include <QTime>
#include <QTimer>

namespace {
const char *kTdlibWrapperLogPath = "/accounts/1000/shared/misc/TGXBB10/tdlib_wrapper.log";

const char *kTdlibWrapperExportLogPath = "/accounts/1000/shared/documents/tdlib_wrapper.log";

const char *kTdlibLogPath = "/accounts/1000/shared/misc/TGXBB10/tdlib.log";

const char *kTdlibMirrorLogPath = "/accounts/1000/shared/documents/tgxbb10_tdlib.log";

const char *kTdlibInternalLogPath = "/accounts/1000/shared/misc/TGXBB10/tdlib_internal.log";

const char *kTdlibInternalMirrorLogPath = "/accounts/1000/shared/documents/tdlib_internal.log";

const char *kTgxApiEnvPath = "/accounts/1000/shared/misc/TGXBB10/tg_api.env";

const char *kTbbxApiEnvPath = "/accounts/1000/shared/misc/bb10-telegram-client/tg_api.env";

const char *kDefaultApiId = "37717856";

const char *kDefaultApiHash = "60a867a49f1d55632f85afcb24b591e1";

QString backendLibraryPath()
{
    return QString::fromLatin1("app/native/gcc9-runtime/tdlib-gcc9/lib:app/native:app/native/gcc9-runtime:app/native/lib:/usr/lib/qt4/lib");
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

void appendTdlibWrapperLog(const QString &line)
{
    ensureLogDir();
    appendLogPath(kTdlibWrapperLogPath, line);
    appendLogPath(kTdlibWrapperExportLogPath, line);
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

void ensureSmokeDataDir(const QString &path)
{
    QDir dir;
    const bool ok = dir.mkpath(path);
    appendLog(QString("mkpath %1: %2 exists=%3")
            .arg(path)
            .arg(ok ? "ok" : "fail")
            .arg(QDir(path).exists() ? "yes" : "no"));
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
}

const char *kBackendEventsPath = "/accounts/1000/shared/misc/TGXBB10/backend_events.jsonl";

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

void resetLogs()
{
    ensureLogDir();
    closeAppLogFiles();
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

QString exitStatusName(QProcess::ExitStatus status)
{
    return status == QProcess::NormalExit
            ? QString::fromLatin1("normal")
            : QString::fromLatin1("crash");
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
    // Secret chats are created from the "새로운 대화" menu; TDLib handles the
    // end-to-end crypto, this parameter just enables the feature.
    setEnvironmentValue(env, QString::fromLatin1("TD_USE_SECRET_CHATS"), QString::fromLatin1("1"));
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
