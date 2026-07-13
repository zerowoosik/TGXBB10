/*
 * Copyright (c) 2011-2015 BlackBerry Limited.
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 */

#include "applicationui.hpp"
#include "app_internal.hpp"

#include <bb/platform/Notification>
#include <bb/system/InvokeRequest>
#include <bb/cascades/ArrayDataModel>

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QMap>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QProcess>
#include <QSettings>
#include <QStringList>
#include <QTextStream>
#include <QTimer>
#include <QUrl>
#include <QVariant>
#include <QVariantMap>

#include <openssl/hmac.h>
#include <openssl/evp.h>

namespace {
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

QString normalizedNotificationMode(const QString &mode)
{
    const QString value = mode.trimmed().toLower();
    if (value == QString::fromLatin1("private_vps_push")
            || value == QString::fromLatin1("tbbx_local")) {
        return value;
    }
    return QString();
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

    // Export credentials for the headless --push-daemon so it can keep
    // long-polling after the UI app is closed (docs/VPS_PUSH_DEPLOY.md).
    {
        QUrl daemonUrl(httpsUrl);
        daemonUrl.setScheme(QString::fromLatin1("http"));
        QFile daemonConfig(QString::fromLatin1("/accounts/1000/shared/misc/TGXBB10/push_daemon.conf"));
        if (daemonConfig.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
            QTextStream out(&daemonConfig);
            out.setCodec("UTF-8");
            out << "url=" << daemonUrl.toString() << "\n";
            out << "device_id=" << deviceId << "\n";
            out << "secret=" << deviceSecret << "\n";
            out << "idle_delay_seconds=5\n";
            out << "poll_timeout_seconds=300\n";
            out << "launch_app=0\n";
            daemonConfig.close();
            appendLog(QString::fromLatin1("push.daemon config exported deviceId=%1")
                    .arg(maskedDeviceId(deviceId)));
        }
    }
    appendLog(QString::fromLatin1("push.wake_channel start transport=poll_fallback websocket=unavailable wake=%1 deviceId=%2 heartbeat=%3")
            .arg(urlSummary(wakeUrl), maskedDeviceId(deviceId))
            .arg(privatePushHeartbeatSeconds()));
    beginWakePoll();
    // config is now on disk; launch the standalone survive-close daemon app
    applyPushDaemonState();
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

    // suppress catch-up replays: when the backend reconnects, TDLib streams
    // messages that were already delivered (and possibly read) elsewhere
    bool dateOk = false;
    const qint64 messageDate = jsonIntegerValue(line, QString::fromLatin1("date"), &dateOk);
    if (dateOk && messageDate > 0) {
        const qint64 now = QDateTime::currentDateTime().toTime_t();
        if (now - messageDate > 180) {
            return;
        }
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

    // collect per chat; flushPendingNotifications posts one hub entry per
    // chat per event batch so a burst becomes "N개의 새 메시지"
    QVariantMap pending = m_pendingNotifications.value(chatIdText);
    pending.insert(QString::fromLatin1("title"), title);
    pending.insert(QString::fromLatin1("subtitle"), subtitle);
    pending.insert(QString::fromLatin1("count"),
            pending.value(QString::fromLatin1("count")).toInt() + 1);
    m_pendingNotifications.insert(chatIdText, pending);
}

void ApplicationUI::flushPendingNotifications()
{
    if (m_pendingNotifications.isEmpty()) {
        return;
    }

    for (QMap<QString, QVariantMap>::const_iterator it = m_pendingNotifications.constBegin();
            it != m_pendingNotifications.constEnd(); ++it) {
        const QVariantMap pending = it.value();
        const int count = pending.value(QString::fromLatin1("count")).toInt();
        const QString title = pending.value(QString::fromLatin1("title")).toString();
        const QString subtitle = count > 1
                ? QString::fromUtf8("%1개의 새 메시지").arg(count)
                : pending.value(QString::fromLatin1("subtitle")).toString();

        // the raw /pps/services/notify/control write is silently ignored by
        // the notification service for third-party apps, so use the platform API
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
        // keep the object alive long enough for the Hub to consume it
        QTimer::singleShot(8000, notification, SLOT(deleteLater()));
        appendLog(QString::fromLatin1("push.notify message posted chat=%1 count=%2")
                .arg(it.key())
                .arg(count));
    }
    m_pendingNotifications.clear();
}

void ApplicationUI::onNotificationError(bb::platform::NotificationError::Type errorType)
{
    setLastNotificationError(QString::fromLatin1("notification error code=%1")
            .arg(static_cast<int>(errorType)));
    appendLog(QString::fromLatin1("push.notify ERROR code=%1").arg(static_cast<int>(errorType)));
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
