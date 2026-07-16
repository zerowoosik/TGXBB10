/*
 * Copyright (c) 2011-2015 BlackBerry Limited.
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 * http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#ifndef ApplicationUI_HPP_
#define ApplicationUI_HPP_

#include <QMap>
#include <QObject>
#include <QProcess>
#include <QSet>
#include <QStringList>
#include <QVariantMap>

#include <bb/platform/NotificationError>

class QNetworkAccessManager;
class QNetworkReply;
class QTimer;

namespace bb
{
    namespace cascades
    {
        class ArrayDataModel;
        class LocaleHandler;
    }
}

class QTranslator;

/*!
 * @brief Application UI object
 *
 * Use this object to create and init app UI, to create context objects, to register the new meta types etc.
 */
class ApplicationUI : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool authorized READ authorized NOTIFY authorizedChanged)
    Q_PROPERTY(bool authStateKnown READ authStateKnown NOTIFY authStateKnownChanged)
    Q_PROPERTY(bool hasCachedChats READ hasCachedChats NOTIFY chatCacheReadyChanged)
    Q_PROPERTY(QString statusText READ statusText NOTIFY statusTextChanged)
    Q_PROPERTY(int messageCount READ messageCount NOTIFY messageCountChanged)
    Q_PROPERTY(int messageRevision READ messageRevision NOTIFY messageRevisionChanged)
    Q_PROPERTY(int olderLoadTick READ olderLoadTick NOTIFY olderLoadTickChanged)
    Q_PROPERTY(int uiTick READ uiTick NOTIFY uiTickChanged)
    Q_PROPERTY(int searchResultCount READ searchResultCount NOTIFY searchResultsChanged)
    Q_PROPERTY(int searchMessageCount READ searchMessageCount NOTIFY searchResultsChanged)
    Q_PROPERTY(QString pinnedText READ pinnedText NOTIFY pinnedChanged)
    Q_PROPERTY(QString pinnedMessageId READ pinnedMessageId NOTIFY pinnedChanged)
    Q_PROPERTY(QString smsCodeRequestResult READ smsCodeRequestResult NOTIFY smsCodeRequestResultChanged)
    Q_PROPERTY(QString selfName READ selfName NOTIFY selfInfoChanged)
    Q_PROPERTY(QString selfFirstName READ selfFirstName NOTIFY selfInfoChanged)
    Q_PROPERTY(QString selfLastName READ selfLastName NOTIFY selfInfoChanged)
    Q_PROPERTY(QString selfBio READ selfBio NOTIFY selfInfoChanged)
    Q_PROPERTY(QString selfAvatarSource READ selfAvatarSource NOTIFY selfInfoChanged)
    Q_PROPERTY(QString currentPeerDetail READ currentPeerDetail NOTIFY currentPeerDetailChanged)
