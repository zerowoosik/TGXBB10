/*
 * Copyright (c) 2011-2015 BlackBerry Limited.
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 */

#ifndef APP_INTERNAL_HPP_
#define APP_INTERNAL_HPP_

#include <QMap>
#include <QProcess>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QVariant>
#include <QVariantList>
#include <QVariantMap>

namespace bb
{
    namespace cascades
    {
        class ArrayDataModel;
    }
}

using bb::cascades::ArrayDataModel;

// Shared file-scope constants and helpers moved out of the former
// applicationui.cpp anonymous namespace. Each is defined exactly once
// in the .cpp file noted below.

// --- shared constants defined in app_cache.cpp ---
extern const char *kLogDir;
extern const char *kLogPath;
extern const char *kExportLogPath;
extern const char *kChatCachePath;
extern const char *kAvatarSourceCachePath;
extern const int kMaxAlbumItems;
extern const int kMessageCacheTailRows;
extern const int kOlderPageRows;

// --- shared constants defined in app_auth.cpp ---
extern const char *kBackendEventsPath;

// --- shared constants defined in applicationui.cpp ---
extern const int kBackendPollActiveMs;

// --- shared helpers defined in app_cache.cpp ---
bool ensureAppDataDir(QString *error);
void ensureLogDir();
void appendLogPath(const char *path, const QString &line);
void appendLog(const QString &line);
void closeAppLogFiles();
bool uiTraceEnabled();
bool removePathRecursively(const QString &path);
QString jsonStringValue(const QString &line, const QString &key);
qint64 jsonIntegerValue(const QString &line, const QString &key, bool *ok);
bool jsonBoolValue(const QString &line, const QString &key, bool defaultValue = false);
QString avatarCircleSourceForText(const QString &text);
QString senderColorForText(const QString &text);
QString avatarInitials(const QString &title);
QString messageRowSenderKey(const QVariantMap &row);
#ifndef QT_NO_DEBUG
QString debugBoolText(bool value);
#endif
void updateMessageGroupMarkers(ArrayDataModel *model);
void updateMessageGroupMarkersAround(ArrayDataModel *model, int index);
QVariantList parseInlineKeyboard(const QString &encoded);
bool isChatEventLine(const QString &line);
bool isMessageEventLine(const QString &line);
QString chatEventIdText(const QString &line);
QString localPathFromPathOrSource(const QString &pathOrSource);
bool localPathExistsFromSource(const QString &source);
QString albumMessageIdKey(int index);
QString albumFileIdKey(int index);
QString albumMediaSourceKey(int index);
QString albumMediaLocalPathKey(int index);
QString photoThumbSourceKey(int index);
int normalizedAlbumCount(const QVariantMap &row);
void setAlbumSlot(QVariantMap *row, int index, const QString &messageId, const QString &fileId,
        const QString &mediaSource, const QString &mediaLocalPath);
bool compactAlbumSlots(QVariantMap *row);
bool updateAlbumSlot(QVariantMap *row, int index, const QString &messageId, const QString &fileId,
        const QString &mediaSource, const QString &mediaLocalPath);
int albumSlotIndexForMessage(const QVariantMap &row, const QString &messageId, const QString &fileId);
void loadAvatarSourceCache(QMap<QString, QString> *photoFileSources);
void writeAvatarSourceCache(const QMap<QString, QString> &photoFileSources);
int removeFileIfPresent(const QString &path);
int removeFilesMatching(const QString &dirPath, const QStringList &filters);
int removeDirectoryTree(const QString &path);
int updateChatUnreadText(ArrayDataModel *model, const QString &chatId, const QString &unreadText);
int updateChatLastMessageFromLine(ArrayDataModel *model, const QString &line, const QString &currentChatId,
        QMap<QString, QString> *cacheLines);
bool appendChatRowFromLine(ArrayDataModel *model, const QString &line, QSet<QString> *seenIds,
        const QMap<QString, QString> *photoFileSources = 0);
bool appendForumTopicRowFromLine(ArrayDataModel *model, const QString &line);
int loadChatCacheIntoModel(ArrayDataModel *model, QSet<QString> *seenIds, QMap<QString, QString> *cacheLines,
        const QMap<QString, QString> *photoFileSources);
void writeChatCacheLines(const QMap<QString, QString> &lines);
void writeMessageCacheFromModel(ArrayDataModel *model, const QString &chatId,
        const QStringList *olderCacheLines = 0);
bool appendMessageRowFromLine(ArrayDataModel *model, const QString &line, const QString &currentChatId,
        QSet<QString> *seenIds, bool chronological, const QMap<QString, QString> *photoFileSources = 0,
        const QMap<QString, QString> *mediaFileSources = 0);
int loadMessageCacheIntoModel(ArrayDataModel *model, const QString &chatId, QSet<QString> *seenIds,
        const QMap<QString, QString> *photoFileSources, const QMap<QString, QString> *mediaFileSources,
        QStringList *olderCacheLines = 0, int maxRows = 0);
QString messageCachePathForChat(const QString &chatId);
QString mediaCacheRoot();
QString tdlibFilesDir();
QString tdlibDbDir();
QString avatarCacheDir();
QString mediaThumbCacheDir();
void migrateSharedMediaDirs();
void migrateSharedDbDir();

// --- shared helpers defined in app_auth.cpp ---
QString backendProgramPath();
QStringList backendProgramArguments(const QString &programPath);
QString backendProgramName(const QString &programPath);
void resetLogs();
bool ensureApiEnvironment(QStringList *env, QStringList *loadedKeys);
QString readTextFile(const QString &path);
QString exitStatusName(QProcess::ExitStatus status);
void prepareBackendDataDirs(QString *dbDir, QString *filesDir);
void prepareCommonBackendEnvironment(QStringList *env, const QString &dbDir, const QString &filesDir);
bool packageFilesReady(QStringList *report);
void stopBackend(QProcess *backend);
bool textHasAuthReady(const QString &text);
bool textHasAuthWait(const QString &text);
bool textHasBackendFailure(const QString &text);
QString backendVersionDiagnosticSummary(const QString &text);

// --- shared helpers defined in app_push.cpp ---
QString storedNotificationMode();

#endif /* APP_INTERNAL_HPP_ */
