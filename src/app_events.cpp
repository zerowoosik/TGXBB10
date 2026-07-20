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
#include <QFileInfo>
#include <QCryptographicHash>
#include <QMap>
#include <QProcess>
#include <QRect>
#include <QStringList>
#include <QTimer>
#include <QUrl>
#include <QVariant>
#include <QVariantMap>
#include <QtGui/QImage>
#include <QtGui/QPainter>
#include <QtGui/QPainterPath>

using namespace bb::cascades;

namespace {
const int kAvatarSize = 86;

QString peerStatusDisplayText(const QString &status, bool isBot)
{
    if (isBot) {
        return QString::fromUtf8("봇");
    }
    if (status == QString::fromLatin1("online")) {
        return QString::fromUtf8("온라인");
    }
    if (status == QString::fromLatin1("offline")) {
        return QString::fromUtf8("오프라인");
    }
    if (status == QString::fromLatin1("recently")) {
        return QString::fromUtf8("최근 접속");
    }
    if (status == QString::fromLatin1("last_week")) {
        return QString::fromUtf8("최근 1주 내 접속");
    }
    if (status == QString::fromLatin1("last_month")) {
        return QString::fromUtf8("최근 1달 내 접속");
    }
    return QString();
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

#ifndef QT_NO_DEBUG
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
    if (!uiTraceEnabled()) {
        // The full dump below stats the filesystem several times per row and
        // writes one huge log line per message — far too slow to run on every
        // history_end unless explicitly tracing.
        return;
    }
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
QString chatTitleFromModel(ArrayDataModel *model, const QString &chatId)
{
    if (!model || chatId.isEmpty()) {
        return QString();
    }
    for (int i = 0; i < model->size(); ++i) {
        const QVariantMap row = model->value(i).toMap();
        if (row.value(QString::fromLatin1("chatId")).toString() == chatId) {
            return row.value(QString::fromLatin1("title")).toString();
        }
    }
    return QString();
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

QString roundedAvatarSourceForLocalPath(const QString &path)
{
    if (path.isEmpty() || !QFileInfo(path).exists()) {
        return QString();
    }

    const QFileInfo sourceInfo(path);
    const QByteArray digest = QCryptographicHash::hash(path.toUtf8(), QCryptographicHash::Md5).toHex();
    const QString cacheDirPath = avatarCacheDir();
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
        if (uiTraceEnabled()) {
            appendLog(QString::fromLatin1("MSG_AVATAR_APPLY row=%1 id=%2 senderKey=%3 photoId=%4")
                    .arg(i)
                    .arg(row.value(QString::fromLatin1("messageId")).toString())
                    .arg(messageRowSenderKey(row))
                    .arg(photoSmallId));
        }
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
                if (m_selfName.isEmpty() && m_backend && m_backend->state() != QProcess::NotRunning) {
                    m_backend->write("me\n");
                }
                if (m_pendingContactRequest || contactSyncPreference() == QString::fromLatin1("allow")) {
                    requestContacts();
                }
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
                    updateChatAvatarSource(m_searchResultModel, fileIdText, avatarSource);
                    updateMessageAvatarSource(m_messageModel, fileIdText, avatarSource);
                    writeAvatarSourceCache(m_photoFileSources);
                    if (!m_selfPhotoId.isEmpty() && fileIdText == m_selfPhotoId
                            && m_selfAvatarSource != avatarSource) {
                        m_selfAvatarSource = avatarSource;
                        emit selfInfoChanged();
                    }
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

        if (line.contains(QString::fromLatin1("\"type\":\"search_result\""))) {
            const QString req = jsonStringValue(line, QString::fromLatin1("req"));
            if (req == m_searchReqId && m_searchResultModel) {
                bool idOk = false;
                const qint64 chatId = jsonIntegerValue(line, QString::fromLatin1("id"), &idOk);
                const QString chatIdText = idOk && chatId != 0 ? QString::number(chatId) : QString();
                QString title = jsonStringValue(line, QString::fromLatin1("title"));
                if (!chatIdText.isEmpty()) {
                    bool duplicate = false;
                    for (int i = 0; i < m_searchResultModel->size(); ++i) {
                        if (m_searchResultModel->value(i).toMap()
                                .value(QString::fromLatin1("chatId")).toString() == chatIdText) {
                            duplicate = true;
                            break;
                        }
                    }
                    if (!duplicate) {
                        if (title.isEmpty()) {
                            title = QString::fromLatin1("Untitled");
                        }
                        const QString chatType = jsonStringValue(line, QString::fromLatin1("chat_type"));
                        bool photoOk = false;
                        const qint64 photoSmallId = jsonIntegerValue(line, QString::fromLatin1("photo_small_id"), &photoOk);
                        const QString photoIdText = photoOk && photoSmallId > 0 ? QString::number(photoSmallId) : QString();
                        QVariantMap row;
                        row.insert(QString::fromLatin1("chatId"), chatIdText);
                        row.insert(QString::fromLatin1("title"), title);
                        row.insert(QString::fromLatin1("chatType"), chatType);
                        row.insert(QString::fromLatin1("typeLabel"),
                                chatType.contains(QString::fromLatin1("Private"))
                                        ? QString::fromUtf8("계정")
                                        : (chatType.contains(QString::fromLatin1("Channel"))
                                                ? QString::fromUtf8("채널")
                                                : QString::fromUtf8("그룹")));
                        row.insert(QString::fromLatin1("avatarInitials"), avatarInitials(title));
                        row.insert(QString::fromLatin1("avatarCircleSource"), avatarCircleSourceForText(title));
                        row.insert(QString::fromLatin1("photoSmallId"), photoIdText);
                        row.insert(QString::fromLatin1("avatarSource"),
                                photoIdText.isEmpty() ? QString() : m_photoFileSources.value(photoIdText));
                        m_searchResultModel->append(QVariant(row));
                        emit searchResultsChanged();
                        if (!photoIdText.isEmpty() && !m_requestedPhotoFileIds.contains(photoIdText)
                                && m_backend && m_backend->state() != QProcess::NotRunning) {
                            const QString command = QString("downloadp %1\n").arg(photoIdText);
                            m_backend->write(command.toLocal8Bit());
                            m_requestedPhotoFileIds.insert(photoIdText);
                            appendLog(QString("async send command: downloadp %1 (search result photo)").arg(photoIdText));
                        }
                    }
                }
            }
            continue;
        }

        if (line.contains(QString::fromLatin1("\"type\":\"search_begin\""))
                || line.contains(QString::fromLatin1("\"type\":\"search_end\""))) {
            continue;
        }

        if (line.contains(QString::fromLatin1("\"type\":\"contacts_imported\""))) {
            bool foundOk = false;
            const qint64 found = jsonIntegerValue(line, QString::fromLatin1("found"), &foundOk);
            bool totalOk = false;
            const qint64 total = jsonIntegerValue(line, QString::fromLatin1("total"), &totalOk);
            setStatusText(QString::fromUtf8("연락처 %1건 중 %2명이 텔레그램 사용자입니다.")
                    .arg(totalOk ? total : 0)
                    .arg(foundOk ? found : 0));
            continue;
        }

        if (line.contains(QString::fromLatin1("\"type\":\"forum_topics_begin\""))) {
            if (m_topicModel) {
                m_topicModel->clear();
            }
            setStatusText(QString::fromUtf8("토픽을 불러오는 중..."));
            continue;
        }

        if (line.contains(QString::fromLatin1("\"type\":\"forum_topic\""))) {
            appendForumTopicRowFromLine(m_topicModel, line);
            continue;
        }

        if (line.contains(QString::fromLatin1("\"type\":\"forum_topics_end\""))) {
            setStatusText(m_topicModel && m_topicModel->size() > 0
                    ? QString::fromUtf8("토픽 %1개를 불러왔습니다.").arg(m_topicModel->size())
                    : QString::fromUtf8("표시할 토픽이 없습니다."));
            continue;
        }

        if (line.contains(QString::fromLatin1("\"type\":\"private_chat\""))) {
            bool chatOk = false;
            const qint64 chatId = jsonIntegerValue(line, QString::fromLatin1("chat_id"), &chatOk);
            const QString title = jsonStringValue(line, QString::fromLatin1("title"));
            const QString chatType = jsonStringValue(line, QString::fromLatin1("chat_type"));
            if (chatOk && chatId != 0) {
                emit privateChatReady(QString::number(chatId), title, chatType);
            }
            continue;
        }

        if (line.contains(QString::fromLatin1("\"type\":\"chat_delete_error\""))) {
            const QString message = jsonStringValue(line, QString::fromLatin1("message"));
            emit toastRequested(QString::fromUtf8("대화방 삭제 실패: %1").arg(message.left(120)));
            continue;
        }

        if (line.contains(QString::fromLatin1("\"type\":\"chat_create_error\""))) {
            const QString message = jsonStringValue(line, QString::fromLatin1("message"));
            const QString text = QString::fromUtf8("대화방 생성 실패: %1").arg(message.left(120));
            setStatusText(text);
            emit toastRequested(text);
            continue;
        }

        if (line.contains(QString::fromLatin1("\"type\":\"message_send_failed\""))) {
            const QString error = jsonStringValue(line, QString::fromLatin1("error"));
            QString text = QString::fromUtf8("메시지 전송 실패: %1")
                    .arg(error.isEmpty() ? QString::fromUtf8("알 수 없는 오류") : error.left(120));
            const QString lowered = error.toLower();
            if (lowered.contains(QString::fromLatin1("not accessible"))
                    || lowered.contains(QString::fromLatin1("not ready"))
                    || lowered.contains(QString::fromLatin1("secret"))) {
                text += QString::fromUtf8(" — 상대가 비밀 대화를 수락하기 전에는 보낼 수 없습니다.");
            }
            setStatusText(text);
            emit toastRequested(text);
            continue;
        }

        if (line.contains(QString::fromLatin1("\"type\":\"callback_answer\""))) {
            const QString answer = jsonStringValue(line, QString::fromLatin1("text"));
            const QString url = jsonStringValue(line, QString::fromLatin1("url"));
            if (!url.isEmpty()) {
                emit openUrlRequested(url);
            } else if (!answer.isEmpty()) {
                emit toastRequested(answer);
            }
            continue;
        }

        if (line.contains(QString::fromLatin1("\"type\":\"message_markup\""))) {
            bool chatOk = false;
            const qint64 chatId = jsonIntegerValue(line, QString::fromLatin1("chat_id"), &chatOk);
            bool idOk = false;
            const qint64 messageId = jsonIntegerValue(line, QString::fromLatin1("id"), &idOk);
            if (chatOk && idOk && QString::number(chatId) == m_currentChatId) {
                const QString inlineKb = jsonStringValue(line, QString::fromLatin1("inline_kb"));
                const QString idText = QString::number(messageId);
                for (int rowIndex = 0; rowIndex < m_messageModel->size(); ++rowIndex) {
                    QVariantMap row = m_messageModel->value(rowIndex).toMap();
                    if (row.value(QString::fromLatin1("messageId")).toString() == idText) {
                        row.insert(QString::fromLatin1("inlineKb"), inlineKb);
                        row.insert(QString::fromLatin1("inlineButtons"), parseInlineKeyboard(inlineKb));
                        m_messageModel->replace(rowIndex, QVariant(row));
                        ++m_messageRevision;
                        emit messageRevisionChanged();
                        scheduleMessageCacheWrite();
                        break;
                    }
                }
            }
            continue;
        }

        if (line.contains(QString::fromLatin1("\"type\":\"sessions_begin\""))) {
            if (m_sessionModel) {
                m_sessionModel->clear();
            }
            continue;
        }

        if (line.contains(QString::fromLatin1("\"type\":\"session\""))) {
            if (m_sessionModel) {
                QVariantMap row;
                row.insert(QString::fromLatin1("sessionId"), jsonStringValue(line, QString::fromLatin1("session_id")));
                row.insert(QString::fromLatin1("current"), jsonBoolValue(line, QString::fromLatin1("current"), false));
                row.insert(QString::fromLatin1("app"), jsonStringValue(line, QString::fromLatin1("app")));
                row.insert(QString::fromLatin1("device"), jsonStringValue(line, QString::fromLatin1("device")));
                row.insert(QString::fromLatin1("platform"), jsonStringValue(line, QString::fromLatin1("platform")));
                row.insert(QString::fromLatin1("ip"), jsonStringValue(line, QString::fromLatin1("ip")));
                m_sessionModel->append(QVariant(row));
            }
            continue;
        }

        if (line.contains(QString::fromLatin1("\"type\":\"sessions_end\""))) {
            setStatusText(QString::fromUtf8("세션 %1개").arg(m_sessionModel ? m_sessionModel->size() : 0));
            continue;
        }

        if (line.contains(QString::fromLatin1("\"type\":\"password_state\""))) {
            const bool hasPassword = jsonBoolValue(line, QString::fromLatin1("has_password"), false);
            emit toastRequested(hasPassword
                    ? QString::fromUtf8("2단계 인증 비밀번호가 설정되었습니다.")
                    : QString::fromUtf8("2단계 인증 비밀번호가 해제되었습니다."));
            continue;
        }

        if (line.contains(QString::fromLatin1("\"type\":\"secret_chat_state\""))) {
            bool chatOk = false;
            const qint64 chatId = jsonIntegerValue(line, QString::fromLatin1("chat_id"), &chatOk);
            const QString chatIdText = chatOk && chatId != 0 ? QString::number(chatId) : QString();
            const QString state = jsonStringValue(line, QString::fromLatin1("state"));
            const QString prevState = chatIdText.isEmpty()
                    ? QString() : m_secretChatStates.value(chatIdText);
            QString label;
            if (state == QString::fromLatin1("secretChatStatePending")) {
                label = QString::fromUtf8("비밀 대화 · 상대 수락 대기 중");
            } else if (state == QString::fromLatin1("secretChatStateReady")) {
                label = QString::fromUtf8("비밀 대화 · 연결됨");
            } else if (state == QString::fromLatin1("secretChatStateClosed")) {
                label = QString::fromUtf8("비밀 대화 · 종료됨");
            }
            if (!chatIdText.isEmpty()) {
                m_secretChatStates.insert(chatIdText, state);
                if (!label.isEmpty()) {
                    m_secretChatStateLabels.insert(chatIdText, label);
                }
            }
            if (!chatIdText.isEmpty() && chatIdText == m_currentChatId && !label.isEmpty()) {
                m_peerBaseDetail = label;
                if (!m_peerTyping) {
                    m_currentPeerDetail = m_peerBaseDetail;
                    emit currentPeerDetailChanged();
                }
            }
            // Announce only a real transition into Ready (a chat the user just
            // started coming online). TDLib replays the current state of every
            // existing secret chat on launch; without the prevState guard that
            // replay pops a "connected" toast over whatever chat is open.
            if (state == QString::fromLatin1("secretChatStateReady")
                    && prevState == QString::fromLatin1("secretChatStatePending")) {
                emit toastRequested(QString::fromUtf8("비밀 대화가 연결되었습니다. 이제 메시지를 보낼 수 있습니다."));
            }
            appendLog(QString::fromLatin1("secret chat state chat=%1 state=%2 prev=%3")
                    .arg(chatId).arg(state).arg(prevState));
            continue;
        }

        if (line.contains(QString::fromLatin1("\"type\":\"self\""))) {
            bool idOk = false;
            const qint64 id = jsonIntegerValue(line, QString::fromLatin1("id"), &idOk);
            const QString name = jsonStringValue(line, QString::fromLatin1("name"));
            bool photoOk = false;
            const qint64 photoSmallId = jsonIntegerValue(line, QString::fromLatin1("photo_small_id"), &photoOk);
            if (idOk && id != 0) {
                m_selfUserId = QString::number(id);
                m_selfName = name;
                m_selfFirstName = jsonStringValue(line, QString::fromLatin1("first_name"));
                m_selfLastName = jsonStringValue(line, QString::fromLatin1("last_name"));
                if (photoOk && photoSmallId > 0) {
                    m_selfPhotoId = QString::number(photoSmallId);
                    if (m_photoFileSources.contains(m_selfPhotoId)) {
                        m_selfAvatarSource = m_photoFileSources.value(m_selfPhotoId);
                    } else if (m_backend && m_backend->state() != QProcess::NotRunning
                            && !m_requestedPhotoFileIds.contains(m_selfPhotoId)) {
                        const QString command = QString("downloadp %1\n").arg(m_selfPhotoId);
                        m_backend->write(command.toLocal8Bit());
                        m_requestedPhotoFileIds.insert(m_selfPhotoId);
                    }
                }
                emit selfInfoChanged();
                appendLog(QString::fromLatin1("self info: name=%1 photo=%2")
                        .arg(name, m_selfPhotoId));
            }
            continue;
        }

        if (line.contains(QString::fromLatin1("\"type\":\"self_full\""))) {
            const QString bio = jsonStringValue(line, QString::fromLatin1("bio"));
            if (m_selfBio != bio) {
                m_selfBio = bio;
                emit selfInfoChanged();
            }
            continue;
        }

        if (line.contains(QString::fromLatin1("\"type\":\"user_status\""))) {
            bool idOk = false;
            const qint64 id = jsonIntegerValue(line, QString::fromLatin1("id"), &idOk);
            const QString status = jsonStringValue(line, QString::fromLatin1("status"));
            if (idOk && id != 0 && QString::number(id) == m_currentChatId) {
                m_peerBaseDetail = peerStatusDisplayText(status, false);
                if (!m_peerTyping) {
                    m_currentPeerDetail = m_peerBaseDetail;
                    emit currentPeerDetailChanged();
                }
            }
            continue;
        }

        if (line.contains(QString::fromLatin1("\"type\":\"chat_action\""))) {
            bool chatOk = false;
            const qint64 chatId = jsonIntegerValue(line, QString::fromLatin1("chat_id"), &chatOk);
            const QString action = jsonStringValue(line, QString::fromLatin1("action"));
            if (chatOk && QString::number(chatId) == m_currentChatId) {
                if (action == QString::fromLatin1("cancel")) {
                    m_peerTyping = false;
                    m_currentPeerDetail = m_peerBaseDetail;
                    emit currentPeerDetailChanged();
                } else {
                    m_peerTyping = true;
                    m_currentPeerDetail = action == QString::fromLatin1("recording")
                            ? QString::fromUtf8("녹음 중...")
                            : (action == QString::fromLatin1("sending")
                                    ? QString::fromUtf8("보내는 중...")
                                    : QString::fromUtf8("입력 중..."));
                    emit currentPeerDetailChanged();
                    if (m_typingResetTimer) {
                        m_typingResetTimer->start();
                    }
                }
            }
            continue;
        }

        if (line.contains(QString::fromLatin1("\"type\":\"message_reactions\""))) {
            bool chatOk = false;
            const qint64 chatId = jsonIntegerValue(line, QString::fromLatin1("chat_id"), &chatOk);
            bool idOk = false;
            const qint64 messageId = jsonIntegerValue(line, QString::fromLatin1("id"), &idOk);
            if (chatOk && idOk && QString::number(chatId) == m_currentChatId) {
                const QString reactions = jsonStringValue(line, QString::fromLatin1("reactions"));
                const QString idText = QString::number(messageId);
                for (int rowIndex = 0; rowIndex < m_messageModel->size(); ++rowIndex) {
                    QVariantMap row = m_messageModel->value(rowIndex).toMap();
                    if (row.value(QString::fromLatin1("messageId")).toString() == idText) {
                        if (row.value(QString::fromLatin1("reactionsText")).toString() != reactions) {
                            row.insert(QString::fromLatin1("reactionsText"), reactions);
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

        if (isUserEventLine(line) || isSenderChatEventLine(line)) {
            bool idOk = false;
            const qint64 id = jsonIntegerValue(line, QString::fromLatin1("id"), &idOk);
            const QString idText = idOk && id != 0 ? QString::number(id) : QString();
            const QString name = jsonStringValue(line, QString::fromLatin1("name"));
            if (isUserEventLine(line) && !idText.isEmpty() && idText == m_currentChatId) {
                const bool isBot = jsonBoolValue(line, QString::fromLatin1("is_bot"), false);
                const QString status = jsonStringValue(line, QString::fromLatin1("status"));
                m_peerBaseDetail = peerStatusDisplayText(status, isBot);
                if (!m_peerTyping && m_currentPeerDetail != m_peerBaseDetail) {
                    m_currentPeerDetail = m_peerBaseDetail;
                    emit currentPeerDetailChanged();
                }
            }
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
                m_requestedPhotoFileIds.insert(photoIdText);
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
                bool outboxOk = false;
                const qint64 outboxMaxId = jsonIntegerValue(line,
                        QString::fromLatin1("last_read_outbox_message_id"), &outboxOk);
                if (outboxOk && outboxMaxId > m_outboxMaxIds.value(chatId)) {
                    m_outboxMaxIds.insert(chatId, outboxMaxId);
                    if (chatId == m_currentChatId) {
                        applyOutboxReadUpTo(outboxMaxId);
                    }
                }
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
                m_requestedPhotoFileIds.insert(photoIdText);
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

        if (line.contains(QString::fromLatin1("\"type\":\"chat_read_outbox\""))) {
            bool chatOk = false;
            const qint64 chatId = jsonIntegerValue(line, QString::fromLatin1("chat_id"), &chatOk);
            bool maxOk = false;
            const qint64 maxId = jsonIntegerValue(line,
                    QString::fromLatin1("last_read_outbox_message_id"), &maxOk);
            if (chatOk && chatId != 0 && maxOk && maxId > 0) {
                const QString chatIdText = QString::number(chatId);
                if (maxId > m_outboxMaxIds.value(chatIdText)) {
                    m_outboxMaxIds.insert(chatIdText, maxId);
                }
                if (chatIdText == m_currentChatId) {
                    applyOutboxReadUpTo(maxId);
                }
            }
            continue;
        }

        if (line.contains(QString::fromLatin1("\"type\":\"pinned_message\""))) {
            bool chatOk = false;
            const qint64 chatId = jsonIntegerValue(line, QString::fromLatin1("chat_id"), &chatOk);
            if (chatOk && QString::number(chatId) == m_currentChatId) {
                bool idOk = false;
                const qint64 messageId = jsonIntegerValue(line, QString::fromLatin1("id"), &idOk);
                const QString text = jsonStringValue(line, QString::fromLatin1("text"));
                m_pinnedMessageId = idOk && messageId != 0 ? QString::number(messageId) : QString();
                m_pinnedText = text.left(120);
                emit pinnedChanged();
            }
            continue;
        }

        if (line.contains(QString::fromLatin1("\"type\":\"pinned_none\""))) {
            bool chatOk = false;
            const qint64 chatId = jsonIntegerValue(line, QString::fromLatin1("chat_id"), &chatOk);
            if (chatOk && QString::number(chatId) == m_currentChatId
                    && (!m_pinnedText.isEmpty() || !m_pinnedMessageId.isEmpty())) {
                m_pinnedText.clear();
                m_pinnedMessageId.clear();
                emit pinnedChanged();
            }
            continue;
        }

        if (line.contains(QString::fromLatin1("\"type\":\"search_message\""))) {
            const QString req = jsonStringValue(line, QString::fromLatin1("req"));
            if (req == m_searchReqId && m_searchMessageModel) {
                bool chatOk = false;
                const qint64 chatId = jsonIntegerValue(line, QString::fromLatin1("chat_id"), &chatOk);
                bool msgOk = false;
                const qint64 messageId = jsonIntegerValue(line, QString::fromLatin1("id"), &msgOk);
                if (chatOk && chatId != 0 && msgOk && messageId != 0) {
                    QString title = jsonStringValue(line, QString::fromLatin1("chat_title"));
                    if (title.isEmpty()) {
                        title = chatTitleFromModel(m_chatModel, QString::number(chatId));
                    }
                    if (title.isEmpty()) {
                        title = QString::fromUtf8("대화");
                    }
                    QVariantMap row;
                    row.insert(QString::fromLatin1("chatId"), QString::number(chatId));
                    row.insert(QString::fromLatin1("messageId"), QString::number(messageId));
                    row.insert(QString::fromLatin1("title"), title);
                    row.insert(QString::fromLatin1("text"), jsonStringValue(line, QString::fromLatin1("text")));
                    row.insert(QString::fromLatin1("avatarInitials"), avatarInitials(title));
                    row.insert(QString::fromLatin1("avatarCircleSource"), avatarCircleSourceForText(title));
                    m_searchMessageModel->append(QVariant(row));
                    emit searchResultsChanged();
                }
            }
            continue;
        }

        if (line.contains(QString::fromLatin1("\"type\":\"history_begin\""))) {
            bool chatOk = false;
            const qint64 chatId = jsonIntegerValue(line, QString::fromLatin1("chat_id"), &chatOk);
            if (chatOk && QString::number(chatId) == m_currentChatId) {
                const bool clear = jsonBoolValue(line, QString::fromLatin1("clear"), true);
                if (clear && m_messageModel->size() == 0 && m_currentForumTopicId.isEmpty()) {
                    m_messageModel->clear();
                    m_seenMessageIds.clear();
                    m_messageCount = 0;
                    m_messageCount = loadMessageCacheIntoModel(m_messageModel, m_currentChatId, &m_seenMessageIds,
                            &m_photoFileSources, &m_mediaFileSources, &m_olderCacheLines, kMessageCacheTailRows);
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
                    m_seenMessageIds.remove(oldIdText);
                    if (!m_seenMessageIds.contains(newIdText)) {
                        m_seenMessageIds.insert(newIdText);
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
                                m_seenMessageIds.remove(messageId);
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
            updateChatLastMessageFromLine(m_chatModel, line, m_currentChatId, &m_chatCacheLines);
        }
        bool messageForumOk = false;
        const qint64 messageForumTopicId = jsonIntegerValue(line, QString::fromLatin1("forum_topic_id"), &messageForumOk);
        const QString messageForumTopicIdText = messageForumOk && messageForumTopicId > 0
                ? QString::number(messageForumTopicId) : QString();
        const bool currentMessageLine = isMessageEventLine(line)
                && messageLineChatOk
                && QString::number(messageLineChatId) == m_currentChatId
                && (m_currentForumTopicId.isEmpty()
                        || messageForumTopicIdText == m_currentForumTopicId);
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
            if ((mediaType == QString::fromLatin1("photo")
                        || mediaType == QString::fromLatin1("sticker"))
                    && !mediaFileIdText.isEmpty()
                    && !m_requestedMediaFileIds.contains(mediaFileIdText)
                    && m_backend && m_backend->state() != QProcess::NotRunning) {
                const QString command = QString("download %1\n").arg(mediaFileIdText);
                m_backend->write(command.toLocal8Bit());
                m_requestedMediaFileIds.insert(mediaFileIdText);
                appendLog(QString("async send command: download %1 (message photo)").arg(mediaFileIdText));
            }
            bool senderPhotoOk = false;
            const qint64 senderPhotoSmallId = jsonIntegerValue(line, QString::fromLatin1("sender_photo_small_id"), &senderPhotoOk);
            const QString senderPhotoIdText = senderPhotoOk && senderPhotoSmallId > 0 ? QString::number(senderPhotoSmallId) : QString();
            if (!senderPhotoIdText.isEmpty() && !m_requestedPhotoFileIds.contains(senderPhotoIdText)
                    && m_backend && m_backend->state() != QProcess::NotRunning) {
                const QString command = QString("downloadp %1\n").arg(senderPhotoIdText);
                m_backend->write(command.toLocal8Bit());
                m_requestedPhotoFileIds.insert(senderPhotoIdText);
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
                    if (m_currentForumTopicId.isEmpty() && m_messageCacheWriteTimer) {
                        m_messageCacheWriteTimer->stop();
                    }
                    if (m_currentForumTopicId.isEmpty()) {
                        writeMessageCacheFromModel(m_messageModel, m_currentChatId, &m_olderCacheLines);
                    }
                    setStatusText(QString("Loaded %1 messages.").arg(m_messageCount));
                    markCurrentChatRead();
                } else {
                    setStatusText(QString::fromLatin1("No messages in this chat yet."));
                }
                applyOutboxReadUpTo(m_outboxMaxIds.value(m_currentChatId));
                emit messageCountChanged();
                ++m_messageRevision;
                emit messageRevisionChanged();
                if (m_olderLoadPending) {
                    m_olderLoadPending = false;
                    m_olderLoadInserted = m_messageModel->size() - m_olderLoadAnchorCount;
                    ++m_olderLoadTick;
                    emit olderLoadTickChanged();
                    appendLog(QString::fromLatin1("older load from server chat=%1 inserted=%2")
                            .arg(m_currentChatId).arg(m_olderLoadInserted));
                }
            }
            continue;
        }

        if (line.contains(QString::fromLatin1("\"type\":\"chat_removed\""))
                || line.contains(QString::fromLatin1("\"type\":\"chat_deleted\""))) {
            bool chatOk = false;
            const qint64 chatId = jsonIntegerValue(line, QString::fromLatin1("chat_id"), &chatOk);
            if (chatOk && chatId != 0) {
                removeChatFromList(QString::number(chatId));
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
    flushPendingNotifications();
}