public:
    ApplicationUI();
    virtual ~ApplicationUI();
    Q_INVOKABLE QString runTdlibWrapper() const;
    Q_INVOKABLE QString runTdlibSmokeTest() const;
    Q_INVOKABLE QString runBackendVersionDiagnostic();
    Q_INVOKABLE QString requestSmsCode(const QString &phoneNumber) const;
    Q_INVOKABLE QString requestSmsCodeWithApi(const QString &phoneNumber, const QString &apiId, const QString &apiHash) const;
    Q_INVOKABLE void requestSmsCodeAsync(const QString &phoneNumber);
    Q_INVOKABLE void resendAuthCodeAsync();
    Q_INVOKABLE QString submitAuthCode(const QString &code);
    Q_INVOKABLE QString resendAuthCode() const;
    Q_INVOKABLE QString resetLoginData() const;
    Q_INVOKABLE QString logout();
    Q_INVOKABLE bool isAuthorized() const;
    Q_INVOKABLE QString loadChats();
    Q_INVOKABLE void startTelegram();
    Q_INVOKABLE void refreshChats();
    Q_INVOKABLE void openChat(const QString &chatId, const QString &title);
    Q_INVOKABLE void requestChatTopics(const QString &chatId);
    Q_INVOKABLE void openChatTopic(const QString &chatId, const QString &title, const QString &forumTopicId);
    Q_INVOKABLE void requestContacts();
    Q_INVOKABLE QString importDeviceContacts();
    Q_INVOKABLE void searchAccounts(const QString &query);
    Q_INVOKABLE void openPrivateChat(const QString &userId);
    Q_INVOKABLE QString createGroupChat(const QString &title, const QStringList &userIds);
    Q_INVOKABLE QString createChannelChat(const QString &title);
    Q_INVOKABLE QString createSecretChat(const QString &userId);
    Q_INVOKABLE void openSavedMessages();
    Q_INVOKABLE QString uiPreference(const QString &key, const QString &fallback) const;
    Q_INVOKABLE void setUiPreference(const QString &key, const QString &value);
    Q_INVOKABLE void shareInviteText();
    Q_INVOKABLE QString updateProfileName(const QString &firstName, const QString &lastName);
    Q_INVOKABLE QString updateProfileBio(const QString &bio);
    Q_INVOKABLE QString updateProfilePhoto(const QString &pathOrSource);
    Q_INVOKABLE QString storageUsageSummary() const;
    Q_INVOKABLE void closeCurrentChat();
    Q_INVOKABLE void refreshCurrentChat();
    Q_INVOKABLE QString loadOlderMessages();
    Q_INVOKABLE int olderLoadInserted() const;
    Q_INVOKABLE QString sendCurrentChatMessage(const QString &text);
    Q_INVOKABLE QString sendCurrentChatReply(const QString &replyToMessageId, const QString &text);
    Q_INVOKABLE QString editChatMessage(const QString &messageId, const QString &text);
    Q_INVOKABLE QString deleteChatMessage(const QString &messageId, bool forAll);
    Q_INVOKABLE QString forwardChatMessage(const QString &toChatId, const QString &fromChatId, const QString &messageId);
    Q_INVOKABLE QString reactToMessage(const QString &messageId, const QString &emoji);
    Q_INVOKABLE QString tapInlineButton(const QString &messageId, const QString &kind, const QString &data);
    Q_INVOKABLE QString openExternalUrl(const QString &url);
    Q_INVOKABLE QString pinChatMessage(const QString &messageId, bool pin);
    Q_INVOKABLE QString toggleChatPinned(const QString &chatId, bool pinned);
    Q_INVOKABLE void requestSessions();
    Q_INVOKABLE QString terminateSession(const QString &sessionId);
    Q_INVOKABLE QString setTwoFactorPassword(const QString &oldPassword, const QString &newPassword);
    Q_INVOKABLE void saveDraft(const QString &chatId, const QString &text);
    Q_INVOKABLE QString copyToClipboard(const QString &text);
    Q_INVOKABLE QString sendCurrentChatPhoto(const QString &pathOrSource, const QString &caption);
    Q_INVOKABLE QString sendCurrentChatPhotoAlbum(const QStringList &pathOrSources, const QString &caption);
    Q_INVOKABLE QString sendCurrentChatFile(const QString &pathOrSource, const QString &caption);
    Q_INVOKABLE QString sendCurrentChatVideo(const QString &pathOrSource, const QString &caption);
    Q_INVOKABLE QString latestOutgoingMessageId() const;
    Q_INVOKABLE QString downloadMediaFile(const QString &fileId);
    Q_INVOKABLE QString downloadMediaFileTo(const QString &fileId, const QString &destinationPathOrUrl);
    Q_INVOKABLE QString copyMediaFileTo(const QString &sourcePathOrUrl, const QString &destinationPathOrUrl);
    Q_INVOKABLE QString openLocalFile(const QString &pathOrSource);
    Q_INVOKABLE QString clearCachedData();
    Q_INVOKABLE void logUiEvent(const QString &message);
    Q_INVOKABLE void requestUiTick(int delayMs);
    Q_INVOKABLE QString runCurrentChatAction(const QString &action);
    Q_INVOKABLE QString leaveOrDeleteChat(const QString &chatId, const QString &chatType,
            bool deleteForPeer = true);
    Q_INVOKABLE QString contactSyncPreference() const;
    Q_INVOKABLE void setContactSyncPreference(const QString &preference) const;
    Q_INVOKABLE QString notificationMode() const;
    Q_INVOKABLE QString setNotificationMode(const QString &mode) const;
    Q_INVOKABLE QString privatePushVpsUrl() const;
    Q_INVOKABLE QString setPrivatePushVpsUrl(const QString &url) const;
    Q_INVOKABLE QString privatePushDeviceId() const;
    Q_INVOKABLE QString setPrivatePushDeviceId(const QString &deviceId) const;
    Q_INVOKABLE QString privatePushDeviceSecretMasked() const;
    Q_INVOKABLE QString privatePushSimplePushEndpoint() const;
    Q_INVOKABLE QString privatePushWakeWebSocketUrl() const;
    Q_INVOKABLE QString privatePushPairingStatus() const;
    Q_INVOKABLE QString pairPrivatePushWithMockResponse(const QString &vpsUrl, const QString &pairingCode, const QString &mockResponse) const;
    Q_INVOKABLE QString clearPrivatePushPairing() const;
    Q_INVOKABLE int privatePushHeartbeatSeconds() const;
    Q_INVOKABLE QString setPrivatePushHeartbeatSeconds(int seconds) const;
    Q_INVOKABLE QString simplePushRegistrationStatus() const;
    Q_INVOKABLE void setSimplePushRegistrationStatus(const QString &status) const;
    Q_INVOKABLE QString registerSimplePushEndpoint(const QString &endpoint);
    Q_INVOKABLE bool pushDaemonAppInstalled() const;
    Q_INVOKABLE void applyPushDaemonState();
    Q_INVOKABLE QString startWakeChannel();
    Q_INVOKABLE QString stopWakeChannel();
    Q_INVOKABLE QString simulateTelegramWake(const QString &mockWakeJson);
    Q_INVOKABLE QString wakeConnectionState() const;
    Q_INVOKABLE QString wakeLastAck() const;
    Q_INVOKABLE QString wakeLastError() const;
    Q_INVOKABLE int wakeReconnectBackoffSeconds() const;
    Q_INVOKABLE QString lastWakeTime() const;
    Q_INVOKABLE void setLastWakeTime(const QString &time) const;
    Q_INVOKABLE QString lastTelegramSyncTime() const;
    Q_INVOKABLE void setLastTelegramSyncTime(const QString &time) const;
    Q_INVOKABLE QString lastNotificationError() const;
    Q_INVOKABLE void setLastNotificationError(const QString &error) const;
    Q_INVOKABLE QString sendTestLocalNotification() const;
