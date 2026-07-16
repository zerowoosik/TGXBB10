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
#include <QFileInfo>
#include <QCryptographicHash>
#include <QList>
#include <QMap>
#include <QProcess>
#include <QStringList>
#include <QTextStream>
#include <QTime>
#include <QTimer>
#include <QUrl>
#include <QVariant>
#include <QVariantMap>
#include <QtGui/QImage>

using namespace bb::cascades;

namespace {
const char *kExportLogDir = "/accounts/1000/shared/documents";

const int kMediaThumbSize = 96;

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

int insertMessageRowChronological(ArrayDataModel *model, const QVariantMap &row)
{
    if (!model) {
        return 0;
    }

    // The model is kept sorted by (date, id), so binary-search the insertion
    // point (first row that sorts after the new one) instead of the previous
    // full forward scan — history loads insert one row at a time.
    int lo = 0;
    int hi = model->size();
    while (lo < hi) {
        const int mid = lo + (hi - lo) / 2;
        if (messageRowComesAfter(model->value(mid).toMap(), row)) {
            hi = mid;
        } else {
            lo = mid + 1;
        }
    }
    model->insert(lo, QVariant(row));
    return lo;
}

// Pinned chats sort above everything else; within each group, newest first.
// The pin offset dwarfs any unix timestamp.
qint64 chatRowSortValue(const QVariantMap &row)
{
    const qint64 date = row.value(QString::fromLatin1("dateValue")).toLongLong();
    return row.value(QString::fromLatin1("pinned")).toBool()
            ? date + (Q_INT64_C(1) << 42) : date;
}

int newestChatInsertIndex(ArrayDataModel *model, qint64 rowSortValue)
{
    if (!model) {
        return 0;
    }

    for (int i = 0; i < model->size(); ++i) {
        const QVariantMap existing = model->value(i).toMap();
        if (chatRowSortValue(existing) < rowSortValue) {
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
    const qint64 rowSortValue = chatRowSortValue(row);
    bool inserted = true;
    if (!chatId.isEmpty()) {
        for (int i = 0; i < model->size(); ++i) {
            const QVariantMap existing = model->value(i).toMap();
            if (existing.value(QString::fromLatin1("chatId")).toString() == chatId) {
                if (existing == row) {
                    return false;
                }
                // If the updated row keeps its position, replace in place —
                // remove+insert resets list focus and stutters the trackpad
                // highlight on Q-series devices.
                const qint64 prevSort = i > 0
                        ? chatRowSortValue(model->value(i - 1).toMap())
                        : Q_INT64_C(0x7fffffffffffffff);
                const qint64 nextSort = i < model->size() - 1
                        ? chatRowSortValue(model->value(i + 1).toMap())
                        : Q_INT64_C(-0x7fffffffffffffff);
                if (prevSort >= rowSortValue && rowSortValue >= nextSort) {
                    model->replace(i, QVariant(row));
                    return false;
                }
                model->removeAt(i);
                inserted = false;
                break;
            }
        }
    }

    model->insert(newestChatInsertIndex(model, rowSortValue), QVariant(row));
    return inserted;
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
    const QString cacheDirPath = mediaThumbCacheDir();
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

void appendSeenMessageId(QSet<QString> *seenIds, const QString &messageId)
{
    if (!seenIds || messageId.trimmed().isEmpty() || seenIds->contains(messageId)) {
        return;
    }
    seenIds->insert(messageId);
}

void appendSeenMessageIdsForRow(QSet<QString> *seenIds, const QVariantMap &row)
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
    if (trimmed.startsWith(QString::fromLatin1("[message"))
            && trimmed.endsWith(QLatin1Char(']'))
            && !trimmed.contains(QLatin1Char(' '))) {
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
        if (contentType == QString::fromLatin1("messageAnimatedEmoji")) {
            return QString::fromUtf8("😀");
        }
        if (contentType == QString::fromLatin1("messageSticker")) {
            return QString::fromUtf8("[스티커]");
        }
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
    // Fresh backend text (not a placeholder) is authoritative over stale cached text.
    const bool incomingTextAuthoritative = !incomingText.isEmpty()
            && incomingText != contentType
            && !isMediaFallbackText(incomingText, mediaType, fileName);
    const QString incomingReactions = jsonStringValue(line, QString::fromLatin1("reactions"));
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
        if (!incomingText.isEmpty() && incomingText != existingText
                && (existingText.trimmed().isEmpty()
                    || isMediaFallbackText(existingText, mediaType, fileName)
                    || (directMessage && incomingTextAuthoritative))) {
            row.insert(QString::fromLatin1("text"), incomingText);
            changed = true;
        } else if (incomingText.isEmpty()
                && (mediaType == QString::fromLatin1("photo") || mediaType == QString::fromLatin1("document"))
                && isMediaFallbackText(existingText, mediaType, fileName)) {
            row.insert(QString::fromLatin1("text"), QString());
            changed = true;
        }

        if (directMessage && !incomingReactions.isEmpty()
                && row.value(QString::fromLatin1("reactionsText")).toString() != incomingReactions) {
            row.insert(QString::fromLatin1("reactionsText"), incomingReactions);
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
    if (row.value(QString::fromLatin1("readByPeer")).toBool()) {
        line += QString::fromLatin1(",\"read_by_peer\":true");
    }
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
    const QString reactionsText = row.value(QString::fromLatin1("reactionsText")).toString();
    if (!reactionsText.isEmpty()) {
        line += QString::fromLatin1(",\"reactions\":\"") + jsonEscapedFull(reactionsText) + QString::fromLatin1("\"");
    }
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
    const QString inlineKb = row.value(QString::fromLatin1("inlineKb")).toString();
    if (!inlineKb.isEmpty()) {
        line += QString::fromLatin1(",\"inline_kb\":\"") + jsonEscapedFull(inlineKb) + QString::fromLatin1("\"");
    }
    line += QString::fromLatin1("}");
    return line;
}
}

// Decode the wrapper's flat inline-keyboard string (rows ';', buttons ',',
// fields ':' as "kind:textB64:token") into a FLAT QVariantList of
// {text, kind, data} maps — one entry per button in reading order. Cascades
// QML has no Repeater, so the delegate renders these into fixed slots (one
// button per row); horizontal grouping within a keyboard row is not kept.
QVariantList parseInlineKeyboard(const QString &encoded)
{
    QVariantList buttonsFlat;
    if (encoded.isEmpty()) {
        return buttonsFlat;
    }
    const QStringList rowParts = encoded.split(QLatin1Char(';'), QString::SkipEmptyParts);
    for (int r = 0; r < rowParts.count(); ++r) {
        const QStringList btnParts = rowParts.at(r).split(QLatin1Char(','), QString::SkipEmptyParts);
        for (int b = 0; b < btnParts.count(); ++b) {
            const QStringList fields = btnParts.at(b).split(QLatin1Char(':'));
            if (fields.count() < 2) {
                continue;
            }
            const QString kind = fields.at(0);
            const QString text = QString::fromUtf8(
                    QByteArray::fromBase64(fields.at(1).toLatin1()));
            const QString token = fields.count() >= 3 ? fields.at(2) : QString();
            QVariantMap button;
            button.insert(QString::fromLatin1("text"), text);
            button.insert(QString::fromLatin1("kind"), kind);
            if (kind == QString::fromLatin1("c")) {
                // callback: keep the base64 payload as-is to send straight back
                button.insert(QString::fromLatin1("data"), token);
            } else {
                button.insert(QString::fromLatin1("data"),
                        QString::fromUtf8(QByteArray::fromBase64(token.toLatin1())));
            }
            buttonsFlat.append(button);
        }
    }
    return buttonsFlat;
}

const char *kLogDir = "/accounts/1000/shared/misc/TGXBB10";

const char *kLogPath = "/accounts/1000/shared/misc/TGXBB10/tdlib_smoke.log";

const char *kExportLogPath = "/accounts/1000/shared/documents/tdlib_smoke.log";

const char *kChatCachePath = "/accounts/1000/shared/misc/TGXBB10/chat_cache.jsonl";

const char *kAvatarSourceCachePath = "/accounts/1000/shared/misc/TGXBB10/avatar_sources.tsv";

const int kMaxAlbumItems = 10;

// How many of the newest cached messages go into the model when a chat opens
// (the rest wait in m_olderCacheLines), and how many messages each scroll-to-
// top load pulls in — from that older-line list first, then from the server.
const int kMessageCacheTailRows = 50;

const int kOlderPageRows = 15;

QString messageCachePathForChat(const QString &chatId)
{
    const QByteArray digest = QCryptographicHash::hash(chatId.toUtf8(), QCryptographicHash::Md5).toHex();
    return QString::fromLatin1(kLogDir) + QString::fromLatin1("/message_cache_")
            + QString::fromLatin1(digest.constData()) + QString::fromLatin1(".jsonl");
}

QString mediaCacheRoot()
{
    // Downloaded media, avatars and thumbnails live in the app's PRIVATE
    // sandbox (<sandbox>/data/media), never under /accounts/1000/shared/, so
    // the BB10 media library does not index them into the photo album. Logs,
    // the TDLib database and the jsonl caches stay in kLogDir (shared/misc)
    // because they are not images and are handy to pull for debugging.
    static QString cached;
    if (cached.isEmpty()) {
        // Keep "TGXBB10" in the path: the wrapper's host check requires the
        // files_directory to contain that token before it will run.
        cached = QDir::currentPath() + QString::fromLatin1("/data/TGXBB10-media");
        QDir().mkpath(cached);
    }
    return cached;
}

QString tdlibFilesDir()
{
    return mediaCacheRoot() + QString::fromLatin1("/tdlib-files");
}

QString tdlibDbDir()
{
    // TDLib stores profile photos under the database directory, so this has to
    // be private too or they land in the gallery. Prefer the private location;
    // fall back to the old shared one if the migration hasn't/couldn't move it
    // (never point at an empty new dir when a populated old dir exists — that
    // would look like a logout). "TGXBB10" stays in the path for the wrapper's
    // host check.
    const QString priv = QDir::currentPath() + QString::fromLatin1("/data/TGXBB10-db");
    if (QFileInfo(priv).exists()) {
        return priv;
    }
    const QString legacy = QString::fromLatin1(kLogDir) + QString::fromLatin1("/tdlib-db");
    if (QFileInfo(legacy).exists()) {
        return legacy;
    }
    return priv;
}

void migrateSharedDbDir()
{
    const QString legacy = QString::fromLatin1(kLogDir) + QString::fromLatin1("/tdlib-db");
    const QString priv = QDir::currentPath() + QString::fromLatin1("/data/TGXBB10-db");
    if (QFileInfo(priv).exists()) {
        // Already migrated; drop any stale shared copy so its profile_photos
        // stop polluting the gallery.
        if (QFileInfo(legacy).exists()) {
            removePathRecursively(legacy);
        }
        return;
    }
    if (!QFileInfo(legacy).exists()) {
        return;  // fresh install — the DB will be created directly in private
    }
    // shared and appdata are the same filesystem (/dev/emmc/user0), so this is
    // an atomic move that preserves the login DB (db.sqlite + td.binlog).
    QDir().mkpath(QFileInfo(priv).absolutePath());
    if (QDir().rename(legacy, priv)) {
        appendLog(QString::fromLatin1("tdlib-db migrated to private sandbox: %1").arg(priv));
    } else {
        // Move failed — keep using the shared DB (tdlibDbDir() falls back), so
        // login is never lost; profile photos stay in shared as before.
        appendLog(QString::fromLatin1("tdlib-db migration failed, keeping shared location"));
    }
}

QString avatarCacheDir()
{
    return mediaCacheRoot() + QString::fromLatin1("/avatars");
}

QString mediaThumbCacheDir()
{
    return mediaCacheRoot() + QString::fromLatin1("/media-thumbs");
}

void migrateSharedMediaDirs()
{
    // One-time cleanup: earlier builds wrote downloaded photos, avatars and
    // thumbnails under /accounts/1000/shared/, where they polluted the photo
    // album. Delete those old copies so the gallery is cleaned up; TDLib
    // re-downloads media on demand into the private location.
    static const char *legacyDirs[] = { "/tdlib-files", "/avatars", "/media-thumbs" };
    for (unsigned int i = 0; i < sizeof(legacyDirs) / sizeof(legacyDirs[0]); ++i) {
        const QString legacy = QString::fromLatin1(kLogDir) + QString::fromLatin1(legacyDirs[i]);
        if (QFileInfo(legacy).exists()) {
            removePathRecursively(legacy);
        }
    }
}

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

void ensureLogDir()
{
    static bool done = false;
    if (done) {
        return;
    }
    QString ignoredError;
    ensureAppDataDir(&ignoredError);
    QDir().mkpath(QString::fromLatin1(kExportLogDir));
    done = true;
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

namespace {
QFile *g_appLogFile = 0;
QFile *g_exportLogFile = 0;

// Everything runs on the UI thread, so per-line open/close of both log files
// was a measurable stall during history loads. Keep the handles open instead;
// resetLogs() calls closeAppLogFiles() before it unlinks the files.
void appendLogToOpenFile(QFile **slot, const char *path, const QByteArray &utf8Line)
{
    if (!*slot) {
        *slot = new QFile(QString::fromLatin1(path));
    }
    if (!(*slot)->isOpen()
            && !(*slot)->open(QIODevice::Append | QIODevice::Text)) {
        return;
    }
    (*slot)->write(utf8Line);
    (*slot)->write("\n", 1);
    (*slot)->flush();
}
}

void closeAppLogFiles()
{
    if (g_appLogFile && g_appLogFile->isOpen()) {
        g_appLogFile->close();
    }
    if (g_exportLogFile && g_exportLogFile->isOpen()) {
        g_exportLogFile->close();
    }
}

bool uiTraceEnabled()
{
    // touch /accounts/1000/shared/misc/TGXBB10/ui_trace.on (and relaunch the
    // app) to re-enable the per-row MSG_*/UI_EVENT debug logs; they cost
    // hundreds of writes per chat open, so they are off by default.
    static int cached = -1;
    if (cached < 0) {
        cached = QFile::exists(QString::fromLatin1(kLogDir)
                + QString::fromLatin1("/ui_trace.on")) ? 1 : 0;
    }
    return cached == 1;
}

void appendLog(const QString &line)
{
    ensureLogDir();
    const QByteArray utf8Line = line.toUtf8();
    appendLogToOpenFile(&g_appLogFile, kLogPath, utf8Line);
    appendLogToOpenFile(&g_exportLogFile, kExportLogPath, utf8Line);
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

bool jsonBoolValue(const QString &line, const QString &key, bool defaultValue)
{
    const int pos = jsonValueOffset(line, key);
    if (pos < 0) {
        return defaultValue;
    }
    return line.mid(pos, 4) == QString::fromLatin1("true");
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

#ifndef QT_NO_DEBUG
QString debugBoolText(bool value)
{
    return value ? QString::fromLatin1("yes") : QString::fromLatin1("no");
}

#endif
namespace {
void applyMessageGroupMarkerAt(ArrayDataModel *model, int i)
{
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
        return;
    }
#ifndef QT_NO_DEBUG
    if (uiTraceEnabled()) {
        appendLog(QString::fromLatin1("MSG_MARKER row=%1 id=%2 senderKey=%3 showName=%4 showAvatar=%5")
                .arg(i)
                .arg(row.value(QString::fromLatin1("messageId")).toString())
                .arg(messageRowSenderKey(row))
                .arg(debugBoolText(showSenderName))
                .arg(debugBoolText(showAvatar)));
    }
#endif
    row.insert(QString::fromLatin1("showSenderAvatar"), showAvatar);
    row.insert(QString::fromLatin1("showSenderName"), showSenderName);
    model->replace(i, QVariant(row));
}
}

void updateMessageGroupMarkers(ArrayDataModel *model)
{
    if (!model) {
        return;
    }

    for (int i = 0; i < model->size(); ++i) {
        applyMessageGroupMarkerAt(model, i);
    }
}

void updateMessageGroupMarkersAround(ArrayDataModel *model, int index)
{
    if (!model) {
        return;
    }

    // A row's markers depend only on itself and the row after it, so an
    // insertion at `index` can only change rows index-1 and index. The full
    // recompute above stays for bulk edits (deletes, sender renames).
    for (int i = index - 1; i <= index; ++i) {
        if (i >= 0 && i < model->size()) {
            applyMessageGroupMarkerAt(model, i);
        }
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

QString chatEventIdText(const QString &line)
{
    bool idOk = false;
    const qint64 chatId = jsonIntegerValue(line, QString::fromLatin1("id"), &idOk);
    return idOk ? QString::number(chatId) : QString();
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

QString photoThumbSourceKey(int index)
{
    return QString::fromLatin1("photoThumbSource%1").arg(index);
}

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

QString chatRowToEventLine(const QVariantMap &row)
{
    QString line = QString::fromLatin1("{\"type\":\"chat\"");
    line += QString::fromLatin1(",\"id\":") + jsonNumberOrZero(row.value(QString::fromLatin1("chatId")).toString());
    line += QString::fromLatin1(",\"title\":\"")
            + jsonEscapedFull(row.value(QString::fromLatin1("title")).toString()) + QString::fromLatin1("\"");
    line += QString::fromLatin1(",\"last_text\":\"")
            + jsonEscapedFull(row.value(QString::fromLatin1("lastText")).toString()) + QString::fromLatin1("\"");
    line += QString::fromLatin1(",\"last_date\":")
            + QString::number(row.value(QString::fromLatin1("dateValue")).toLongLong());
    const QString unreadText = row.value(QString::fromLatin1("unreadText")).toString().trimmed();
    line += QString::fromLatin1(",\"unread_count\":")
            + (unreadText.isEmpty() ? QString::fromLatin1("0") : unreadText);
    line += QString::fromLatin1(",\"chat_type\":\"")
            + jsonEscapedFull(row.value(QString::fromLatin1("chatType")).toString()) + QString::fromLatin1("\"");
    line += QString::fromLatin1(",\"muted\":")
            + (row.value(QString::fromLatin1("muted")).toBool() ? QString::fromLatin1("true") : QString::fromLatin1("false"));
    line += QString::fromLatin1(",\"last_outgoing\":")
            + (row.value(QString::fromLatin1("lastOutgoing")).toBool() ? QString::fromLatin1("true") : QString::fromLatin1("false"));
    line += QString::fromLatin1(",\"is_forum\":")
            + (row.value(QString::fromLatin1("isForum")).toBool() ? QString::fromLatin1("true") : QString::fromLatin1("false"));
    const QString photoSmallId = row.value(QString::fromLatin1("photoSmallId")).toString().trimmed();
    if (!photoSmallId.isEmpty()) {
        line += QString::fromLatin1(",\"photo_small_id\":") + jsonNumberOrZero(photoSmallId);
    }
    line += QString::fromLatin1("}");
    return line;
}

int updateChatLastMessageFromLine(ArrayDataModel *model, const QString &line, const QString &currentChatId,
        QMap<QString, QString> *cacheLines)
{
    if (!model || !isMessageEventLine(line)) {
        return 0;
    }

    bool chatOk = false;
    const qint64 chatId = jsonIntegerValue(line, QString::fromLatin1("chat_id"), &chatOk);
    const QString chatIdText = chatOk ? QString::number(chatId) : QString();
    if (chatIdText.isEmpty()) {
        return 0;
    }

    int rowIndex = -1;
    QVariantMap row;
    for (int i = 0; i < model->size(); ++i) {
        const QVariantMap candidate = model->value(i).toMap();
        if (candidate.value(QString::fromLatin1("chatId")).toString() == chatIdText) {
            row = candidate;
            rowIndex = i;
            break;
        }
    }
    if (rowIndex < 0) {
        return 0;
    }

    QString contentType = jsonStringValue(line, QString::fromLatin1("content_type"));
    if (contentType.isEmpty()) {
        contentType = jsonStringValue(line, QString::fromLatin1("@type"));
    }
    const QString mediaType = jsonStringValue(line, QString::fromLatin1("media_type"));
    const QString fileName = jsonStringValue(line, QString::fromLatin1("file_name"));
    QString text = normalizedMessageTextForLine(line, mediaType, contentType, fileName);
    if (text.isEmpty()) {
        text = QString::fromLatin1("[message]");
    }

    bool dateOk = false;
    const qint64 date = jsonIntegerValue(line, QString::fromLatin1("date"), &dateOk);
    const bool outgoing = jsonBoolValue(line, QString::fromLatin1("outgoing"),
            jsonBoolValue(line, QString::fromLatin1("is_outgoing")));
    const bool currentChat = chatIdText == currentChatId;

    row.insert(QString::fromLatin1("lastText"), text);
    if (dateOk && date > 0) {
        row.insert(QString::fromLatin1("dateText"), formatChatDate(date));
        row.insert(QString::fromLatin1("dateValue"), date);
    }
    row.insert(QString::fromLatin1("lastOutgoing"), outgoing);
    if (currentChat) {
        row.insert(QString::fromLatin1("unreadText"), QString());
    } else if (!outgoing) {
        bool unreadNumberOk = false;
        int unread = row.value(QString::fromLatin1("unreadText")).toString().toInt(&unreadNumberOk);
        row.insert(QString::fromLatin1("unreadText"), QString::number((unreadNumberOk ? unread : 0) + 1));
    }

    model->removeAt(rowIndex);
    model->insert(newestChatInsertIndex(model, row.value(QString::fromLatin1("dateValue")).toLongLong()), QVariant(row));
    if (cacheLines) {
        cacheLines->insert(chatIdText, chatRowToEventLine(row));
    }
    return 1;
}

bool appendChatRowFromLine(ArrayDataModel *model, const QString &line, QSet<QString> *seenIds,
        const QMap<QString, QString> *photoFileSources)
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
    const QString draft = jsonStringValue(line, QString::fromLatin1("draft"));
    if (!draft.isEmpty()) {
        lastText = QString::fromUtf8("초안: %1").arg(draft);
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
    const bool deletedAccount = jsonBoolValue(line, QString::fromLatin1("deleted_account"));
    QString avatarSource;
    if (photoFileSources && !photoSmallIdText.isEmpty()) {
        avatarSource = photoFileSources->value(photoSmallIdText);
    }
    if (avatarSource.isEmpty() && !deletedAccount && title == QString::fromLatin1("Telegram")) {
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
    row.insert(QString::fromLatin1("avatarInitials"),
            deletedAccount ? QString::fromUtf8("✕") : avatarInitials(title));
    row.insert(QString::fromLatin1("avatarCircleSource"),
            deletedAccount ? QString() : avatarCircleSourceForText(title));
    row.insert(QString::fromLatin1("deletedAccount"), deletedAccount);
    row.insert(QString::fromLatin1("muted"), muted);
    row.insert(QString::fromLatin1("lastOutgoing"), lastOutgoing);
    row.insert(QString::fromLatin1("isForum"), jsonBoolValue(line, QString::fromLatin1("is_forum"), false));
    row.insert(QString::fromLatin1("pinned"), jsonBoolValue(line, QString::fromLatin1("pinned"), false));
    row.insert(QString::fromLatin1("draft"), draft);

    const bool inserted = upsertChatRowNewestFirst(model, row);
    if (seenIds && !chatIdText.isEmpty() && !seenIds->contains(chatIdText)) {
        seenIds->insert(chatIdText);
    }
    return inserted;
}

bool appendForumTopicRowFromLine(ArrayDataModel *model, const QString &line)
{
    if (!model || !line.contains(QString::fromLatin1("\"type\":\"forum_topic\""))) {
        return false;
    }

    bool chatOk = false;
    const qint64 chatId = jsonIntegerValue(line, QString::fromLatin1("chat_id"), &chatOk);
    bool topicOk = false;
    const qint64 topicId = jsonIntegerValue(line, QString::fromLatin1("forum_topic_id"), &topicOk);
    if (!chatOk || !topicOk || topicId <= 0) {
        return false;
    }

    QString title = jsonStringValue(line, QString::fromLatin1("title"));
    if (title.isEmpty()) {
        title = QString::fromLatin1("Topic");
    }
    QString lastText = jsonStringValue(line, QString::fromLatin1("last_text"));
    if (lastText.isEmpty()) {
        lastText = QString::fromUtf8("메시지 없음");
    }
    bool dateOk = false;
    const qint64 lastDate = jsonIntegerValue(line, QString::fromLatin1("last_date"), &dateOk);
    bool unreadOk = false;
    const qint64 unread = jsonIntegerValue(line, QString::fromLatin1("unread_count"), &unreadOk);

    QVariantMap row;
    row.insert(QString::fromLatin1("chatId"), QString::number(chatId));
    row.insert(QString::fromLatin1("forumTopicId"), QString::number(topicId));
    row.insert(QString::fromLatin1("title"), title);
    row.insert(QString::fromLatin1("lastText"), lastText);
    row.insert(QString::fromLatin1("dateText"), dateOk && lastDate > 0 ? formatChatDate(lastDate) : QString());
    row.insert(QString::fromLatin1("dateValue"), dateOk ? lastDate : 0);
    row.insert(QString::fromLatin1("unreadText"), unreadOk && unread > 0 ? QString::number(unread) : QString());
    row.insert(QString::fromLatin1("isGeneral"), jsonBoolValue(line, QString::fromLatin1("is_general"), false));
    row.insert(QString::fromLatin1("isClosed"), jsonBoolValue(line, QString::fromLatin1("is_closed"), false));
    row.insert(QString::fromLatin1("isHidden"), jsonBoolValue(line, QString::fromLatin1("is_hidden"), false));
    row.insert(QString::fromLatin1("isPinned"), jsonBoolValue(line, QString::fromLatin1("is_pinned"), false));
    row.insert(QString::fromLatin1("avatarInitials"), avatarInitials(title));
    row.insert(QString::fromLatin1("avatarCircleSource"), avatarCircleSourceForText(title));

    for (int i = 0; i < model->size(); ++i) {
        QVariantMap existing = model->value(i).toMap();
        if (existing.value(QString::fromLatin1("chatId")).toString() == row.value(QString::fromLatin1("chatId")).toString()
                && existing.value(QString::fromLatin1("forumTopicId")).toString() == row.value(QString::fromLatin1("forumTopicId")).toString()) {
            if (existing == row) {
                return false;
            }
            model->replace(i, QVariant(row));
            return false;
        }
    }

    model->append(QVariant(row));
    return true;
}

int loadChatCacheIntoModel(ArrayDataModel *model, QSet<QString> *seenIds, QMap<QString, QString> *cacheLines,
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

void writeMessageCacheFromModel(ArrayDataModel *model, const QString &chatId,
        const QStringList *olderCacheLines)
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
    // Cached lines older than anything in the model come first so scrollback
    // survives even though only the tail of the cache was loaded on open.
    if (olderCacheLines) {
        for (int i = 0; i < olderCacheLines->count(); ++i) {
            file.write(olderCacheLines->at(i).toUtf8());
            file.write("\n");
            ++written;
        }
    }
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

namespace {
// TDLib service messages ("~님이 그룹을 만들었습니다" 등) render as a plain
// centered line instead of a chat bubble.
bool isServiceMessageContentType(const QString &contentType)
{
    return contentType == QString::fromLatin1("messageBasicGroupChatCreate")
            || contentType == QString::fromLatin1("messageSupergroupChatCreate")
            || contentType == QString::fromLatin1("messageChatChangeTitle")
            || contentType == QString::fromLatin1("messageChatChangePhoto")
            || contentType == QString::fromLatin1("messageChatDeletePhoto")
            || contentType == QString::fromLatin1("messageChatAddMembers")
            || contentType == QString::fromLatin1("messageChatJoinByLink")
            || contentType == QString::fromLatin1("messageChatDeleteMember")
            || contentType == QString::fromLatin1("messageChatUpgradeTo")
            || contentType == QString::fromLatin1("messageChatUpgradeFrom")
            || contentType == QString::fromLatin1("messagePinMessage")
            || contentType == QString::fromLatin1("messageContactRegistered")
            || contentType == QString::fromLatin1("messageChatSetTheme")
            || contentType == QString::fromLatin1("messageChatSetMessageAutoDeleteTime")
            || contentType == QString::fromLatin1("messageForumTopicCreated")
            || contentType == QString::fromLatin1("messageForumTopicEdited")
            || contentType == QString::fromLatin1("messageVideoChatStarted")
            || contentType == QString::fromLatin1("messageVideoChatEnded")
            || contentType == QString::fromLatin1("messageInviteVideoChatParticipants")
            || contentType == QString::fromLatin1("messageCustomServiceAction");
}
}

bool appendMessageRowFromLine(ArrayDataModel *model, const QString &line, const QString &currentChatId,
        QSet<QString> *seenIds, bool chronological, const QMap<QString, QString> *photoFileSources,
        const QMap<QString, QString> *mediaFileSources)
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
    row.insert(QString::fromLatin1("serviceMessage"), isServiceMessageContentType(contentType));
    const QString inlineKb = jsonStringValue(line, QString::fromLatin1("inline_kb"));
    row.insert(QString::fromLatin1("inlineKb"), inlineKb);
    row.insert(QString::fromLatin1("inlineButtons"), parseInlineKeyboard(inlineKb));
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
    row.insert(QString::fromLatin1("readByPeer"),
            jsonBoolValue(line, QString::fromLatin1("read_by_peer"), false));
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
    row.insert(QString::fromLatin1("reactionsText"), jsonStringValue(line, QString::fromLatin1("reactions")));
    readCachedAlbumFields(&row, line);

#ifndef QT_NO_DEBUG
    if (uiTraceEnabled()) {
        appendLog(QString::fromLatin1("MSG_ROW_PARSE id=%1 date=%2 out=%3 senderKey=%4 sender=\"%5\" photoId=%6 chronological=%7")
                .arg(messageIdText)
                .arg(dateOk ? date : 0)
                .arg(debugBoolText(outgoing))
                .arg(senderKey)
                .arg(sender.left(80))
                .arg(senderPhotoSmallIdText)
                .arg(debugBoolText(chronological)));
    }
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

    int insertedAt;
    if (chronological) {
        insertedAt = insertMessageRowChronological(model, row);
    } else {
        insertedAt = model->size();
        model->append(QVariant(row));
    }
    appendSeenMessageIdsForRow(seenIds, row);
    updateMessageGroupMarkersAround(model, insertedAt);
    return true;
}

int loadMessageCacheIntoModel(ArrayDataModel *model, const QString &chatId, QSet<QString> *seenIds,
        const QMap<QString, QString> *photoFileSources, const QMap<QString, QString> *mediaFileSources,
        QStringList *olderCacheLines, int maxRows)
{
    if (olderCacheLines) {
        olderCacheLines->clear();
    }
    if (!model || chatId.trimmed().isEmpty()) {
        return 0;
    }

    QFile file(messageCachePathForChat(chatId));
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return 0;
    }

    QTime timer;
    timer.start();
    QStringList lines;
    while (!file.atEnd()) {
        const QByteArray bytes = file.readLine();
        const QString line = QString::fromUtf8(bytes.constData(), bytes.size()).trimmed();
        if (!line.isEmpty()) {
            lines.append(line);
        }
    }

    // Only the newest maxRows go into the model so the chat opens instantly;
    // the earlier lines stay queued (ascending) for scroll-up paging.
    int firstModelLine = 0;
    if (olderCacheLines && maxRows > 0 && lines.count() > maxRows) {
        firstModelLine = lines.count() - maxRows;
        for (int i = 0; i < firstModelLine; ++i) {
            olderCacheLines->append(lines.at(i));
        }
    }

    int loaded = 0;
    for (int i = firstModelLine; i < lines.count(); ++i) {
        if (appendMessageRowFromLine(model, lines.at(i), chatId, seenIds, true,
                photoFileSources, mediaFileSources)) {
            ++loaded;
        }
    }
    if (loaded > 0) {
        appendLog(QString::fromLatin1("message cache load chat=%1 count=%2 queued_older=%3 elapsed_ms=%4")
                .arg(chatId).arg(loaded)
                .arg(olderCacheLines ? olderCacheLines->count() : 0)
                .arg(timer.elapsed()));
    }
    return loaded;
}

void ApplicationUI::scheduleMessageCacheWrite()
{
    if (m_currentChatId.isEmpty() || !m_currentForumTopicId.isEmpty() || !m_messageCacheWriteTimer) {
        return;
    }
    m_messageCacheWriteTimer->start();
}

void ApplicationUI::onMessageCacheFlush()
{
    if (!m_currentChatId.isEmpty() && m_currentForumTopicId.isEmpty()) {
        writeMessageCacheFromModel(m_messageModel, m_currentChatId, &m_olderCacheLines);
    }
}

QString ApplicationUI::clearCachedData()
{
    ensureLogDir();

    int removed = 0;
    removed += removeFileIfPresent(QString::fromLatin1(kChatCachePath));
    removed += removeFileIfPresent(QString::fromLatin1(kAvatarSourceCachePath));
    removed += removeFilesMatching(QString::fromLatin1(kLogDir),
            QStringList() << QString::fromLatin1("message_cache_*.jsonl"));
    removed += removeDirectoryTree(avatarCacheDir());
    removed += removeDirectoryTree(mediaThumbCacheDir());
    removed += removeDirectoryTree(tdlibFilesDir());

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