#ifndef QT_NO_DEBUG
    Q_INVOKABLE QString sendDebugInvalidLocalNotification() const;
#endif
    Q_INVOKABLE int notificationDedupWindowDays() const;
    Q_INVOKABLE QString setNotificationDedupWindowDays(int days) const;
    Q_INVOKABLE int notificationDedupMaxEntries() const;
    Q_INVOKABLE QString setNotificationDedupMaxEntries(int entries) const;
    QString selfName() const;
    QString selfFirstName() const;
    QString selfLastName() const;
    QString selfBio() const;
    QString selfAvatarSource() const;
    QString currentPeerDetail() const;
    bool authorized() const;
    bool authStateKnown() const;
    bool hasCachedChats() const;
    QString statusText() const;
    int messageCount() const;
    int messageRevision() const;
    int olderLoadTick() const;
    int uiTick() const;
    int searchResultCount() const;
    int searchMessageCount() const;
    QString pinnedText() const;
    QString pinnedMessageId() const;
    Q_INVOKABLE void jumpToMessage(const QString &messageId);
    QString smsCodeRequestResult() const;
signals:
    void authorizedChanged();
    void authStateKnownChanged();
    void chatCacheReadyChanged();
    void statusTextChanged();
    void messageCountChanged();
    void messageRevisionChanged();
    void olderLoadTickChanged();
    void uiTickChanged();
    void smsCodeRequestResultChanged();
    void privateChatReady(const QString &chatId, const QString &title, const QString &chatType);
    void toastRequested(const QString &message);
    void openUrlRequested(const QString &url);
    void selfInfoChanged();
    void currentPeerDetailChanged();
    void searchResultsChanged();
    void pinnedChanged();
private slots:
    void onSystemLanguageChanged();
    void onBackendStarted();
    void onBackendReadyRead();
    void onBackendPoll();
    void onBackendFinished(int exitCode, QProcess::ExitStatus exitStatus);
    void onBackendError(QProcess::ProcessError error);
    void onDeferredStartup();
    void onAutoRefresh();
    void onAppThumbnail();
    void onAppFullscreen();
    void onWakePollFinished();
    void onWakeAckFinished();
    void onWakeHeartbeat();
    void onWakeReconnect();
    void onDeferredUiTick();
    void onMessageCacheFlush();
    void onTypingReset();
    void onNotificationError(bb::platform::NotificationError::Type errorType);
    void onSmsCodeRequestThreadFinished();
    void onResendAuthCodeThreadFinished();
private:
    void startBackend();
    int loadCachedChatsIntoEmptyModel(bool updateStatus);
    void requestBackendVersionFromActiveProcess();
    void requestChatsFromBackend(bool showStatus = true);
    void requestHistoryFromBackend(const QString &chatId, bool clear);
    void handleBackendText(const QString &text);
    void handleBackendEvents(const QString &text);
    void beginWakePoll();
    void scheduleWakeReconnect(const QString &reason);
    void handleWakePayload(const QString &payload);
    void sendWakeAck(const QString &wakeId, const QString &status);
    void setWakeConnectionState(const QString &state, const QString &detail = QString());
    void setWakeLastAck(const QString &ack);
    void setWakeLastError(const QString &error);
    void setAuthorized(bool authorized);
    void setAuthStateKnown(bool known);
    void autoLogoutCachedUi();
    void maybeNotifyNewMessage(const QString &line, const QString &chatIdText);
    void flushPendingNotifications();
    void scheduleMessageCacheWrite();
    void setStatusText(const QString &statusText);
    void stopBackendForAuthAction(const QString &reason);
    void setBackendPollInterval(int intervalMs);
    void updateBackendPollPace(bool sawEvents);
    void probeBackendAuthState();
    void markCurrentChatRead();
    void markCurrentChatReadAtMessage(const QString &messageId);
    void applyOutboxReadUpTo(qint64 maxId);
    void removeChatFromList(const QString &chatId);
    QString sendCurrentChatLocalMedia(const QString &pathOrSource, const QString &caption,
            const QString &commandName, const QString &busyMessage);

    QTranslator* m_pTranslator;
    bb::cascades::LocaleHandler* m_pLocaleHandler;
    bb::cascades::ArrayDataModel* m_chatModel;
    bb::cascades::ArrayDataModel* m_messageModel;
    bb::cascades::ArrayDataModel* m_topicModel;
    bb::cascades::ArrayDataModel* m_mainMenuModel;
    bb::cascades::ArrayDataModel* m_contactModel;
    bb::cascades::ArrayDataModel* m_searchResultModel;
    bb::cascades::ArrayDataModel* m_searchMessageModel;
    bb::cascades::ArrayDataModel* m_sessionModel;
    QProcess* m_backend;
    QNetworkAccessManager* m_wakeNetwork;
    QNetworkReply* m_wakePollReply;
    QTimer* m_backendPollTimer;
    QTimer* m_autoRefreshTimer;
    QTimer* m_messageCacheWriteTimer;
    QTimer* m_wakeHeartbeatTimer;
    QTimer* m_wakeReconnectTimer;
    qint64 m_backendEventsOffset;
    // Pure membership sets (dedup guards) — QSet for O(1) lookups; these grow
    // with every chat row / photo request over a session.
    QSet<QString> m_seenChatIds;
    QSet<QString> m_seenMessageIds;
    QSet<QString> m_requestedPhotoFileIds;
    QSet<QString> m_requestedMediaFileIds;
    QStringList m_notifiedMessageKeys;
    QMap<QString, QVariantMap> m_pendingNotifications;
    QMap<QString, QString> m_photoFileSources;
    QMap<QString, QString> m_mediaFileSources;
    QMap<QString, QString> m_pendingMediaSavePaths;
    QMap<QString, QString> m_chatCacheLines;
    QString m_currentChatId;
    QString m_currentForumTopicId;
    QString m_selfName;
    QString m_selfFirstName;
    QString m_selfLastName;
    QString m_selfBio;
    QString m_selfAvatarSource;
    QString m_selfUserId;
    QString m_searchReqId;
    QString m_pinnedText;
    QString m_pinnedMessageId;
    // chatId -> last_read_outbox_message_id (peer's read watermark for our
    // messages), fed by chat rows and chat_read_outbox events.
    QMap<QString, qint64> m_outboxMaxIds;
    int m_searchReqCounter;
    QString m_selfPhotoId;
    QString m_currentPeerDetail;
    QString m_peerBaseDetail;
    bool m_peerTyping;
    QTimer* m_typingResetTimer;
    QString m_statusText;
    QString m_smsCodeRequestResult;
    bool m_authorized;
    bool m_authStateKnown;
    bool m_backendReady;
    bool m_backendVersionDiagnosticPending;
    bool m_simplePushRegistrationPending;
    bool m_chatsRequested;
    bool m_pendingContactRequest;
    bool m_silentChatRefresh;
    bool m_loadingChats;
    bool m_historyRequested;
    bool m_loadingHistory;
    bool m_smsCodeRequestRunning;
    bool m_wakeStopRequested;
    bool m_appBackgrounded;
    int m_wakeBackoffIndex;
    int m_wakeCurrentBackoffSeconds;
    int m_backendIdlePolls;
    int m_chatCount;
    int m_messageCount;
    int m_messageRevision;
    int m_uiTick;
    // Cached message lines for the current chat that are older than the
    // model's oldest row (ascending); consumed 15 at a time on scroll-up.
    QStringList m_olderCacheLines;
    // chatId -> "비밀 대화 · ..." label from secret_chat_state events, so the
    // header shows the state even when the chat is opened later.
    QMap<QString, QString> m_secretChatStateLabels;
    // Raw last-seen secret chat state per chatId, so a Pending->Ready
    // transition can be told apart from TDLib's replay of already-Ready
    // chats on launch (only the real transition shows a toast).
    QMap<QString, QString> m_secretChatStates;
    bool m_olderLoadPending;
    int m_olderLoadAnchorCount;
    int m_olderLoadTick;
    int m_olderLoadInserted;
};

#endif /* ApplicationUI_HPP_ */
