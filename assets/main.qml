/*
 * Copyright (c) 2011-2015 BlackBerry Limited.
 *
 * Licensed under the Apache License, Version 2.0
 */

import bb.cascades 1.4
import bb.system 1.2
import bb.cascades.pickers 1.0

Page {
    id: page

    property bool authorized: app.authorized
    property bool canShowCachedMain: app.hasCachedChats && !authorized
    property bool mainAvailable: authorized || canShowCachedMain
    property string screen: "main"
    property bool inChat: screen == "chat"
    property string previousScreen: "main"
    property int activeTab: 2
    property int chatFolder: 0
    property bool showMainMenu: false
    property string currentChatId: ""
    property string currentChatTitle: ""
    property string currentChatType: ""
    property string currentForumTopicId: ""
    property string topicChatId: ""
    property string topicChatTitle: ""
    property bool currentChatGroup: false
    property string focusedChatId: ""
    property string focusedMessageId: ""
    property bool attachmentMenuOpen: false
    property string localStatus: ""
    property string searchQuery: ""
    property string authScreen: "welcome"
    property string selectedCountryName: "대한민국"
    property string selectedCountryCode: "82"
    property string countrySearchQuery: ""
    property bool authBusy: false
    property bool contactPromptShown: false
    property int focusedTopTab: 2
    property string codeDeliveryText: "다른 기기의 텔레그램 앱으로 코드를 보냈습니다."
    property string smsCodeRequestResultMirror: app.smsCodeRequestResult
    property int messageCountMirror: app.messageCount
    property int messageRevisionMirror: app.messageRevision
    property int uiTickMirror: app.uiTick
    property string notificationModeMirror: app.notificationMode()
    property string privatePushVpsUrlMirror: app.privatePushVpsUrl()
    property string wakeConnectionStateMirror: app.wakeConnectionState()
    property string lastTelegramSyncTimeMirror: app.lastTelegramSyncTime()
    property int messageInputLines: 1
    property int groupIncomingBubbleMaxWidth: 544
    property int directIncomingBubbleMaxWidth: 608
    property int outgoingBubbleMaxWidth: 560
    property string imageViewerSource: ""
    property real imageViewerZoom: 1.0
    property real imageViewerPinchBaseZoom: 1.0
    property real imageViewerPivotX: 360
    property real imageViewerPivotY: 360
    property real imageViewerLastLoggedZoom: 1.0
    property int imageViewerPinchLogTick: 0
    property string pendingMediaSaveFileId: ""
    property string pendingMediaSaveSource: ""
    property string pendingMediaSaveLocalPath: ""
    property string pendingMediaSaveName: "telegram-file"
    property string pendingAttachmentCaption: ""
    property string pendingAttachmentPath: ""
    property string pendingAttachmentKind: ""
    property string pendingAttachmentName: ""
    property variant pendingPhotoPaths: []
    property bool focusNextOutgoingMessage: false
    property bool scrollNextMessageModelChange: false
    property int pendingMessageScrollAttempts: 0
    property string pendingMessageScrollReason: ""
    property int pendingOpenChatScrollPasses: 0
    property string focusedAttachmentMenuAction: "photo"
    property string replyTargetId: ""
    property string replyPreview: ""
    property string editTargetId: ""
    property string forwardMessageId: ""
    property string forwardFromChatId: ""
    property string forwardPreview: ""
    property string pendingDeleteMessageId: ""
    property string contactPickMode: ""
    property variant groupPickIds: []
    property variant groupPickNames: []
    property string groupPickSummary: ""
    property bool olderLoadPending: false
    property bool olderLoadRetryPending: false
    property int olderLoadAnchorCount: 0
    property int olderLoadTickMirror: app.olderLoadTick
    property bool messageAtEnd: true
    // True once the view has actually reached the bottom after opening a
    // chat. Before that, auto-scroll may force the view down; afterwards it
    // may only follow while the user is still at the bottom — trackpad
    // scrolling never fires onTouch, so streamed-in rows used to yank a
    // reading user back to the newest message.
    property bool chatBottomReached: false
    property bool enterSendsMessage: true
    property bool compactChatList: false
    property string pendingDestructiveAction: ""
    property string pendingDestructiveChatId: ""
    property string pendingDestructiveChatType: ""
    property string pendingJumpMessageId: ""
    property string pendingTerminateSessionId: ""
    property string pendingTwoFaOld: ""
    property bool emojiStripOpen: false
    property string storageSummaryText: ""
    property double photoSlotTapMs: 0
    property string currentChatAvatar: ""
    property variant quickEmojis: [ "😀", "😂", "😊", "😍", "😘", "😎", "😉", "😜", "😢", "😭", "😡", "😱", "😮", "😳", "😴", "😏", "👍", "👎", "👌", "🙏", "👏", "💪", "🙈", "🙉", "❤️", "💔", "🔥", "🎉", "⭐", "🎁", "💤", "🍻" ]

    function appendEmoji(value) {
        messageField.text = messageField.text + value
    }

    function colorForText(text) {
        var palette = [ "#e17076", "#7bc862", "#65aadd", "#a695e7", "#ee7aae",
                        "#6ec9cb", "#faa774", "#5caa89", "#d67c8b", "#8e85c3" ]
        var s = text ? ("" + text) : ""
        var hash = 0
        for (var i = 0; i < s.length; ++i) {
            hash = (hash * 31 + s.charCodeAt(i)) % 100000
        }
        if (hash < 0) {
            hash = -hash
        }
        return palette[hash % palette.length]
    }

    actionBarVisibility: ChromeVisibility.Hidden
    actionBarAutoHideBehavior: ActionBarAutoHideBehavior.Disabled

    function setScreen(nextScreen) {
        if (screen != nextScreen) {
            previousScreen = screen
        }
        showMainMenu = false
        attachmentMenuOpen = false
        screen = nextScreen
        if (screen == "main") {
            activeTab = 2
        }
        localStatus = ""
        if (nextScreen == "settings") {
            reloadNotificationSettings()
        }
    }

    property bool pushDaemonAvailableMirror: true

    function reloadNotificationSettings() {
        notificationModeMirror = app.notificationMode()
        privatePushVpsUrlMirror = app.privatePushVpsUrl()
        wakeConnectionStateMirror = app.wakeConnectionState()
        lastTelegramSyncTimeMirror = app.lastTelegramSyncTime()
        pushDaemonAvailableMirror = app.pushDaemonAppInstalled()
    }

    function notificationModeLabel(mode) {
        if (mode == "private_vps_push") {
            return "개인 VPS 푸시"
        }
        return "로컬 알림"
    }

    function selectNotificationMode(mode) {
        localStatus = app.setNotificationMode(mode)
        reloadNotificationSettings()
        if (mode == "private_vps_push") {
            vpsUrlPrompt.inputField.defaultText = app.privatePushVpsUrl()
            vpsUrlPrompt.show()
        }
        // start the wake daemon when VPS push is chosen, or stop it (config
        // removed → daemon self-exits) when switching to any other mode
        app.applyPushDaemonState()
    }

    function showMain() {
        phoneNumberField.text = ""
        codeField.text = ""
        setScreen("main")
        app.startTelegram()
        app.refreshChats()
        maybeShowContactPrompt()
    }

    function maybeShowContactPrompt() {
        if (authorized && !contactPromptShown && app.contactSyncPreference() == "unset") {
            contactPromptShown = true
            contactSyncDialog.show()
        }
    }

    function closeChat() {
        if (inChat) {
            var wasTopic = currentForumTopicId.length > 0
            // Persist unsent composer text as the chat's draft (empty text
            // clears it) so other devices pick it up. Topic composers are
            // skipped: our draft command writes the chat-wide draft.
            if (!wasTopic) {
                app.saveDraft(currentChatId, messageField.text)
            }
            app.closeCurrentChat()
            currentChatId = ""
            currentChatTitle = ""
            currentChatType = ""
            currentForumTopicId = ""
            currentChatGroup = false
            focusedMessageId = ""
            attachmentMenuOpen = false
            pendingMessageScrollAttempts = 0
            pendingOpenChatScrollPasses = 0
            scrollNextMessageModelChange = false
            olderLoadPending = false
            olderLoadRetryPending = false
            chatBottomReached = false
            pendingJumpMessageId = ""
            emojiStripOpen = false
            cancelComposerContext()
            clearPendingAttachment()
            messageField.text = ""
            updateMessageInputLines()
            if (wasTopic && topicChatId.length > 0) {
                // A topic chat returns to its forum's topic list (refreshed so
                // unread counts reflect what was just read), not the main list.
                setScreen("topics")
                app.requestChatTopics(topicChatId)
            } else {
                setScreen("main")
                app.refreshChats()
            }
        }
    }

    function navigateBack() {
        if (imageViewerSource && imageViewerSource.length > 0) {
            closeImageViewer()
            return
        }
        if (attachmentMenuOpen) {
            closeAttachmentMenu()
            return
        }
        if (inChat && emojiStripOpen) {
            // back closes the emoji strip instead of leaving the chat
            emojiStripOpen = false
            return
        }
        if (showMainMenu) {
            closeMainMenu(true)
        } else if (inChat) {
            closeChat()
        } else if (!authorized) {
            if (authScreen == "country") {
                authScreen = "phone"
            } else if (authScreen == "code") {
                authScreen = "phone"
            } else if (authScreen == "phone") {
                authScreen = "welcome"
            }
            localStatus = ""
        } else if (screen == "profile_edit" || screen == "storage" || screen == "sessions") {
            // settings sub-screens return to settings, not the chat list
            setScreen("settings")
        } else if (screen == "new_chat_pick" || screen == "new_group" || screen == "new_channel") {
            // new-conversation sub-screens return to the type picker
            setScreen("new_chat")
        } else if (screen != "main") {
            showMainMenu = false
            if (previousScreen == "chat" && currentChatId.length > 0) {
                screen = "chat"
            } else {
                screen = "main"
                activeTab = 2
            }
            localStatus = ""
        } else if (activeTab != 2) {
            activeTab = 2
        }
    }

    function cleanedPhoneDigits(value) {
        return value.replace(/[^0-9]/g, "")
    }

    function fullPhoneNumber() {
        return "+" + selectedCountryCode + cleanedPhoneDigits(phoneNumberField.text)
    }

    function chooseCountry(name, code) {
        selectedCountryName = name
        selectedCountryCode = code
        countrySearchQuery = ""
        authScreen = "phone"
        localStatus = ""
    }

    function countryFilterMatches(name, code, aliases) {
        var query = countrySearchQuery.toLowerCase()
        query = query.replace(/^\s+|\s+$/g, "")
        if (query.length == 0) {
            return true
        }
        var haystack = (name + " " + code + " " + aliases).toLowerCase()
        return haystack.indexOf(query) >= 0
    }

    function requestPhoneCode() {
        if (authBusy) {
            return
        }
        var digits = cleanedPhoneDigits(phoneNumberField.text)
        if (digits.length == 0) {
            localStatus = "전화번호를 입력해 주세요."
            return
        }
        authBusy = true
        localStatus = ""
        app.requestSmsCodeAsync("+" + selectedCountryCode + digits)
    }

    function handlePhoneCodeResult(result) {
        authBusy = false
        if (result.indexOf("ALREADY_AUTHORIZED") >= 0) {
            showMain()
        } else if (result.indexOf("CODE_REQUESTED") >= 0
                || result.indexOf("SMS_CODE_REQUESTED") >= 0
                || result.indexOf("RESEND_REQUESTED") >= 0
                || result.indexOf("NEED code") >= 0
                || result.indexOf("WaitCode") >= 0) {
            if (result.indexOf("_SMS") >= 0 || result.indexOf("SMS_CODE_REQUESTED") >= 0) {
                codeDeliveryText = "SMS로 인증 코드를 보냈습니다."
            } else if (result.indexOf("_CALL") >= 0) {
                codeDeliveryText = "전화 통화로 인증 코드를 안내합니다."
            } else if (result.indexOf("_TELEGRAM_MESSAGE") >= 0) {
                codeDeliveryText = "텔레그램이 인증 코드를 SMS 대신 텔레그램 앱 메시지로 보냈습니다. 이 번호로 로그인된 기기가 있다면 그 기기의 텔레그램 앱에서 확인해 주세요."
                if (result.indexOf("_NO_FALLBACK") >= 0) {
                    codeDeliveryText += " 로그인된 기기가 없다면 이 방법으로는 코드를 받을 수 없으니, 공식 텔레그램 앱에서 먼저 가입 또는 로그인해 주세요."
                }
            } else if (result.indexOf("_FRAGMENT") >= 0) {
                codeDeliveryText = "코드가 Fragment(fragment.com)로 발송되었습니다."
            } else {
                codeDeliveryText = "인증 코드를 요청했습니다."
            }
            localStatus = ""
            authScreen = "code"
        } else if (result.indexOf("FAIL_SMS_BUSY") >= 0) {
            localStatus = "이미 인증 코드를 요청 중입니다."
        } else if (result.indexOf("FAIL_PHONE_NUMBER_INVALID") >= 0
                || result.indexOf("FAIL_PHONE_FORMAT") >= 0
                || result.indexOf("FAIL_PHONE_EMPTY") >= 0) {
            localStatus = "전화번호를 다시 확인해 주세요."
        } else if (result.indexOf("FAIL_API") >= 0) {
            localStatus = "텔레그램 API 설정을 확인해 주세요."
        } else if (result.indexOf("FAIL_PACKAGE") >= 0 || result.indexOf("FAIL_BACKEND") >= 0) {
            localStatus = "텔레그램 백엔드를 시작하지 못했습니다."
        } else if (result.indexOf("FAIL_TDLIB_DB_LOCKED") >= 0) {
            localStatus = "텔레그램 백엔드가 정리 중입니다. 잠시 후 다시 눌러 주세요."
        } else if (result.indexOf("FAIL_RESEND_UNAVAILABLE") >= 0) {
            localStatus = "아직 다시 받을 수 없습니다. 조금 기다린 뒤 다시 눌러 주세요."
        } else if (result.indexOf("FAIL_TD_ERROR") >= 0) {
            localStatus = "텔레그램 서버가 인증 코드 요청을 거절했습니다. 잠시 후 다시 시도해 주세요."
        } else if (result.indexOf("FAIL_TDLIB_PARAMS_STUCK") >= 0) {
            localStatus = "TDLib 초기화가 파라미터 단계에서 멈췄습니다."
        } else if (result.indexOf("FAIL_AUTH_NOT_READY_FOR_PHONE") >= 0
                || result.indexOf("FAIL_PHONE_NO_CODE_SIGNAL") >= 0) {
            localStatus = "아직 전화번호를 보낼 수 있는 상태가 아닙니다. 잠시 후 다시 시도해 주세요."
        } else {
            localStatus = "인증 코드 요청에 실패했습니다."
        }
    }

    function submitPhoneCode() {
        var result = app.submitAuthCode(codeField.text)
        if (result.indexOf("AUTH_READY") >= 0) {
            localStatus = ""
            showMain()
        } else if (result.indexOf("NEED_PASSWORD") >= 0) {
            localStatus = "2단계 인증 비밀번호가 필요합니다."
        } else if (result.indexOf("FAIL_CODE_EMPTY") >= 0) {
            localStatus = "인증 코드를 입력해 주세요."
        } else if (result.indexOf("FAIL_CODE_INVALID") >= 0) {
            localStatus = "인증 코드가 올바르지 않습니다."
        } else if (result.indexOf("FAIL_CODE_EXPIRED") >= 0) {
            localStatus = "인증 코드가 만료되었습니다. 다시 요청해 주세요."
        } else if (result.indexOf("FAIL_TDLIB_DB_LOCKED") >= 0) {
            localStatus = "텔레그램 백엔드가 정리 중입니다. 잠시 후 다시 눌러 주세요."
        } else {
            localStatus = "로그인하지 못했습니다."
        }
    }

    function sendCurrentMessage() {
        var text = messageField.text
        var hasText = text.replace(/^\s+|\s+$/g, "").length > 0
        if (editTargetId.length > 0) {
            if (!hasText) {
                return
            }
            var editResult = app.editChatMessage(editTargetId, text)
            if (editResult.indexOf("EDIT_QUEUED") >= 0) {
                localStatus = ""
                cancelComposerContext()
            } else {
                localStatus = editResult
            }
            return
        }
        var photoCount = pendingPhotoCount()
        var hasAttachment = photoCount > 0 || (pendingAttachmentPath.length > 0 && pendingAttachmentKind.length > 0)
        if (!hasText && !hasAttachment) {
            return
        }
        var result = ""
        if (photoCount > 0) {
            result = sendQueuedPhotos(text)
        } else if (hasAttachment) {
            result = pendingAttachmentKind == "photo"
                    ? app.sendCurrentChatPhoto(pendingAttachmentPath, text)
                    : (pendingAttachmentKind == "video"
                            ? app.sendCurrentChatVideo(pendingAttachmentPath, text)
                            : app.sendCurrentChatFile(pendingAttachmentPath, text))
        } else if (replyTargetId.length > 0) {
            result = app.sendCurrentChatReply(replyTargetId, text)
        } else {
            result = app.sendCurrentChatMessage(text)
        }
        if (result.indexOf("Sending") >= 0 || result.indexOf("전송") >= 0 || result.indexOf("SEND_QUEUED") >= 0) {
            localStatus = ""
            focusNextOutgoingMessage = true
            clearPendingAttachment()
            cancelComposerContext()
            messageField.text = ""
            updateMessageInputLines()
            requestMessageScrollToBottom("send_current_message", 5)
        } else {
            localStatus = result
            app.logUiEvent("send_current_message_failed result=" + result)
        }
    }

    function updateMessageInputLinesForText(value) {
        var text = value ? value : ""
        var lines = text.length == 0 ? 1 : text.split("\n").length
        if (lines < 1) {
            lines = 1
        }
        if (lines > 3) {
            lines = 3
        }
        messageInputLines = lines
    }

    function updateMessageInputLines() {
        updateMessageInputLinesForText(messageField ? messageField.text : "")
    }

    function messageInputPreferredHeight() {
        return 58 + ((messageInputLines - 1) * 32)
    }

    function messageBubbleMaxWidth(outgoing) {
        if (outgoing) {
            return outgoingBubbleMaxWidth
        }
        return currentChatGroup ? groupIncomingBubbleMaxWidth : directIncomingBubbleMaxWidth
    }

    function scrollMessagesToBottom(reason) {
        if (inChat) {
            messageList.scrollToPosition(ScrollPosition.End, ScrollAnimation.None)
        }
    }

    function requestMessageScrollToBottom(reason, attempts) {
        if (!inChat) {
            return
        }
        var count = attempts && attempts > 0 ? attempts : 4
        if (count > pendingMessageScrollAttempts) {
            pendingMessageScrollAttempts = count
        }
        pendingMessageScrollReason = reason ? reason : "unknown"
        scrollNextMessageModelChange = true
        app.logUiEvent("MESSAGE_SCROLL_REQUEST reason=" + pendingMessageScrollReason
                + " attempts=" + pendingMessageScrollAttempts
                + " count=" + messageCountMirror)
        scrollMessagesToBottom("request:" + pendingMessageScrollReason)
        app.requestUiTick(80)
    }

    function runPendingMessageScroll() {
        if (!inChat) {
            pendingMessageScrollAttempts = 0
            scrollNextMessageModelChange = false
            return
        }
        if (pendingMessageScrollAttempts <= 0) {
            return
        }
        scrollMessagesToBottom("tick:" + pendingMessageScrollReason + ":" + pendingMessageScrollAttempts)
        pendingMessageScrollAttempts = pendingMessageScrollAttempts - 1
        if (pendingMessageScrollAttempts > 0) {
            app.requestUiTick(120)
        } else {
            scrollNextMessageModelChange = false
            app.logUiEvent("MESSAGE_SCROLL_DONE reason=" + pendingMessageScrollReason
                    + " count=" + messageCountMirror)
        }
    }

    function focusLatestOutgoingMessage() {
        if (!inChat) {
            return
        }
        var messageId = app.latestOutgoingMessageId()
        if (messageId && messageId.length > 0) {
            focusedMessageId = messageId
        }
        messageList.requestFocus()
        requestMessageScrollToBottom("focus_latest_outgoing", 5)
    }

    function openImageViewer(source, fileId) {
        if (source && source.length > 0) {
            imageViewerSource = source
            imageViewerZoom = 1.0
            imageViewerPinchBaseZoom = 1.0
            imageViewerPivotX = 360
            imageViewerPivotY = 360
            imageViewerLastLoggedZoom = 1.0
            imageViewerPinchLogTick = 0
            imageViewerSheet.open()
            return
        }
        if (fileId && fileId.length > 0) {
            localStatus = app.downloadMediaFile(fileId)
        } else {
            localStatus = "이미지를 아직 받을 수 없습니다."
        }
    }

    function closeImageViewer() {
        imageViewerSheet.close()
        imageViewerSource = ""
        imageViewerZoom = 1.0
        imageViewerPinchBaseZoom = 1.0
        imageViewerPivotX = 360
        imageViewerPivotY = 360
        imageViewerLastLoggedZoom = 1.0
        imageViewerPinchLogTick = 0
    }

    function openAttachmentMenu() {
        if (!inChat || currentChatId.length <= 0) {
            app.logUiEvent("attachment_menu_ignored_no_chat")
            return
        }
        attachmentMenuOpen = true
    }

    function closeAttachmentMenu() {
        attachmentMenuOpen = false
    }

    function pickAttachmentPhoto() {
        closeAttachmentMenu()
        attachmentPhotoPicker.open()
    }

    function pickAttachmentFile() {
        closeAttachmentMenu()
        attachmentFilePicker.open()
    }

    function pickAttachmentVideo() {
        closeAttachmentMenu()
        attachmentVideoPicker.open()
    }

    function activateAttachmentMenuAction(action) {
        if (!attachmentMenuOpen) {
            return
        }
        focusedAttachmentMenuAction = action
        if (action == "photo") {
            pickAttachmentPhoto()
        } else if (action == "file") {
            pickAttachmentFile()
        } else if (action == "video") {
            pickAttachmentVideo()
        }
    }

    function localFileImageSource(path) {
        if (!path || path.length <= 0) {
            return ""
        }
        if (path.indexOf("asset:///") == 0 || path.indexOf("file://") == 0) {
            return path
        }
        return "file://" + path
    }

    function pendingPhotoCount() {
        return pendingPhotoPaths ? pendingPhotoPaths.length : 0
    }

    function hasPendingAttachment() {
        return pendingPhotoCount() > 0 || pendingAttachmentPath.length > 0
    }

    function pendingAttachmentPreviewSource() {
        if (pendingPhotoCount() > 0) {
            return localFileImageSource(pendingPhotoPaths[0])
        }
        if (pendingAttachmentKind == "video") {
            return "asset:///icons/video.png"
        }
        return "asset:///icons/paperclip.png"
    }

    function pendingAttachmentTitle() {
        var count = pendingPhotoCount()
        if (count > 0) {
            return count == 1 ? "사진" : ("사진 " + count + "장")
        }
        return attachmentKindLabel(pendingAttachmentKind)
    }

    function pendingAttachmentSubtitle() {
        if (pendingPhotoCount() > 0) {
            return "전송 대기 중"
        }
        return pendingAttachmentName.length > 0 ? pendingAttachmentName : pendingAttachmentPath
    }

    function queuePhotoAttachments(selectedFiles) {
        var paths = []
        if (selectedFiles && selectedFiles.length !== undefined) {
            for (var i = 0; i < selectedFiles.length; ++i) {
                var path = selectedFiles[i]
                if (path && path.length > 0) {
                    paths.push(path)
                }
            }
        }
        if (paths.length <= 0) {
            app.logUiEvent("photo_attachment_picker_empty")
            return
        }
        pendingPhotoPaths = paths
        pendingAttachmentPath = ""
        pendingAttachmentKind = "photo"
        pendingAttachmentName = paths.length == 1 ? attachmentFileName(paths[0]) : ("사진 " + paths.length + "장")
        localStatus = ""
        app.logUiEvent("photo_attachments_queued count=" + paths.length)
    }

    function sendQueuedPhotos(caption) {
        var count = pendingPhotoCount()
        if (count <= 0) {
            return "SEND_QUEUED"
        }
        if (count > 1) {
            return app.sendCurrentChatPhotoAlbum(pendingPhotoPaths, caption)
        }
        var result = "SEND_QUEUED"
        for (var i = 0; i < count; ++i) {
            var photoCaption = i == 0 ? caption : ""
            result = app.sendCurrentChatPhoto(pendingPhotoPaths[i], photoCaption)
            if (!(result.indexOf("Sending") >= 0 || result.indexOf("전송") >= 0 || result.indexOf("SEND_QUEUED") >= 0)) {
                return result
            }
        }
        return "SEND_QUEUED"
    }

    function handleAttachmentPicked(path, kind) {
        if (!path || path.length <= 0) {
            app.logUiEvent("attachment_picker_empty kind=" + kind)
            return
        }
        pendingPhotoPaths = []
        pendingAttachmentPath = path
        pendingAttachmentKind = kind
        pendingAttachmentName = attachmentFileName(path)
        localStatus = ""
        app.logUiEvent("attachment_queued kind=" + kind + " name=" + pendingAttachmentName)
    }

    function clearPendingAttachment() {
        pendingAttachmentCaption = ""
        pendingAttachmentPath = ""
        pendingAttachmentKind = ""
        pendingAttachmentName = ""
        pendingPhotoPaths = []
    }

    function attachmentKindLabel(kind) {
        if (kind == "photo") {
            return "사진"
        }
        if (kind == "video") {
            return "동영상"
        }
        return "파일"
    }

    function attachmentFileName(path) {
        var value = path ? path : ""
        var slash = value.lastIndexOf("/")
        var backslash = value.lastIndexOf("\\")
        var index = slash > backslash ? slash : backslash
        if (index >= 0 && index + 1 < value.length) {
            return value.substring(index + 1)
        }
        return value.length > 0 ? value : attachmentKindLabel(pendingAttachmentKind)
    }

    function focusAttachmentMenuAction(action) {
        focusedAttachmentMenuAction = action
        if (action == "file") {
            attachmentFileMenuItem.requestFocus()
        } else if (action == "video") {
            attachmentVideoMenuItem.requestFocus()
        } else {
            attachmentPhotoMenuItem.requestFocus()
        }
    }

    function moveAttachmentMenuFocus(delta) {
        var actions = [ "photo", "file", "video" ]
        var current = actions.indexOf(focusedAttachmentMenuAction)
        if (current < 0) {
            current = 0
        }
        var next = current + delta
        if (next < 0) {
            next = actions.length - 1
        } else if (next >= actions.length) {
            next = 0
        }
        focusAttachmentMenuAction(actions[next])
    }

    function handleAttachmentMenuKey(key) {
        if (isUpKey(key)) {
            moveAttachmentMenuFocus(-1)
            return true
        }
        if (isDownKey(key)) {
            moveAttachmentMenuFocus(1)
            return true
        }
        if (isBackKey(key)) {
            closeAttachmentMenu()
            return true
        }
        return false
    }

    function handleAttachmentMenuConfirmKey(key) {
        if (isConfirmKey(key)) {
            activateAttachmentMenuAction(focusedAttachmentMenuAction)
            return true
        }
        return false
    }

    function setImageViewerZoom(zoom) {
        if (zoom < 1.0) {
            imageViewerZoom = 1.0
        } else if (zoom > 5.0) {
            imageViewerZoom = 5.0
        } else {
            imageViewerZoom = zoom
        }
    }

    function imageViewerSize() {
        return imageViewerZoom <= 1.0 ? 720 : 720 * imageViewerZoom
    }

    function imageViewerPivotCoordinate(value) {
        var zoom = imageViewerZoom > 0 ? imageViewerZoom : 1.0
        var coordinate = value / zoom
        if (coordinate < 0) {
            return 0
        }
        if (coordinate > 720) {
            return 720
        }
        return coordinate
    }

    function saveDocumentMedia(fileId, source, localPath, fileName) {
        if ((!fileId || fileId.length <= 0) && (!source || source.length <= 0)) {
            localStatus = "저장할 파일 정보가 없습니다."
            return
        }
        pendingMediaSaveFileId = fileId ? fileId : ""
        pendingMediaSaveSource = source ? source : ""
        pendingMediaSaveLocalPath = localPath ? localPath : ""
        pendingMediaSaveName = fileName && fileName.length > 0 ? fileName : "telegram-file"
        mediaSavePicker.defaultSaveFileNames = [ pendingMediaSaveName ]
        mediaSavePicker.directories = [ "/accounts/1000/shared/downloads", "/accounts/1000/shared/documents", "/accounts/1000/shared/misc" ]
        mediaSavePicker.open()
    }

    function downloadMediaFile(fileId, source) {
        if (source && source.length > 0) {
            localStatus = "이미 다운로드되어 있습니다."
            return
        }
        localStatus = app.downloadMediaFile(fileId ? fileId : "")
    }

    function albumCount(row) {
        return row && row.albumCount ? row.albumCount : 0
    }

    function albumReadyCount(row) {
        if (!row) {
            return 0
        }
        var count = 0
        if (albumSource(row, 0).length > 0) {
            ++count
        }
        if (albumSource(row, 1).length > 0) {
            ++count
        }
        if (albumSource(row, 2).length > 0) {
            ++count
        }
        if (albumSource(row, 3).length > 0) {
            ++count
        }
        if (albumSource(row, 4).length > 0) {
            ++count
        }
        if (albumSource(row, 5).length > 0) {
            ++count
        }
        if (albumSource(row, 6).length > 0) {
            ++count
        }
        if (albumSource(row, 7).length > 0) {
            ++count
        }
        if (albumSource(row, 8).length > 0) {
            ++count
        }
        if (albumSource(row, 9).length > 0) {
            ++count
        }
        return count
    }

    function albumLoadedCount(row) {
        return albumReadyCount(row)
    }

    function hasSourceValue(value) {
        return value && ("" + value).length > 0
    }

    function isPhotoRow(row) {
        if (!row) {
            return false
        }
        return row.mediaType == "photo"
                || (row.photoThumbCount && row.photoThumbCount > 0)
                || hasSourceValue(row.mediaDisplaySource)
                || hasSourceValue(row.mediaSource)
                || albumCount(row) > 0
                || hasSourceValue(row.albumDisplaySource0)
                || hasSourceValue(row.albumMediaSource0)
    }

    function albumSource(row, index) {
        if (!row) {
            return ""
        }
        var display = ""
        if (index == 0) {
            display = row.albumDisplaySource0 ? row.albumDisplaySource0 : ""
        } else if (index == 1) {
            display = row.albumDisplaySource1 ? row.albumDisplaySource1 : ""
        } else if (index == 2) {
            display = row.albumDisplaySource2 ? row.albumDisplaySource2 : ""
        } else if (index == 3) {
            display = row.albumDisplaySource3 ? row.albumDisplaySource3 : ""
        } else if (index == 4) {
            display = row.albumDisplaySource4 ? row.albumDisplaySource4 : ""
        } else if (index == 5) {
            display = row.albumDisplaySource5 ? row.albumDisplaySource5 : ""
        } else if (index == 6) {
            display = row.albumDisplaySource6 ? row.albumDisplaySource6 : ""
        } else if (index == 7) {
            display = row.albumDisplaySource7 ? row.albumDisplaySource7 : ""
        } else if (index == 8) {
            display = row.albumDisplaySource8 ? row.albumDisplaySource8 : ""
        } else if (index == 9) {
            display = row.albumDisplaySource9 ? row.albumDisplaySource9 : ""
        }
        if (display.length > 0) {
            return display
        }
        return albumOriginalSource(row, index)
    }

    function albumOriginalSource(row, index) {
        if (!row) {
            return ""
        }
        if (index == 0) {
            return row.albumMediaSource0 ? row.albumMediaSource0 : ""
        } else if (index == 1) {
            return row.albumMediaSource1 ? row.albumMediaSource1 : ""
        } else if (index == 2) {
            return row.albumMediaSource2 ? row.albumMediaSource2 : ""
        } else if (index == 3) {
            return row.albumMediaSource3 ? row.albumMediaSource3 : ""
        } else if (index == 4) {
            return row.albumMediaSource4 ? row.albumMediaSource4 : ""
        } else if (index == 5) {
            return row.albumMediaSource5 ? row.albumMediaSource5 : ""
        } else if (index == 6) {
            return row.albumMediaSource6 ? row.albumMediaSource6 : ""
        } else if (index == 7) {
            return row.albumMediaSource7 ? row.albumMediaSource7 : ""
        } else if (index == 8) {
            return row.albumMediaSource8 ? row.albumMediaSource8 : ""
        } else if (index == 9) {
            return row.albumMediaSource9 ? row.albumMediaSource9 : ""
        }
        return ""
    }

    function albumFileId(row, index) {
        if (!row) {
            return ""
        }
        if (index == 0 && row.albumDisplayFileId0) {
            return row.albumDisplayFileId0
        } else if (index == 1 && row.albumDisplayFileId1) {
            return row.albumDisplayFileId1
        } else if (index == 2 && row.albumDisplayFileId2) {
            return row.albumDisplayFileId2
        } else if (index == 3 && row.albumDisplayFileId3) {
            return row.albumDisplayFileId3
        } else if (index == 4 && row.albumDisplayFileId4) {
            return row.albumDisplayFileId4
        } else if (index == 5 && row.albumDisplayFileId5) {
            return row.albumDisplayFileId5
        } else if (index == 6 && row.albumDisplayFileId6) {
            return row.albumDisplayFileId6
        } else if (index == 7 && row.albumDisplayFileId7) {
            return row.albumDisplayFileId7
        } else if (index == 8 && row.albumDisplayFileId8) {
            return row.albumDisplayFileId8
        } else if (index == 9 && row.albumDisplayFileId9) {
            return row.albumDisplayFileId9
        }
        return albumRawFileId(row, index)
    }

    function albumRawFileId(row, index) {
        if (!row) {
            return ""
        }
        if (index == 0) {
            return row.albumFileId0 ? row.albumFileId0 : ""
        } else if (index == 1) {
            return row.albumFileId1 ? row.albumFileId1 : ""
        } else if (index == 2) {
            return row.albumFileId2 ? row.albumFileId2 : ""
        } else if (index == 3) {
            return row.albumFileId3 ? row.albumFileId3 : ""
        } else if (index == 4) {
            return row.albumFileId4 ? row.albumFileId4 : ""
        } else if (index == 5) {
            return row.albumFileId5 ? row.albumFileId5 : ""
        } else if (index == 6) {
            return row.albumFileId6 ? row.albumFileId6 : ""
        } else if (index == 7) {
            return row.albumFileId7 ? row.albumFileId7 : ""
        } else if (index == 8) {
            return row.albumFileId8 ? row.albumFileId8 : ""
        } else if (index == 9) {
            return row.albumFileId9 ? row.albumFileId9 : ""
        }
        return ""
    }

    function photoThumbCount(row) {
        if (!isPhotoRow(row)) {
            return 0
        }
        if (row.photoThumbCount && row.photoThumbCount > 0) {
            return row.photoThumbCount
        }
        if (albumCount(row) > 1) {
            return albumReadyCount(row)
        }
        return photoThumbSource(row, 0).length > 0 ? 1 : 0
    }

    function photoThumbVisible(row, index) {
        return photoThumbSource(row, index).length > 0
    }

    function photoThumbPixelSize() {
        return 90
    }

    function photoThumbGapPixelSize() {
        return 15
    }

    function photoThumbGapVisible(row, index) {
        return photoThumbVisible(row, index) && photoThumbVisible(row, index + 1)
    }

    function photoThumbGapSize(row, index) {
        return photoThumbGapVisible(row, index) ? photoThumbGapPixelSize() : 0
    }

    function photoThumbRowWidth(row, firstIndex) {
        if (!photoThumbRowVisible(row, firstIndex)) {
            return 0
        }
        var remaining = photoThumbCount(row) - firstIndex
        if (remaining > 4) {
            remaining = 4
        }
        if (remaining < 1) {
            return 0
        }
        return (remaining * photoThumbPixelSize()) + ((remaining - 1) * photoThumbGapPixelSize())
    }

    function photoThumbGridWidth(row) {
        var width = photoThumbRowWidth(row, 0)
        var row2 = photoThumbRowWidth(row, 4)
        var row3 = photoThumbRowWidth(row, 8)
        if (row2 > width) {
            width = row2
        }
        if (row3 > width) {
            width = row3
        }
        return width
    }

    function messageTextWidth(row) {
        var maxContentWidth = messageBubbleMaxWidth(row && row.outgoing) - 32
        if (isPhotoRow(row) && photoThumbCount(row) > 0) {
            var photoWidth = photoThumbGridWidth(row)
            if (photoWidth > 0) {
                return photoWidth > maxContentWidth ? maxContentWidth : photoWidth
            }
        }
        return maxContentWidth
    }

    function photoThumbRowVisible(row, firstIndex) {
        return photoThumbVisible(row, firstIndex)
    }

    function photoThumbRowHeight(row, firstIndex) {
        return photoThumbRowVisible(row, firstIndex) ? photoThumbPixelSize() : 0
    }

    function photoThumbSource(row, index) {
        if (!isPhotoRow(row)) {
            return ""
        }
        if (index == 0 && row.photoThumbSource0 && row.photoThumbSource0.length > 0) {
            return row.photoThumbSource0
        } else if (index == 1 && row.photoThumbSource1 && row.photoThumbSource1.length > 0) {
            return row.photoThumbSource1
        } else if (index == 2 && row.photoThumbSource2 && row.photoThumbSource2.length > 0) {
            return row.photoThumbSource2
        } else if (index == 3 && row.photoThumbSource3 && row.photoThumbSource3.length > 0) {
            return row.photoThumbSource3
        } else if (index == 4 && row.photoThumbSource4 && row.photoThumbSource4.length > 0) {
            return row.photoThumbSource4
        } else if (index == 5 && row.photoThumbSource5 && row.photoThumbSource5.length > 0) {
            return row.photoThumbSource5
        } else if (index == 6 && row.photoThumbSource6 && row.photoThumbSource6.length > 0) {
            return row.photoThumbSource6
        } else if (index == 7 && row.photoThumbSource7 && row.photoThumbSource7.length > 0) {
            return row.photoThumbSource7
        } else if (index == 8 && row.photoThumbSource8 && row.photoThumbSource8.length > 0) {
            return row.photoThumbSource8
        } else if (index == 9 && row.photoThumbSource9 && row.photoThumbSource9.length > 0) {
            return row.photoThumbSource9
        }
        if (albumCount(row) > 1) {
            return albumSource(row, index)
        }
        if (index == 0 && row.mediaDisplaySource && row.mediaDisplaySource.length > 0) {
            return row.mediaDisplaySource
        }
        return index == 0 && row.mediaSource ? row.mediaSource : ""
    }

    function photoFullSource(row, index) {
        if (!isPhotoRow(row)) {
            return ""
        }
        if (index == 0 && row.photoThumbFullSource0 && row.photoThumbFullSource0.length > 0) {
            return row.photoThumbFullSource0
        } else if (index == 1 && row.photoThumbFullSource1 && row.photoThumbFullSource1.length > 0) {
            return row.photoThumbFullSource1
        } else if (index == 2 && row.photoThumbFullSource2 && row.photoThumbFullSource2.length > 0) {
            return row.photoThumbFullSource2
        } else if (index == 3 && row.photoThumbFullSource3 && row.photoThumbFullSource3.length > 0) {
            return row.photoThumbFullSource3
        } else if (index == 4 && row.photoThumbFullSource4 && row.photoThumbFullSource4.length > 0) {
            return row.photoThumbFullSource4
        } else if (index == 5 && row.photoThumbFullSource5 && row.photoThumbFullSource5.length > 0) {
            return row.photoThumbFullSource5
        } else if (index == 6 && row.photoThumbFullSource6 && row.photoThumbFullSource6.length > 0) {
            return row.photoThumbFullSource6
        } else if (index == 7 && row.photoThumbFullSource7 && row.photoThumbFullSource7.length > 0) {
            return row.photoThumbFullSource7
        } else if (index == 8 && row.photoThumbFullSource8 && row.photoThumbFullSource8.length > 0) {
            return row.photoThumbFullSource8
        } else if (index == 9 && row.photoThumbFullSource9 && row.photoThumbFullSource9.length > 0) {
            return row.photoThumbFullSource9
        }
        if (albumCount(row) > 1) {
            var original = albumOriginalSource(row, index)
            return original && original.length > 0 ? original : albumSource(row, index)
        }
        if (index == 0 && row.mediaSource && row.mediaSource.length > 0) {
            return row.mediaSource
        }
        return photoThumbSource(row, index)
    }

    function photoThumbFileId(row, index) {
        if (!isPhotoRow(row)) {
            return ""
        }
        if (index == 0 && row.photoThumbFileId0) {
            return row.photoThumbFileId0
        } else if (index == 1 && row.photoThumbFileId1) {
            return row.photoThumbFileId1
        } else if (index == 2 && row.photoThumbFileId2) {
            return row.photoThumbFileId2
        } else if (index == 3 && row.photoThumbFileId3) {
            return row.photoThumbFileId3
        } else if (index == 4 && row.photoThumbFileId4) {
            return row.photoThumbFileId4
        } else if (index == 5 && row.photoThumbFileId5) {
            return row.photoThumbFileId5
        } else if (index == 6 && row.photoThumbFileId6) {
            return row.photoThumbFileId6
        } else if (index == 7 && row.photoThumbFileId7) {
            return row.photoThumbFileId7
        } else if (index == 8 && row.photoThumbFileId8) {
            return row.photoThumbFileId8
        } else if (index == 9 && row.photoThumbFileId9) {
            return row.photoThumbFileId9
        }
        if (albumCount(row) > 1) {
            return albumFileId(row, index)
        }
        return index == 0 && row.fileId ? row.fileId : ""
    }

    function openPhotoThumb(row, index) {
        var source = photoFullSource(row, index)
        if (!source || source.length == 0) {
            source = photoThumbSource(row, index)
        }
        var fileId = photoThumbFileId(row, index)
        app.logUiEvent("photo_open id=" + (row && row.messageId ? row.messageId : "")
                + " index=" + index
                + " full=" + ((source && source.length > 0) ? "yes" : "no")
                + " file=" + ((fileId && fileId.length > 0) ? fileId : ""))
        openImageViewer(source, fileId)
    }

    function openPhotoSlot(row, index) {
        app.logUiEvent("SLOT_TAP index=" + index + " id=" + (row && row.messageId ? row.messageId : "?"))
        // a physical tap on a slot fires both this handler and the list's
        // onTriggered; record the time so handleMessageMediaAction does not
        // override it with the first image
        photoSlotTapMs = new Date().getTime()
        openPhotoThumb(row, index)
    }

    function logPhotoLayoutState(row, phase) {
        if (!isPhotoRow(row)) {
            return
        }
        var thumbs = photoThumbCount(row)
        app.logUiEvent("PHOTO_LAYOUT_STATE phase=" + phase
                + " type=" + (row.mediaType ? row.mediaType : "")
                + " id=" + (row.messageId ? row.messageId : "")
                + " album=" + albumCount(row)
                + " ready=" + albumReadyCount(row)
                + " thumbs=" + thumbs
                + " placeholder=no"
                + " slot0=" + (photoThumbVisible(row, 0) ? "yes" : "no")
                + " slot1=" + (photoThumbVisible(row, 1) ? "yes" : "no")
                + " slot2=" + (photoThumbVisible(row, 2) ? "yes" : "no")
                + " src0=" + (photoThumbSource(row, 0).length > 0 ? "yes" : "no")
                + " src1=" + (photoThumbSource(row, 1).length > 0 ? "yes" : "no")
                + " src2=" + (photoThumbSource(row, 2).length > 0 ? "yes" : "no")
                + " gap0=" + photoThumbGapSize(row, 0)
                + " gap1=" + photoThumbGapSize(row, 1)
                + " gridw=" + photoThumbGridWidth(row)
                + " row0h=" + photoThumbRowHeight(row, 0)
                + " textw=" + messageTextWidth(row))
    }

    function logPhotoRowDelegateState(row, phase) {
        if (!isPhotoRow(row)) {
            return
        }
        app.logUiEvent("PHOTO_ROW_DELEGATE phase=" + phase
                + " id=" + (row.messageId ? row.messageId : "")
                + " type=" + (row.mediaType ? row.mediaType : "")
                + " textLen=" + (row.text ? row.text.length : 0)
                + " album=" + albumCount(row)
                + " ready=" + albumReadyCount(row)
                + " thumbs=" + photoThumbCount(row)
                + " mediaSrc=" + (hasSourceValue(row.mediaSource) ? "yes" : "no")
                + " display=" + (hasSourceValue(row.mediaDisplaySource) ? "yes" : "no")
                + " a0=" + (hasSourceValue(row.albumDisplaySource0) ? "yes" : "no")
                + " a1=" + (hasSourceValue(row.albumDisplaySource1) ? "yes" : "no")
                + " m0=" + (hasSourceValue(row.albumMediaSource0) ? "yes" : "no")
                + " m1=" + (hasSourceValue(row.albumMediaSource1) ? "yes" : "no")
                + " slot0=" + (photoThumbVisible(row, 0) ? "yes" : "no")
                + " slot1=" + (photoThumbVisible(row, 1) ? "yes" : "no")
                + " src0=" + shortLogSource(photoThumbSource(row, 0))
                + " src1=" + shortLogSource(photoThumbSource(row, 1)))
    }

    function shortLogSource(source) {
        var value = source ? ("" + source) : ""
        if (value.length <= 120) {
            return value
        }
        return value.substring(0, 44) + "..." + value.substring(value.length - 72)
    }

    function downloadAlbumMedia(row) {
        if (!row) {
            return
        }
        var requested = 0
        var count = albumCount(row)
        if (count > 10) {
            count = 10
        }
        for (var i = 0; i < count; ++i) {
            var fileId = albumRawFileId(row, i)
            if (fileId && fileId.length > 0) {
                app.downloadMediaFile(fileId)
                ++requested
            }
        }
        app.logUiEvent("album_download_requested count=" + requested)
    }

    function openLocalMediaFile(source, localPath) {
        var target = localPath && localPath.length > 0 ? localPath : source
        localStatus = app.openLocalFile(target ? target : "")
    }

    function handleMessageMediaAction(row) {
        if (!row || !row.mediaType || row.mediaType.length <= 0) {
            return
        }
        if (isPhotoRow(row)) {
            if (row.albumCount && row.albumCount > 1) {
                // a slot TapHandler within the last moment already opened the
                // exact image the user touched; don't reopen the first one
                if (new Date().getTime() - photoSlotTapMs < 700) {
                    return
                }
                if (albumLoadedCount(row) > 0) {
                    openPhotoThumb(row, 0)
                } else {
                    downloadAlbumMedia(row)
                    localStatus = ""
                }
            } else {
                openPhotoThumb(row, 0)
            }
        } else if (row.mediaType == "document") {
            saveDocumentMedia(row.fileId ? row.fileId : "", row.mediaSource ? row.mediaSource : "",
                    row.mediaLocalPath ? row.mediaLocalPath : "", row.fileName ? row.fileName : "")
        } else if (row.mediaType == "video") {
            if (row.mediaSource && row.mediaSource.length > 0) {
                openLocalMediaFile(row.mediaSource, row.mediaLocalPath ? row.mediaLocalPath : "")
            } else {
                downloadMediaFile(row.fileId ? row.fileId : "", "")
            }
        }
    }

    function logoutSession() {
        var result = app.logout()
        authScreen = "welcome"
        phoneNumberField.text = ""
        codeField.text = ""
        showMainMenu = false
        currentChatId = ""
        currentChatTitle = ""
        currentChatType = ""
        currentChatGroup = false
        focusedChatId = ""
        focusedMessageId = ""
        attachmentMenuOpen = false
        searchQuery = ""
        activeTab = 2
        chatFolder = 0
        previousScreen = "main"
        screen = "main"
        localStatus = result.indexOf("LOGOUT_PARTIAL_RESET") >= 0 ? "로그아웃 정리 중 일부 항목을 확인해 주세요." : ""
    }

    function clearChatFocus() {
        focusedChatId = ""
        if (screen == "main") {
            chatList.clearSelection()
        }
    }

    function isConfirmKey(key) {
        return key == 10 || key == 13 || key == 32
                || key == 16777220 || key == 16777221 || key == 16842752
    }

    function isUpKey(key) {
        return key == 16777235 || key == 16842754
    }

    function isDownKey(key) {
        return key == 16777237 || key == 16842756
    }

    function isBackKey(key) {
        return key == 27 || key == 16777219
    }

    function activateTopTab(tab) {
        focusedTopTab = tab
        activeTab = tab
        clearChatFocus()
    }

    function focusChat(indexPath, model) {
        if (indexPath.length > 0) {
            var row = model.data(indexPath)
            if (row && row.chatId) {
                focusedChatId = row.chatId
            }
        }
    }

    function focusChatInList(indexPath, view, model) {
        if (indexPath.length > 0) {
            view.clearSelection()
            view.select(indexPath, true)
            focusChat(indexPath, model)
        }
    }

    function focusMessage(indexPath, model) {
        if (indexPath.length > 0) {
            var row = model.data(indexPath)
            if (row && row.messageId) {
                focusedMessageId = row.messageId
            }
        }
    }

    function focusMessageInList(indexPath, view, model) {
        if (indexPath.length > 0) {
            view.clearSelection()
            view.select(indexPath, true)
            focusMessage(indexPath, model)
        }
    }

    function previewFromFields(text, mediaType) {
        var t = text ? ("" + text) : ""
        if (t.length == 0) {
            if (mediaType == "photo") {
                t = "사진"
            } else if (mediaType == "video") {
                t = "동영상"
            } else if (mediaType == "document") {
                t = "파일"
            } else {
                t = "메시지"
            }
        }
        return t.length > 60 ? t.substring(0, 60) + "..." : t
    }

    function beginReplyToMessage(messageId, text, mediaType) {
        app.logUiEvent("CTX_REPLY id=" + (messageId ? messageId : "(none)"))
        if (!messageId) {
            return
        }
        editTargetId = ""
        replyTargetId = "" + messageId
        replyPreview = previewFromFields(text, mediaType)
        emojiStripOpen = false
        messageField.requestFocus()
    }

    function beginEditMessage(messageId, outgoing, text) {
        app.logUiEvent("CTX_EDIT id=" + (messageId ? messageId : "(none)") + " out=" + outgoing)
        if (!messageId || outgoing !== true) {
            localStatus = "본인이 보낸 문자 메시지만 편집할 수 있습니다."
            return
        }
        replyTargetId = ""
        replyPreview = ""
        editTargetId = "" + messageId
        messageField.text = text ? text : ""
        updateMessageInputLines()
        messageField.requestFocus()
    }

    function cancelComposerContext() {
        if (editTargetId.length > 0) {
            messageField.text = ""
            updateMessageInputLines()
        }
        replyTargetId = ""
        replyPreview = ""
        editTargetId = ""
    }

    function copyMessageText(text) {
        app.logUiEvent("CTX_COPY len=" + (text ? ("" + text).length : 0))
        localStatus = app.copyToClipboard(text ? text : "")
    }

    function beginForwardMessage(messageId, text, mediaType) {
        app.logUiEvent("CTX_FORWARD id=" + (messageId ? messageId : "(none)"))
        if (!messageId) {
            return
        }
        forwardMessageId = "" + messageId
        forwardFromChatId = currentChatId
        forwardPreview = previewFromFields(text, mediaType)
        closeChat()
    }

    function cancelForward() {
        forwardMessageId = ""
        forwardFromChatId = ""
        forwardPreview = ""
    }

    function requestDeleteMessage(messageId) {
        app.logUiEvent("CTX_DELETE id=" + (messageId ? messageId : "(none)"))
        if (!messageId) {
            return
        }
        pendingDeleteMessageId = "" + messageId
        deleteMessageDialog.show()
    }

    function openChatRow(row) {
        if (row && row.chatId && row.chatId.length > 0) {
            if (forwardMessageId.length > 0 && forwardFromChatId.length > 0) {
                app.forwardChatMessage(row.chatId, forwardFromChatId, forwardMessageId)
                cancelForward()
            }
            if (row.isForum) {
                topicChatId = row.chatId
                topicChatTitle = row.title
                focusedChatId = row.chatId
                currentChatId = ""
                currentChatTitle = ""
                currentChatType = row.chatType ? row.chatType : ""
                currentForumTopicId = ""
                showMainMenu = false
                screen = "topics"
                localStatus = ""
                app.logUiEvent("open_forum_topics chat=" + row.chatId)
                app.requestChatTopics(row.chatId)
                return
            }
            focusedChatId = row.chatId
            currentChatId = row.chatId
            currentChatTitle = row.title
            currentChatAvatar = row.avatarSource ? row.avatarSource : ""
            currentChatType = row.chatType ? row.chatType : ""
            currentForumTopicId = ""
            currentChatGroup = currentChatType.toLowerCase().indexOf("group") >= 0
                    || currentChatType.toLowerCase().indexOf("channel") >= 0
            focusedMessageId = ""
            attachmentMenuOpen = false
            olderLoadPending = false
            olderLoadRetryPending = false
            messageAtEnd = true
            chatBottomReached = false
            pendingJumpMessageId = ""
            clearPendingAttachment()
            showMainMenu = false
            screen = "chat"
            localStatus = ""
            scrollNextMessageModelChange = true
            pendingOpenChatScrollPasses = 3
            requestMessageScrollToBottom("open_chat", 8)
            app.logUiEvent((authorized ? "open_chat_online" : "open_chat_cached_first") + " chat=" + row.chatId)
            app.openChat(row.chatId, row.title)
            // Prefill a synced draft (from this or another device) into the
            // composer; sending or clearing it updates the draft on close.
            messageField.text = row.draft && row.draft.length > 0 ? row.draft : ""
            updateMessageInputLines()
        }
    }

    function openTopicRow(row) {
        if (!row || !row.chatId || !row.forumTopicId) {
            return
        }
        focusedChatId = row.chatId
        currentChatId = row.chatId
        currentChatTitle = topicChatTitle.length > 0 ? (topicChatTitle + " · " + row.title) : row.title
        currentChatAvatar = ""
        currentChatType = "forum"
        currentForumTopicId = row.forumTopicId
        currentChatGroup = true
        focusedMessageId = ""
        attachmentMenuOpen = false
        olderLoadPending = false
        olderLoadRetryPending = false
        messageAtEnd = true
        chatBottomReached = false
        clearPendingAttachment()
        showMainMenu = false
        screen = "chat"
        localStatus = ""
        scrollNextMessageModelChange = true
        pendingOpenChatScrollPasses = 3
        requestMessageScrollToBottom("open_topic", 8)
        app.logUiEvent("open_forum_topic chat=" + row.chatId + " topic=" + row.forumTopicId)
        app.openChatTopic(row.chatId, row.title, row.forumTopicId)
    }

    function openMainMenu() {
        if (!authorized || inChat) {
            return
        }
        if (showMainMenu) {
            closeMainMenu(false)
            return
        }
        clearChatFocus()
        showMainMenu = true
    }

    function closeMainMenu(restoreFocus) {
        showMainMenu = false
        if (restoreFocus && screen == "main" && activeTab == 2) {
            chatList.requestFocus()
        }
    }

    function activateMainMenu(row) {
        if (!row || !row.action) {
            return
        }
        closeMainMenu(false)
        if (row.action == "new_chat") {
            setScreen("new_chat")
        } else if (row.action == "chats") {
            setScreen("main")
            activateTopTab(2)
            app.refreshChats()
        } else if (row.action == "contacts") {
            setScreen("main")
            activateTopTab(0)
            app.requestContacts()
        } else if (row.action == "calls") {
            comingSoonToast.show()
        } else if (row.action == "saved") {
            app.openSavedMessages()
        } else if (row.action == "settings") {
            setScreen("settings")
        } else if (row.action == "help") {
            setScreen("help")
        }
    }

    function headerTitle() {
        if (!authorized) {
            return "TGXBB10"
        }
        if (screen == "chat" && currentChatTitle.length > 0) {
            return currentChatTitle
        }
        if (screen == "main" && activeTab == 0) {
            return "연락처"
        }
        if (screen == "main" && activeTab == 1) {
            return "전화"
        }
        if (screen == "main" && activeTab == 2) {
            return "대화"
        }
        if (screen == "settings") {
            return "설정"
        }
        if (screen == "profile") {
            return "프로필"
        }
        if (screen == "sessions") {
            return "기기"
        }
        if (screen == "new_chat") {
            return "새로운 대화"
        }
        if (screen == "new_chat_pick") {
            return contactPickMode == "secret" ? "비밀 대화 시작" : "대화 시작"
        }
        if (screen == "new_group") {
            return "그룹 만들기"
        }
        if (screen == "new_channel") {
            return "채널 만들기"
        }
        if (screen == "search") {
            return "검색"
        }
        if (screen == "topics") {
            return topicChatTitle.length > 0 ? topicChatTitle : "토픽"
        }
        if (screen == "help") {
            return "도움말"
        }
        if (screen == "profile_edit") {
            return "프로필 편집"
        }
        if (screen == "storage") {
            return "데이터 및 저장공간"
        }
        return "Telegram X"
    }

    function isGroupChatType(chatType) {
        return chatType && (chatType.toLowerCase().indexOf("group") >= 0
                || chatType.toLowerCase().indexOf("channel") >= 0)
    }

    function isSecretChatType(chatType) {
        return chatType && chatType.toLowerCase().indexOf("secret") >= 0
    }

    function armDeleteDialogButtons(action, chatType) {
        // A plain 1:1 delete offers "내 쪽만" (confirm) vs "상대방 것도"
        // (custom); everything else is a simple 확인/취소.
        if (action == "delete" && !isGroupChatType(chatType) && !isSecretChatType(chatType)) {
            destructiveActionDialog.confirmButton.label = "내 쪽만 삭제"
            destructiveActionDialog.customButton.label = "상대방 것도 삭제"
        } else {
            destructiveActionDialog.confirmButton.label = "확인"
            destructiveActionDialog.customButton.label = ""
        }
    }

    function confirmDestructiveAction(action, title, body) {
        pendingDestructiveAction = action
        // in-chat action sheet operates on the currently open chat
        pendingDestructiveChatId = (action == "leave" || action == "delete") ? currentChatId : ""
        pendingDestructiveChatType = currentChatType
        armDeleteDialogButtons(action, currentChatType)
        destructiveActionDialog.title = title
        destructiveActionDialog.body = body
        destructiveActionDialog.show()
    }

    function confirmChatDelete(chatId, chatType, title) {
        if (!chatId) {
            return
        }
        var isGroup = isGroupChatType(chatType)
        pendingDestructiveAction = isGroup ? "leave" : "delete"
        pendingDestructiveChatId = "" + chatId
        pendingDestructiveChatType = chatType ? chatType : ""
        armDeleteDialogButtons(pendingDestructiveAction, pendingDestructiveChatType)
        destructiveActionDialog.title = isGroup ? "대화방 나가기" : "대화방 삭제"
        destructiveActionDialog.body = (title && title.length > 0 ? ("\"" + title + "\"\n") : "")
                + (isGroup ? "이 대화방에서 나가고 목록에서 삭제할까요?" : "이 대화를 목록에서 삭제할까요?")
        destructiveActionDialog.show()
    }

    function headerSubtitle() {
        if (!authorized) {
            return app.authStateKnown ? "텔레그램으로 로그인" : "연결 중"
        }
        if (screen == "main" && activeTab == 2) {
            return app.statusText
        }
        if (screen == "topics") {
            return "토픽"
        }
        return "BlackBerry 10 네이티브"
    }

    onCreationCompleted: {
        localStatus = ""
        enterSendsMessage = app.uiPreference("enter_sends", "1") == "1"
        compactChatList = app.uiPreference("compact_chats", "0") == "1"
        app.privateChatReady.connect(function(chatId, title, chatType) {
            openChatRow({ chatId: "" + chatId, title: title ? title : "",
                    chatType: chatType && chatType.length > 0 ? chatType : "private" })
        })
        app.toastRequested.connect(function(message) {
            if (message && message.length > 0) {
                errorToast.body = message
                errorToast.show()
            }
        })
        app.openUrlRequested.connect(function(url) {
            if (url && url.length > 0) {
                app.openExternalUrl(url)
            }
        })
    }

    onAuthorizedChanged: {
        if (authorized) {
            app.refreshChats()
            if (inChat && currentChatId.length > 0) {
                scrollNextMessageModelChange = true
                pendingOpenChatScrollPasses = 3
                chatBottomReached = false
                requestMessageScrollToBottom("authorized_open_chat", 8)
                if (currentForumTopicId.length > 0) {
                    app.openChatTopic(currentChatId, currentChatTitle, currentForumTopicId)
                } else {
                    app.openChat(currentChatId, currentChatTitle)
                }
            } else {
                setScreen("main")
            }
            maybeShowContactPrompt()
        }
    }

    onLocalStatusChanged: {
        if (localStatus.length > 0) {
            app.logUiEvent("LOCAL_STATUS " + localStatus)
        }
    }

    onMainAvailableChanged: {
        if (!mainAvailable) {
            currentChatId = ""
            currentChatTitle = ""
            currentChatType = ""
            currentForumTopicId = ""
            currentChatGroup = false
            focusedMessageId = ""
            attachmentMenuOpen = false
            showMainMenu = false
            screen = "main"
            authScreen = "welcome"
            phoneNumberField.text = ""
            codeField.text = ""
        }
    }

    onActiveTabChanged: {
        if (activeTab == 1 || activeTab == 2) {
            focusedTopTab = activeTab
        }
        if (authorized && activeTab == 0) {
            app.requestContacts()
        }
        if (authorized && activeTab == 2 && !inChat) {
            app.refreshChats()
        }
    }

    function cancelAutoScroll() {
        pendingMessageScrollAttempts = 0
        pendingOpenChatScrollPasses = 0
        scrollNextMessageModelChange = false
    }

    function scrollToMessageId(messageId) {
        if (!messageId || messageId.length == 0) {
            return false
        }
        for (var i = 0; i < messageModel.size(); ++i) {
            var row = messageModel.data([ i ])
            if (row && ("" + row.messageId) == ("" + messageId)) {
                messageList.scrollToItem([ i ], ScrollAnimation.None)
                focusedMessageId = "" + messageId
                return true
            }
        }
        return false
    }

    function jumpToMessageId(messageId) {
        if (!messageId || messageId.length == 0) {
            return
        }
        cancelAutoScroll()
        chatBottomReached = true
        if (scrollToMessageId(messageId)) {
            pendingJumpMessageId = ""
            return
        }
        // Not loaded yet — ask the backend for the surrounding page and
        // scroll once the history lands (onMessageRevisionMirrorChanged).
        pendingJumpMessageId = "" + messageId
        app.jumpToMessage(messageId)
    }

    function toggleGroupMember(row) {
        if (!row || !row.userId) {
            return
        }
        var ids = groupPickIds.slice(0)
        var names = groupPickNames.slice(0)
        var idx = ids.indexOf("" + row.userId)
        if (idx >= 0) {
            ids.splice(idx, 1)
            names.splice(idx, 1)
        } else {
            ids.push("" + row.userId)
            names.push(row.name && row.name.length > 0 ? row.name : ("사용자 " + row.userId))
        }
        groupPickIds = ids
        groupPickNames = names
        groupPickSummary = ids.length > 0
                ? ("선택됨 " + ids.length + "명: " + names.join(", "))
                : ""
    }

    function tryLoadOlderMessages() {
        if (!inChat || messageCountMirror <= 0 || olderLoadPending) {
            return
        }
        // Arm the guard BEFORE calling in: the cached path inserts rows and
        // emits messageCountChanged synchronously during the call, and in a
        // short chat (atEnd true even at the top) the count handler would
        // otherwise arm a follow-scroll that yanks the view to the bottom.
        olderLoadPending = true
        var loadResult = app.loadOlderMessages()
        if (loadResult == "LOADING") {
            // Server page in flight; repositioning happens on olderLoadTick.
            olderLoadAnchorCount = messageCountMirror
            return
        }
        olderLoadPending = false
        if (loadResult.indexOf("CACHED") == 0) {
            // Rows came synchronously from the local cache queue; keep the
            // previously-top message on screen so the view visibly grows up.
            var cachedCount = parseInt(loadResult.substring(7), 10)
            if (cachedCount > 0) {
                messageList.scrollToItem([ cachedCount ], ScrollAnimation.None)
            }
        } else if (loadResult == "BUSY") {
            // The initial history is still streaming. atBeginning only fires
            // on transitions, so retry on a tick instead of going dead.
            olderLoadRetryPending = true
            app.requestUiTick(400)
        }
    }

    onMessageCountMirrorChanged: {
        if (olderLoadPending) {
            return
        }
        if (focusNextOutgoingMessage) {
            focusLatestOutgoingMessage()
            focusNextOutgoingMessage = false
        } else if (scrollNextMessageModelChange && (!chatBottomReached || messageAtEnd)) {
            requestMessageScrollToBottom("message_count", 6)
        } else if (messageAtEnd) {
            // Follow new incoming messages only when the user is already at
            // the bottom; never yank them down while reading older history.
            requestMessageScrollToBottom("message_count_follow", 4)
        }
    }

    onMessageRevisionMirrorChanged: {
        if (olderLoadPending) {
            // An older page is streaming in above the viewport; repositioning
            // happens on olderLoadTick, not on unrelated revision bumps.
            return
        }
        if (pendingJumpMessageId.length > 0) {
            if (scrollToMessageId(pendingJumpMessageId)) {
                pendingJumpMessageId = ""
            }
            return
        }
        if (inChat && pendingOpenChatScrollPasses > 0) {
            pendingOpenChatScrollPasses = pendingOpenChatScrollPasses - 1
            if (!chatBottomReached || messageAtEnd) {
                requestMessageScrollToBottom("message_revision", 8)
            }
        }
    }

    onOlderLoadTickMirrorChanged: {
        if (!olderLoadPending) {
            return
        }
        olderLoadPending = false
        var inserted = app.olderLoadInserted()
        if (inserted > 0) {
            messageList.scrollToItem([ inserted ], ScrollAnimation.None)
        }
    }

    onUiTickMirrorChanged: {
        runPendingMessageScroll()
        if (olderLoadRetryPending) {
            olderLoadRetryPending = false
            if (inChat && messageScrollState.atBeginning) {
                tryLoadOlderMessages()
            }
        }
    }

    onSmsCodeRequestResultMirrorChanged: {
        if (smsCodeRequestResultMirror.length > 0) {
            handlePhoneCodeResult(smsCodeRequestResultMirror)
        }
    }

    shortcuts: [
        Shortcut {
            key: "Escape"
            onTriggered: {
                navigateBack()
            }
        },
        DeviceShortcut {
            type: DeviceShortcuts.BackTap
            onTriggered: {
                navigateBack()
            }
        },
        DeviceShortcut {
            type: DeviceShortcuts.MenuTap
            onTriggered: {
                if (screen == "main") {
                    openMainMenu()
                }
            }
        }
    ]

    attachedObjects: [
        TextStyleDefinition {
            id: pretendardTextStyle
            rules: [
                FontFaceRule {
                    source: "fonts/Pretendard-Regular.ttf"
                    fontFamily: "Pretendard"
                }
            ]
            fontFamily: "Pretendard, sans-serif"
        },
        SystemDialog {
            id: contactSyncDialog
            title: "연락처를 찾습니다"
            body: "친구들, 가족과 연락하는 데 도움을 받으려면, 텔레그램 X BB10의 연락처 접근을 허용해 주세요."
            confirmButton.label: "허용"
            cancelButton.label: "안 함"

            onFinished: {
                if (result == SystemUiResult.ConfirmButtonSelection) {
                    app.setContactSyncPreference("allow")
                    localStatus = app.importDeviceContacts()
                    app.requestContacts()
                    contactSyncToast.show()
                } else {
                    app.setContactSyncPreference("deny")
                    localStatus = ""
                }
            }
        },
        SystemToast {
            id: comingSoonToast
            body: "추후 지원될 기능입니다."
        },
        SystemToast {
            id: errorToast
            body: ""
        },
        SystemDialog {
            id: terminateSessionDialog
            title: "세션 종료"
            confirmButton.label: "종료"
            cancelButton.label: "취소"

            onFinished: {
                if (result == SystemUiResult.ConfirmButtonSelection && pendingTerminateSessionId.length > 0) {
                    localStatus = app.terminateSession(pendingTerminateSessionId)
                }
                pendingTerminateSessionId = ""
            }
        },
        SystemPrompt {
            id: twoFaOldPrompt
            title: "2단계 인증"
            body: "현재 비밀번호를 입력해 주세요. 처음 설정하는 경우 비워 두세요."
            inputField.emptyText: "현재 비밀번호 (없으면 비움)"
            confirmButton.label: "다음"
            cancelButton.label: "취소"

            onFinished: {
                if (result == SystemUiResult.ConfirmButtonSelection) {
                    pendingTwoFaOld = inputFieldTextEntry()
                    twoFaNewPrompt.inputField.defaultText = ""
                    twoFaNewPrompt.show()
                } else {
                    pendingTwoFaOld = ""
                }
            }
        },
        SystemPrompt {
            id: twoFaNewPrompt
            title: "새 비밀번호"
            body: "새 2단계 인증 비밀번호를 입력해 주세요."
            inputField.emptyText: "새 비밀번호"
            confirmButton.label: "설정"
            cancelButton.label: "취소"

            onFinished: {
                if (result == SystemUiResult.ConfirmButtonSelection) {
                    localStatus = app.setTwoFactorPassword(pendingTwoFaOld, inputFieldTextEntry())
                }
                pendingTwoFaOld = ""
            }
        },
        SystemToast {
            id: contactSyncToast
            body: "연락처를 동기화하는 중입니다."
        },
        SystemPrompt {
            id: vpsUrlPrompt
            title: "VPS 서버 URL"
            body: "알림을 받을 개인 VPS 푸시 서버 주소를 입력해 주세요."
            inputField.emptyText: "http://vps.example.com:8443"
            confirmButton.label: "저장"
            cancelButton.label: "취소"

            onFinished: {
                if (result == SystemUiResult.ConfirmButtonSelection) {
                    localStatus = app.setPrivatePushVpsUrl(inputFieldTextEntry())
                    reloadNotificationSettings()
                }
            }
        },
        SystemDialog {
            id: destructiveActionDialog
            title: "확인"
            body: "이 작업을 진행할까요?"
            confirmButton.label: "확인"
            cancelButton.label: "취소"

            onFinished: {
                var confirmed = result == SystemUiResult.ConfirmButtonSelection
                var custom = result == SystemUiResult.CustomButtonSelection
                if ((confirmed || custom) && pendingDestructiveAction.length > 0) {
                    if (pendingDestructiveAction == "leave" || pendingDestructiveAction == "delete") {
                        var wasCurrent = (currentChatId.length > 0
                                && pendingDestructiveChatId == currentChatId)
                        // custom = "상대방 것도 삭제" (1:1에서만 노출);
                        // confirm = 내 쪽만 (그룹/비밀은 플래그가 무시된다)
                        localStatus = app.leaveOrDeleteChat(pendingDestructiveChatId,
                                pendingDestructiveChatType, custom)
                        if (wasCurrent) {
                            // The open chat is gone — jump to the chat list from
                            // wherever we are (the delete button lives on the
                            // chat info screen, not the chat itself).
                            currentChatId = ""
                            currentChatTitle = ""
                            currentChatType = ""
                            currentForumTopicId = ""
                            currentChatGroup = false
                            focusedMessageId = ""
                            setScreen("main")
                            activateTopTab(2)
                            app.refreshChats()
                        }
                    } else if (confirmed) {
                        localStatus = app.runCurrentChatAction(pendingDestructiveAction)
                    }
                }
                destructiveActionDialog.confirmButton.label = "확인"
                destructiveActionDialog.customButton.label = ""
                pendingDestructiveAction = ""
                pendingDestructiveChatId = ""
                pendingDestructiveChatType = ""
            }
        },
        SystemDialog {
            id: deleteMessageDialog
            title: "메시지 삭제"
            body: "이 메시지를 모두에게서 삭제할까요?"
            confirmButton.label: "삭제"
            cancelButton.label: "취소"

            onFinished: {
                if (result == SystemUiResult.ConfirmButtonSelection && pendingDeleteMessageId.length > 0) {
                    localStatus = app.deleteChatMessage(pendingDeleteMessageId, true)
                }
                pendingDeleteMessageId = ""
            }
        },
        SystemDialog {
            id: clearCachedDataDialog
            title: "저장된 데이터 삭제"
            body: "기기에 저장된 채팅 목록, 메시지 캐시, 프로필 사진 캐시를 삭제할까요?"
            confirmButton.label: "삭제"
            cancelButton.label: "취소"

            onFinished: {
                if (result == SystemUiResult.ConfirmButtonSelection) {
                    app.logUiEvent("clear_cached_data_confirmed")
                    localStatus = app.clearCachedData()
                } else {
                    app.logUiEvent("clear_cached_data_cancelled")
                }
            }
        },
        Sheet {
            id: imageViewerSheet

            onClosed: {
                page.imageViewerSource = ""
                page.imageViewerZoom = 1.0
                page.imageViewerPinchBaseZoom = 1.0
                page.imageViewerPivotX = 360
                page.imageViewerPivotY = 360
                page.imageViewerLastLoggedZoom = 1.0
                page.imageViewerPinchLogTick = 0
            }

            content: Page {
                actionBarVisibility: ChromeVisibility.Hidden
                shortcuts: [
                    Shortcut {
                        key: "Escape"
                        onTriggered: {
                            page.closeImageViewer()
                        }
                    },
                    DeviceShortcut {
                        type: DeviceShortcuts.BackTap
                        onTriggered: {
                            page.closeImageViewer()
                        }
                    }
                ]

                Container {
                    background: Color.Black
                    horizontalAlignment: HorizontalAlignment.Fill
                    verticalAlignment: VerticalAlignment.Fill
                    layout: DockLayout {
                    }

                    ScrollView {
                        id: imageViewerScrollView
                        implicitLayoutAnimationsEnabled: false
                        horizontalAlignment: HorizontalAlignment.Fill
                        verticalAlignment: VerticalAlignment.Fill
                        scrollViewProperties {
                            scrollMode: ScrollMode.Both
                            pinchToZoomEnabled: true
                            minContentScale: 1.0
                            maxContentScale: 5.0
                        }

                        Container {
                            implicitLayoutAnimationsEnabled: false
                            preferredWidth: 720
                            preferredHeight: 720
                            minWidth: 720
                            minHeight: 720
                            layout: DockLayout {
                            }

                            ImageView {
                                implicitLayoutAnimationsEnabled: false
                                imageSource: page.imageViewerSource
                                preferredWidth: 720
                                preferredHeight: 720
                                horizontalAlignment: HorizontalAlignment.Fill
                                verticalAlignment: VerticalAlignment.Fill
                                scalingMethod: ScalingMethod.AspectFit
                            }
                        }
                    }

                    Container {
                        background: Color.create("#cc000000")
                        horizontalAlignment: HorizontalAlignment.Fill
                        verticalAlignment: VerticalAlignment.Top
                        preferredHeight: 74
                        minHeight: 74
                        leftPadding: 14
                        rightPadding: 8
                        topPadding: 8
                        bottomPadding: 8
                        layout: StackLayout {
                            orientation: LayoutOrientation.LeftToRight
                        }

                        Label {
                            text: "사진"
                            verticalAlignment: VerticalAlignment.Center
                            layoutProperties: StackLayoutProperties {
                                spaceQuota: 1
                            }
                            textStyle.color: Color.White
                            textStyle.base: pretendardTextStyle.style
                            textStyle.fontSize: FontSize.Medium
                        }

                        Button {
                            text: "닫기"
                            preferredWidth: 130
                            verticalAlignment: VerticalAlignment.Center
                            onClicked: {
                                page.closeImageViewer()
                            }
                        }
                    }
                }
            }
        },
        FilePicker {
            id: attachmentPhotoPicker
            mode: FilePickerMode.PickerMultiple
            type: FileType.Picture
            title: "사진 선택"
            directories: [ "/accounts/1000/shared/camera", "/accounts/1000/shared/photos", "/accounts/1000/shared/downloads" ]

            onFileSelected: {
                if (selectedFiles && selectedFiles.length > 0) {
                    page.queuePhotoAttachments(selectedFiles)
                }
            }

            onCanceled: {
                page.pendingAttachmentCaption = ""
                page.localStatus = ""
            }
        },
        FilePicker {
            id: profilePhotoPicker
            mode: FilePickerMode.Picker
            type: FileType.Picture
            title: "프로필 사진 선택"
            directories: [ "/accounts/1000/shared/camera", "/accounts/1000/shared/photos", "/accounts/1000/shared/downloads" ]

            onFileSelected: {
                if (selectedFiles && selectedFiles.length > 0) {
                    page.localStatus = app.updateProfilePhoto(selectedFiles[0])
                }
            }

            onCanceled: {
                page.localStatus = "프로필 사진 변경을 취소했습니다."
            }
        },
        FilePicker {
            id: attachmentFilePicker
            mode: FilePickerMode.Picker
            type: FileType.Other
            title: "파일 선택"
            directories: [ "/accounts/1000/shared/downloads", "/accounts/1000/shared/documents", "/accounts/1000/shared/misc" ]

            onFileSelected: {
                if (selectedFiles && selectedFiles.length > 0) {
                    page.handleAttachmentPicked(selectedFiles[0], "file")
                }
            }

            onCanceled: {
                page.pendingAttachmentCaption = ""
                page.localStatus = ""
            }
        },
        FilePicker {
            id: attachmentVideoPicker
            mode: FilePickerMode.Picker
            type: FileType.Other
            title: "동영상 선택"
            directories: [ "/accounts/1000/shared/videos", "/accounts/1000/shared/camera", "/accounts/1000/shared/downloads" ]

            onFileSelected: {
                if (selectedFiles && selectedFiles.length > 0) {
                    page.handleAttachmentPicked(selectedFiles[0], "video")
                }
            }

            onCanceled: {
                page.pendingAttachmentCaption = ""
                page.localStatus = ""
            }
        },
        FilePicker {
            id: mediaSavePicker
            mode: FilePickerMode.Saver
            type: FileType.Other
            title: "파일 저장"
            allowOverwrite: true
            directories: [ "/accounts/1000/shared/downloads", "/accounts/1000/shared/documents", "/accounts/1000/shared/misc" ]

            onFileSelected: {
                if (selectedFiles && selectedFiles.length > 0) {
                    var sourcePath = page.pendingMediaSaveLocalPath && page.pendingMediaSaveLocalPath.length > 0
                            ? page.pendingMediaSaveLocalPath : page.pendingMediaSaveSource
                    if (page.pendingMediaSaveFileId && page.pendingMediaSaveFileId.length > 0) {
                        page.localStatus = app.downloadMediaFileTo(page.pendingMediaSaveFileId, selectedFiles[0])
                    } else if (sourcePath && sourcePath.length > 0) {
                        page.localStatus = app.copyMediaFileTo(sourcePath, selectedFiles[0])
                    } else {
                        page.localStatus = "저장할 파일 정보가 없습니다."
                    }
                }
                page.pendingMediaSaveFileId = ""
                page.pendingMediaSaveSource = ""
                page.pendingMediaSaveLocalPath = ""
            }

            onCanceled: {
                page.pendingMediaSaveFileId = ""
                page.pendingMediaSaveSource = ""
                page.pendingMediaSaveLocalPath = ""
                page.localStatus = "저장을 취소했습니다."
            }
        }
    ]

    Container {
        background: Color.create("#050505")
        horizontalAlignment: HorizontalAlignment.Fill
        verticalAlignment: VerticalAlignment.Fill
        layout: StackLayout {
        }

        Container {
            id: header
            visible: mainAvailable && screen != "main"
            enabled: !page.attachmentMenuOpen
            background: Color.create("#101010")
            horizontalAlignment: HorizontalAlignment.Fill
            leftPadding: 10
            rightPadding: 10
            topPadding: 10
            bottomPadding: 10
            layout: StackLayout {
                orientation: LayoutOrientation.LeftToRight
            }

            ImageButton {
                preferredWidth: 54
                preferredHeight: 54
                defaultImageSource: inChat || screen != "main" ? "asset:///icons/back.png" : "asset:///icons/menu.png"
                pressedImageSource: inChat || screen != "main" ? "asset:///icons/back.png" : "asset:///icons/menu.png"
                verticalAlignment: VerticalAlignment.Center
                onClicked: {
                    if (inChat || screen != "main") {
                        navigateBack()
                    } else {
                        openMainMenu()
                    }
                }
            }

            Container {
                verticalAlignment: VerticalAlignment.Center
                leftMargin: 8
                layoutProperties: StackLayoutProperties {
                    spaceQuota: 1
                }

                Container {
                    layout: StackLayout {
                        orientation: LayoutOrientation.LeftToRight
                    }

                    ImageView {
                        visible: inChat && currentChatType == "chatTypeSecret"
                        implicitLayoutAnimationsEnabled: false
                        imageSource: "asset:///icons/lock.png"
                        preferredWidth: 32
                        preferredHeight: 32
                        rightMargin: 8
                        verticalAlignment: VerticalAlignment.Center
                        scalingMethod: ScalingMethod.AspectFit
                    }

                    Label {
                        text: headerTitle()
                        textStyle.color: Color.White
                        textStyle.base: pretendardTextStyle.style
                        textStyle.fontWeight: FontWeight.Normal
                        textStyle.fontSize: FontSize.Medium
                        multiline: false
                    }

                    Label {
                        visible: inChat && app.currentPeerDetail.length > 0
                        text: app.currentPeerDetail
                        leftMargin: 10
                        verticalAlignment: VerticalAlignment.Bottom
                        bottomMargin: 3
                        textStyle.color: Color.create("#8fb8e8")
                        textStyle.base: pretendardTextStyle.style
                        textStyle.fontSize: FontSize.XXSmall
                        multiline: false
                    }
                }

                Label {
                    text: headerSubtitle()
                    visible: !inChat
                    textStyle.color: Color.create("#9a9a9a")
                    textStyle.base: pretendardTextStyle.style
                    textStyle.fontSize: FontSize.XXSmall
                    multiline: false
                }
            }

            ImageButton {
                visible: authorized && !inChat
                preferredWidth: 52
                preferredHeight: 52
                defaultImageSource: "asset:///icons/search.png"
                pressedImageSource: "asset:///icons/search.png"
                verticalAlignment: VerticalAlignment.Center
                onClicked: {
                    setScreen("search")
                }
            }

            ImageButton {
                visible: false
                preferredWidth: 52
                preferredHeight: 52
                defaultImageSource: "asset:///icons/phone.png"
                pressedImageSource: "asset:///icons/phone.png"
                verticalAlignment: VerticalAlignment.Center
                onClicked: {
                    localStatus = app.runCurrentChatAction("call")
                }
            }

            ImageButton {
                visible: authorized && (inChat || screen == "main")
                preferredWidth: 52
                preferredHeight: 52
                defaultImageSource: "asset:///icons/more.png"
                pressedImageSource: "asset:///icons/more.png"
                verticalAlignment: VerticalAlignment.Center
                onClicked: {
                    if (inChat) {
                        setScreen("profile")
                    } else if (screen == "main") {
                        setScreen("settings")
                    }
                }
            }
        }

        Container {
            visible: inChat && app.pinnedText.length > 0
            background: Color.create("#0d1b2a")
            horizontalAlignment: HorizontalAlignment.Fill
            layout: DockLayout {
            }

            Container {
                leftPadding: 16
                rightPadding: 16
                topPadding: 8
                bottomPadding: 8
                horizontalAlignment: HorizontalAlignment.Fill

                Label {
                    text: "📌 " + app.pinnedText
                    textStyle.color: Color.create("#8fb8e8")
                    textStyle.base: pretendardTextStyle.style
                    textStyle.fontSize: FontSize.XSmall
                    multiline: false
                }
            }

            ImageButton {
                defaultImageSource: "asset:///icons/transparent.png"
                pressedImageSource: "asset:///icons/transparent.png"
                horizontalAlignment: HorizontalAlignment.Fill
                verticalAlignment: VerticalAlignment.Fill
                onClicked: {
                    app.logUiEvent("pinned_tap id=" + app.pinnedMessageId)
                    jumpToMessageId(app.pinnedMessageId)
                }
            }
        }

        Container {
            id: authCheckingPane
            visible: !mainAvailable && !authorized && !app.authStateKnown
            background: Color.create("#111111")
            leftPadding: 30
            rightPadding: 30
            topPadding: 42
            bottomPadding: 30
            horizontalAlignment: HorizontalAlignment.Fill
            verticalAlignment: VerticalAlignment.Fill
            layoutProperties: StackLayoutProperties {
                spaceQuota: 1
            }
            layout: StackLayout {
            }

            ImageView {
                imageSource: "asset:///icons/telegram.png"
                preferredWidth: 184
                preferredHeight: 184
                topMargin: 210
                horizontalAlignment: HorizontalAlignment.Center
            }

            ActivityIndicator {
                running: authCheckingPane.visible
                preferredWidth: 70
                preferredHeight: 70
                topMargin: 34
                horizontalAlignment: HorizontalAlignment.Center
            }

            Label {
                text: app.statusText
                visible: app.statusText.length > 0
                topMargin: 24
                horizontalAlignment: HorizontalAlignment.Center
                multiline: true
                textStyle.color: Color.create("#9a9a9a")
                textStyle.base: pretendardTextStyle.style
                textStyle.fontSize: FontSize.Small
                textStyle.textAlign: TextAlign.Center
            }
        }

        Container {
            id: welcomePane
            visible: !mainAvailable && !authorized && app.authStateKnown && authScreen == "welcome"
            background: Color.create("#111111")
            leftPadding: 30
            rightPadding: 30
            topPadding: 38
            bottomPadding: 30
            horizontalAlignment: HorizontalAlignment.Fill
            verticalAlignment: VerticalAlignment.Fill
            layoutProperties: StackLayoutProperties {
                spaceQuota: 1
            }
            layout: StackLayout {
            }

            Container {
                verticalAlignment: VerticalAlignment.Center
                horizontalAlignment: HorizontalAlignment.Fill
                topMargin: 170
                layout: StackLayout {
                }

                ImageView {
                    imageSource: "asset:///icons/telegram.png"
                    preferredWidth: 236
                    preferredHeight: 236
                    horizontalAlignment: HorizontalAlignment.Center
                }

                Label {
                    text: "텔레그램 X BB10"
                    topMargin: 28
                    horizontalAlignment: HorizontalAlignment.Center
                    textStyle.color: Color.White
                    textStyle.base: pretendardTextStyle.style
                    textStyle.fontSize: FontSize.Large
                    textStyle.fontWeight: FontWeight.Normal
                }

                Button {
                    text: "시작하기"
                    topMargin: 66
                    horizontalAlignment: HorizontalAlignment.Fill
                    onClicked: {
                        authScreen = "phone"
                        localStatus = ""
                    }
                }

                Label {
                    text: app.statusText
                    visible: app.statusText.length > 0
                    topMargin: 22
                    horizontalAlignment: HorizontalAlignment.Center
                    multiline: true
                    textStyle.color: Color.create("#8f8f8f")
                    textStyle.base: pretendardTextStyle.style
                    textStyle.fontSize: FontSize.XSmall
                    textStyle.textAlign: TextAlign.Center
                }

            }
        }

        Container {
            id: phonePane
            visible: !mainAvailable && !authorized && app.authStateKnown && authScreen == "phone"
            background: Color.create("#111111")
            horizontalAlignment: HorizontalAlignment.Fill
            verticalAlignment: VerticalAlignment.Fill
            layoutProperties: StackLayoutProperties {
                spaceQuota: 1
            }
            layout: StackLayout {
            }

            Container {
                background: Color.create("#1b1b1b")
                horizontalAlignment: HorizontalAlignment.Fill
                leftPadding: 30
                rightPadding: 10
                topPadding: 22
                bottomPadding: 18
                layout: StackLayout {
                    orientation: LayoutOrientation.LeftToRight
                }

                Label {
                    text: "전화번호"
                    verticalAlignment: VerticalAlignment.Center
                    layoutProperties: StackLayoutProperties {
                        spaceQuota: 1
                    }
                    textStyle.color: Color.White
                    textStyle.base: pretendardTextStyle.style
                    textStyle.fontSize: FontSize.Large
                    textStyle.fontWeight: FontWeight.Normal
                }
            }

            Container {
                leftPadding: 30
                rightPadding: 30
                topPadding: 34
                horizontalAlignment: HorizontalAlignment.Fill
                layout: StackLayout {
                }

                Label {
                    text: "국가"
                    textStyle.color: Color.create("#868686")
                    textStyle.base: pretendardTextStyle.style
                    textStyle.fontSize: FontSize.Small
                }

                Button {
                    text: selectedCountryName
                    topMargin: 8
                    horizontalAlignment: HorizontalAlignment.Fill
                    onClicked: {
                        countrySearchQuery = ""
                        authScreen = "country"
                        localStatus = ""
                    }
                }

                Container {
                    preferredHeight: 2
                    horizontalAlignment: HorizontalAlignment.Fill
                    topMargin: 16
                    background: Color.create("#151515")
                }

                Container {
                    topMargin: 34
                    horizontalAlignment: HorizontalAlignment.Fill
                    layout: StackLayout {
                        orientation: LayoutOrientation.LeftToRight
                    }

                    Container {
                        preferredWidth: 122
                        verticalAlignment: VerticalAlignment.Bottom
                        layout: StackLayout {
                        }

                        Label {
                            text: "+  " + selectedCountryCode
                            textStyle.color: Color.White
                            textStyle.base: pretendardTextStyle.style
                            textStyle.fontSize: FontSize.Medium
                        }

                        Container {
                            preferredHeight: 2
                            horizontalAlignment: HorizontalAlignment.Fill
                            topMargin: 16
                            background: Color.create("#151515")
                        }
                    }

                    Container {
                        leftMargin: 40
                        verticalAlignment: VerticalAlignment.Bottom
                        layoutProperties: StackLayoutProperties {
                            spaceQuota: 1
                        }
                        layout: StackLayout {
                        }

                        TextField {
                            id: phoneNumberField
                            hintText: "전화번호"
                            inputMode: TextFieldInputMode.PhoneNumber
                            textFormat: TextFormat.Plain
                            horizontalAlignment: HorizontalAlignment.Fill
                            focusHighlightEnabled: true
                        }

                        Container {
                            preferredHeight: 4
                            horizontalAlignment: HorizontalAlignment.Fill
                            background: Color.create("#2e2e2e")
                        }
                    }
                }

                Label {
                    text: "회원님의 새 번호로 인증 코드가 담긴 SMS를 보내드립니다."
                    topMargin: 32
                    multiline: true
                    textStyle.color: Color.create("#868686")
                    textStyle.base: pretendardTextStyle.style
                    textStyle.fontSize: FontSize.Small
                }

                Button {
                    text: "인증 코드 받기"
                    topMargin: 34
                    horizontalAlignment: HorizontalAlignment.Fill
                    enabled: !authBusy
                    onClicked: {
                        requestPhoneCode()
                    }
                }

                ActivityIndicator {
                    running: authBusy
                    visible: authBusy
                    topMargin: 26
                    preferredWidth: 66
                    preferredHeight: 66
                    horizontalAlignment: HorizontalAlignment.Center
                }
            }
        }

        Container {
            id: countryPane
            visible: !mainAvailable && !authorized && app.authStateKnown && authScreen == "country"
            background: Color.create("#111111")
            horizontalAlignment: HorizontalAlignment.Fill
            verticalAlignment: VerticalAlignment.Fill
            layoutProperties: StackLayoutProperties {
                spaceQuota: 1
            }
            layout: StackLayout {
            }

            Container {
                background: Color.create("#1b1b1b")
                horizontalAlignment: HorizontalAlignment.Fill
                leftPadding: 30
                rightPadding: 10
                topPadding: 22
                bottomPadding: 18
                layout: StackLayout {
                    orientation: LayoutOrientation.LeftToRight
                }

                Label {
                    text: "전화번호"
                    verticalAlignment: VerticalAlignment.Center
                    layoutProperties: StackLayoutProperties {
                        spaceQuota: 1
                    }
                    textStyle.color: Color.White
                    textStyle.base: pretendardTextStyle.style
                    textStyle.fontSize: FontSize.Large
                    textStyle.fontWeight: FontWeight.Normal
                }
            }

            ScrollView {
                scrollViewProperties {
                    scrollMode: ScrollMode.Vertical
                }
                horizontalAlignment: HorizontalAlignment.Fill
                layoutProperties: StackLayoutProperties {
                    spaceQuota: 1
                }

                Container {
                    leftPadding: 30
                    rightPadding: 30
                    topPadding: 34
                    horizontalAlignment: HorizontalAlignment.Fill
                    layout: StackLayout {
                    }

                    Label {
                        text: "국가"
                        textStyle.color: Color.create("#868686")
                        textStyle.base: pretendardTextStyle.style
                        textStyle.fontSize: FontSize.Small
                    }

                    TextField {
                        id: countrySearchField
                        text: countrySearchQuery
                        hintText: selectedCountryName
                        textFormat: TextFormat.Plain
                        horizontalAlignment: HorizontalAlignment.Fill
                        focusHighlightEnabled: true
                        onTextChanging: {
                            countrySearchQuery = text
                        }
                    }

                    Container {
                        preferredHeight: 4
                        horizontalAlignment: HorizontalAlignment.Fill
                        background: Color.create("#2e2e2e")
                    }

                    Button {
                        text: "아프가니스탄    +93"
                        visible: countryFilterMatches("아프가니스탄", "93", "afghan afghanistan")
                        horizontalAlignment: HorizontalAlignment.Fill
                        topMargin: 18
                        onClicked: {
                            chooseCountry("아프가니스탄", "93")
                        }
                    }

                    Button {
                        text: "알바니아    +355"
                        visible: countryFilterMatches("알바니아", "355", "albania")
                        horizontalAlignment: HorizontalAlignment.Fill
                        onClicked: {
                            chooseCountry("알바니아", "355")
                        }
                    }

                    Button {
                        text: "알제리    +21"
                        visible: countryFilterMatches("알제리", "21", "algeria")
                        horizontalAlignment: HorizontalAlignment.Fill
                        onClicked: {
                            chooseCountry("알제리", "21")
                        }
                    }

                    Button {
                        text: "알제리    +213"
                        visible: countryFilterMatches("알제리", "213", "algeria")
                        horizontalAlignment: HorizontalAlignment.Fill
                        onClicked: {
                            chooseCountry("알제리", "213")
                        }
                    }

                    Button {
                        text: "아메리칸 사모아    +1684"
                        visible: countryFilterMatches("아메리칸 사모아", "1684", "america samoa american samoa")
                        horizontalAlignment: HorizontalAlignment.Fill
                        onClicked: {
                            chooseCountry("아메리칸 사모아", "1684")
                        }
                    }

                    Button {
                        text: "대한민국    +82"
                        visible: countryFilterMatches("대한민국", "82", "korea south korea republic of korea korean")
                        horizontalAlignment: HorizontalAlignment.Fill
                        onClicked: {
                            chooseCountry("대한민국", "82")
                        }
                    }

                    Container {
                        visible: false
                        preferredHeight: 96
                        horizontalAlignment: HorizontalAlignment.Fill
                        focusPolicy: FocusPolicy.KeyAndTouch
                        background: focused ? Color.create("#262626") : Color.create("#111111")
                        topMargin: 18
                        gestureHandlers: [
                            TapHandler {
                                onTapped: {
                                    chooseCountry("아프가니스탄", "93")
                                }
                            }
                        ]
                        shortcuts: [
                            Shortcut {
                                key: "Enter"
                                onTriggered: {
                                    chooseCountry("아프가니스탄", "93")
                                }
                            }
                        ]
                        layout: StackLayout {
                            orientation: LayoutOrientation.LeftToRight
                        }

                        Label {
                            text: "아프가니스탄"
                            verticalAlignment: VerticalAlignment.Center
                            layoutProperties: StackLayoutProperties {
                                spaceQuota: 1
                            }
                            textStyle.color: Color.White
                            textStyle.base: pretendardTextStyle.style
                            textStyle.fontSize: FontSize.Medium
                        }

                        Label {
                            text: "+93"
                            verticalAlignment: VerticalAlignment.Center
                            textStyle.color: Color.create("#8f8f8f")
                            textStyle.base: pretendardTextStyle.style
                            textStyle.fontSize: FontSize.Medium
                        }
                    }

                    Container {
                        preferredHeight: 1
                        horizontalAlignment: HorizontalAlignment.Fill
                        background: Color.create("#151515")
                    }

                    Container {
                        visible: false
                        preferredHeight: 96
                        horizontalAlignment: HorizontalAlignment.Fill
                        focusPolicy: FocusPolicy.KeyAndTouch
                        background: focused ? Color.create("#262626") : Color.create("#111111")
                        gestureHandlers: [
                            TapHandler {
                                onTapped: {
                                    chooseCountry("알바니아", "355")
                                }
                            }
                        ]
                        shortcuts: [
                            Shortcut {
                                key: "Enter"
                                onTriggered: {
                                    chooseCountry("알바니아", "355")
                                }
                            }
                        ]
                        layout: StackLayout {
                            orientation: LayoutOrientation.LeftToRight
                        }

                        Label {
                            text: "알바니아"
                            verticalAlignment: VerticalAlignment.Center
                            layoutProperties: StackLayoutProperties {
                                spaceQuota: 1
                            }
                            textStyle.color: Color.White
                            textStyle.base: pretendardTextStyle.style
                            textStyle.fontSize: FontSize.Medium
                        }

                        Label {
                            text: "+355"
                            verticalAlignment: VerticalAlignment.Center
                            textStyle.color: Color.create("#8f8f8f")
                            textStyle.base: pretendardTextStyle.style
                            textStyle.fontSize: FontSize.Medium
                        }
                    }

                    Container {
                        preferredHeight: 1
                        horizontalAlignment: HorizontalAlignment.Fill
                        background: Color.create("#151515")
                    }

                    Container {
                        visible: false
                        preferredHeight: 96
                        horizontalAlignment: HorizontalAlignment.Fill
                        focusPolicy: FocusPolicy.KeyAndTouch
                        background: focused ? Color.create("#262626") : Color.create("#111111")
                        gestureHandlers: [
                            TapHandler {
                                onTapped: {
                                    chooseCountry("알제리", "21")
                                }
                            }
                        ]
                        shortcuts: [
                            Shortcut {
                                key: "Enter"
                                onTriggered: {
                                    chooseCountry("알제리", "21")
                                }
                            }
                        ]
                        layout: StackLayout {
                            orientation: LayoutOrientation.LeftToRight
                        }

                        Label {
                            text: "알제리"
                            verticalAlignment: VerticalAlignment.Center
                            layoutProperties: StackLayoutProperties {
                                spaceQuota: 1
                            }
                            textStyle.color: Color.White
                            textStyle.base: pretendardTextStyle.style
                            textStyle.fontSize: FontSize.Medium
                        }

                        Label {
                            text: "+21"
                            verticalAlignment: VerticalAlignment.Center
                            textStyle.color: Color.create("#8f8f8f")
                            textStyle.base: pretendardTextStyle.style
                            textStyle.fontSize: FontSize.Medium
                        }
                    }

                    Container {
                        preferredHeight: 1
                        horizontalAlignment: HorizontalAlignment.Fill
                        background: Color.create("#151515")
                    }

                    Container {
                        visible: false
                        preferredHeight: 96
                        horizontalAlignment: HorizontalAlignment.Fill
                        focusPolicy: FocusPolicy.KeyAndTouch
                        background: focused ? Color.create("#262626") : Color.create("#111111")
                        gestureHandlers: [
                            TapHandler {
                                onTapped: {
                                    chooseCountry("알제리", "213")
                                }
                            }
                        ]
                        shortcuts: [
                            Shortcut {
                                key: "Enter"
                                onTriggered: {
                                    chooseCountry("알제리", "213")
                                }
                            }
                        ]
                        layout: StackLayout {
                            orientation: LayoutOrientation.LeftToRight
                        }

                        Label {
                            text: "알제리"
                            verticalAlignment: VerticalAlignment.Center
                            layoutProperties: StackLayoutProperties {
                                spaceQuota: 1
                            }
                            textStyle.color: Color.White
                            textStyle.base: pretendardTextStyle.style
                            textStyle.fontSize: FontSize.Medium
                        }

                        Label {
                            text: "+213"
                            verticalAlignment: VerticalAlignment.Center
                            textStyle.color: Color.create("#8f8f8f")
                            textStyle.base: pretendardTextStyle.style
                            textStyle.fontSize: FontSize.Medium
                        }
                    }

                    Container {
                        preferredHeight: 1
                        horizontalAlignment: HorizontalAlignment.Fill
                        background: Color.create("#151515")
                    }

                    Container {
                        visible: false
                        preferredHeight: 96
                        horizontalAlignment: HorizontalAlignment.Fill
                        focusPolicy: FocusPolicy.KeyAndTouch
                        background: focused ? Color.create("#262626") : Color.create("#111111")
                        gestureHandlers: [
                            TapHandler {
                                onTapped: {
                                    chooseCountry("아메리칸 사모아", "1684")
                                }
                            }
                        ]
                        shortcuts: [
                            Shortcut {
                                key: "Enter"
                                onTriggered: {
                                    chooseCountry("아메리칸 사모아", "1684")
                                }
                            }
                        ]
                        layout: StackLayout {
                            orientation: LayoutOrientation.LeftToRight
                        }

                        Label {
                            text: "아메리칸 사모아"
                            verticalAlignment: VerticalAlignment.Center
                            layoutProperties: StackLayoutProperties {
                                spaceQuota: 1
                            }
                            textStyle.color: Color.White
                            textStyle.base: pretendardTextStyle.style
                            textStyle.fontSize: FontSize.Medium
                        }

                        Label {
                            text: "+1684"
                            verticalAlignment: VerticalAlignment.Center
                            textStyle.color: Color.create("#8f8f8f")
                            textStyle.base: pretendardTextStyle.style
                            textStyle.fontSize: FontSize.Medium
                        }
                    }

                    Container {
                        preferredHeight: 1
                        horizontalAlignment: HorizontalAlignment.Fill
                        background: Color.create("#151515")
                    }

                    Container {
                        visible: false
                        preferredHeight: 96
                        horizontalAlignment: HorizontalAlignment.Fill
                        focusPolicy: FocusPolicy.KeyAndTouch
                        background: focused ? Color.create("#262626") : Color.create("#111111")
                        gestureHandlers: [
                            TapHandler {
                                onTapped: {
                                    chooseCountry("대한민국", "82")
                                }
                            }
                        ]
                        shortcuts: [
                            Shortcut {
                                key: "Enter"
                                onTriggered: {
                                    chooseCountry("대한민국", "82")
                                }
                            }
                        ]
                        layout: StackLayout {
                            orientation: LayoutOrientation.LeftToRight
                        }

                        Label {
                            text: "대한민국"
                            verticalAlignment: VerticalAlignment.Center
                            layoutProperties: StackLayoutProperties {
                                spaceQuota: 1
                            }
                            textStyle.color: Color.White
                            textStyle.base: pretendardTextStyle.style
                            textStyle.fontSize: FontSize.Medium
                        }

                        Label {
                            text: "+82"
                            verticalAlignment: VerticalAlignment.Center
                            textStyle.color: Color.create("#8f8f8f")
                            textStyle.base: pretendardTextStyle.style
                            textStyle.fontSize: FontSize.Medium
                        }
                    }
                }
            }
        }

        Container {
            id: codePane
            visible: !mainAvailable && !authorized && app.authStateKnown && authScreen == "code"
            background: Color.create("#111111")
            horizontalAlignment: HorizontalAlignment.Fill
            verticalAlignment: VerticalAlignment.Fill
            layoutProperties: StackLayoutProperties {
                spaceQuota: 1
            }
            layout: StackLayout {
            }

            Container {
                background: Color.create("#1b1b1b")
                horizontalAlignment: HorizontalAlignment.Fill
                leftPadding: 30
                rightPadding: 10
                topPadding: 22
                bottomPadding: 18
                layout: StackLayout {
                    orientation: LayoutOrientation.LeftToRight
                }

                Label {
                    text: "인증 코드"
                    verticalAlignment: VerticalAlignment.Center
                    layoutProperties: StackLayoutProperties {
                        spaceQuota: 1
                    }
                    textStyle.color: Color.White
                    textStyle.base: pretendardTextStyle.style
                    textStyle.fontSize: FontSize.Large
                    textStyle.fontWeight: FontWeight.Normal
                }
            }

            Container {
                leftPadding: 30
                rightPadding: 30
                topPadding: 152
                horizontalAlignment: HorizontalAlignment.Fill
                layout: StackLayout {
                }

                Label {
                    text: "코드"
                    textStyle.color: Color.create("#9a9a9a")
                    textStyle.base: pretendardTextStyle.style
                    textStyle.fontSize: FontSize.Small
                }

                TextField {
                    id: codeField
                    topMargin: 8
                    hintText: ""
                    inputMode: TextFieldInputMode.PhoneNumber
                    textFormat: TextFormat.Plain
                    horizontalAlignment: HorizontalAlignment.Fill
                    focusHighlightEnabled: true
                }

                Container {
                    preferredHeight: 4
                    horizontalAlignment: HorizontalAlignment.Fill
                    background: Color.create("#2e2e2e")
                }

                Label {
                    text: codeDeliveryText
                    topMargin: 28
                    multiline: true
                    textStyle.color: Color.create("#8a8a8a")
                    textStyle.base: pretendardTextStyle.style
                    textStyle.fontSize: FontSize.Small
                }

                Button {
                    text: "로그인"
                    topMargin: 34
                    horizontalAlignment: HorizontalAlignment.Fill
                    enabled: !authBusy
                    onClicked: {
                        submitPhoneCode()
                    }
                }

                Label {
                    visible: localStatus.length > 0
                    topMargin: 14
                    text: localStatus
                    multiline: true
                    horizontalAlignment: HorizontalAlignment.Fill
                    textStyle.color: Color.create("#e17076")
                    textStyle.base: pretendardTextStyle.style
                    textStyle.fontSize: FontSize.Small
                }

                Button {
                    text: "다시 받기"
                    topMargin: 18
                    enabled: !authBusy
                    horizontalAlignment: HorizontalAlignment.Fill
                    onClicked: {
                        authBusy = true
                        localStatus = ""
                        app.resendAuthCodeAsync()
                    }
                }

                Button {
                    text: "번호 재입력"
                    topMargin: 18
                    enabled: !authBusy
                    horizontalAlignment: HorizontalAlignment.Fill
                    onClicked: {
                        codeField.text = ""
                        localStatus = ""
                        authScreen = "phone"
                        phoneNumberField.requestFocus()
                    }
                }

                ActivityIndicator {
                    running: authBusy
                    visible: authBusy
                    topMargin: 28
                    preferredWidth: 58
                    preferredHeight: 58
                    horizontalAlignment: HorizontalAlignment.Center
                }
            }
        }

        Container {
            id: mainPane
            visible: mainAvailable && screen == "main"
            horizontalAlignment: HorizontalAlignment.Fill
            verticalAlignment: VerticalAlignment.Fill
            layoutProperties: StackLayoutProperties {
                spaceQuota: 1
            }
            layout: DockLayout {
            }

            Container {
                id: mainContent
                enabled: !showMainMenu
                horizontalAlignment: HorizontalAlignment.Fill
                verticalAlignment: VerticalAlignment.Fill
                layout: StackLayout {
                }

            Container {
                visible: forwardMessageId.length > 0
                background: Color.create("#1b2f55")
                leftPadding: 14
                rightPadding: 8
                topPadding: 7
                bottomPadding: 7
                horizontalAlignment: HorizontalAlignment.Fill
                layout: StackLayout {
                    orientation: LayoutOrientation.LeftToRight
                }

                Label {
                    verticalAlignment: VerticalAlignment.Center
                    layoutProperties: StackLayoutProperties {
                        spaceQuota: 1
                    }
                    text: "전달할 대화를 선택하세요: " + forwardPreview
                    multiline: false
                    textStyle.color: Color.create("#c9d6ef")
                    textStyle.base: pretendardTextStyle.style
                    textStyle.fontSize: FontSize.XSmall
                }

                ImageButton {
                    preferredWidth: 44
                    preferredHeight: 44
                    defaultImageSource: "asset:///icons/close.png"
                    pressedImageSource: "asset:///icons/close.png"
                    verticalAlignment: VerticalAlignment.Center
                    onClicked: {
                        cancelForward()
                    }
                }
            }

            Container {
                id: mainTopBar
                background: Color.create("#101010")
                leftPadding: 18
                rightPadding: 18
                topPadding: 0
                bottomPadding: 0
                horizontalAlignment: HorizontalAlignment.Fill
                preferredHeight: 70
                layout: DockLayout {
                }

                ImageButton {
                    preferredWidth: 50
                    preferredHeight: 50
                    focusPolicy: FocusPolicy.KeyAndTouch
                    navigation.focusPolicy: NavigationFocusPolicy.Focusable
                    defaultImageSource: "asset:///icons/menu.png"
                    pressedImageSource: "asset:///icons/menu.png"
                    horizontalAlignment: HorizontalAlignment.Left
                    verticalAlignment: VerticalAlignment.Center
                    onFocusedChanged: {
                        if (focused) {
                            page.clearChatFocus()
                        }
                    }
                    onClicked: {
                        openMainMenu()
                    }
                }

                Container {
                    verticalAlignment: VerticalAlignment.Fill
                    horizontalAlignment: HorizontalAlignment.Center
                    preferredWidth: 150
                    layout: StackLayout {
                        orientation: LayoutOrientation.LeftToRight
                    }

                    Container {
                        id: chatsTab
                        property bool tabFocused: false
                        horizontalAlignment: HorizontalAlignment.Center
                        verticalAlignment: VerticalAlignment.Fill
                        preferredWidth: 150
                        focusPolicy: FocusPolicy.None
                        background: Color.Transparent
                        layout: DockLayout {
                        }
                        onFocusedChanged: {
                            tabFocused = focused
                            if (focused) {
                                focusedTopTab = 2
                                page.clearChatFocus()
                            }
                        }
                        Label {
                            text: activeTab == 0 ? "연락처" : "대화"
                            horizontalAlignment: HorizontalAlignment.Center
                            verticalAlignment: VerticalAlignment.Center
                            textStyle.color: Color.White
                            textStyle.base: pretendardTextStyle.style
                            textStyle.fontWeight: FontWeight.Normal
                            textStyle.fontSize: FontSize.Medium
                        }

                        Button {
                            text: ""
                            visible: false
                            enabled: false
                            opacity: 0.01
                            horizontalAlignment: HorizontalAlignment.Fill
                            verticalAlignment: VerticalAlignment.Fill
                            focusPolicy: FocusPolicy.None
                            onFocusedChanged: {
                                chatsTab.tabFocused = focused
                                if (focused) {
                                    focusedTopTab = 2
                                    page.clearChatFocus()
                                }
                            }
                            onClicked: {
                                page.activateTopTab(2)
                            }
                        }

                        keyListeners: [
                            KeyListener {
                                onKeyPressed: {
                                    if (page.isConfirmKey(event.key)) {
                                        page.activateTopTab(2)
                                        event.accepted = true
                                    }
                                }
                                onKeyReleased: {
                                    if (page.isConfirmKey(event.key)) {
                                        page.activateTopTab(2)
                                        event.accepted = true
                                    }
                                }
                            }
                        ]
                    }

                    Container {
                        id: callsTab
                        visible: false
                        enabled: false
                        property bool tabFocused: false
                        horizontalAlignment: HorizontalAlignment.Left
                        verticalAlignment: VerticalAlignment.Fill
                        preferredWidth: 0
                        focusPolicy: FocusPolicy.None
                        navigation.focusPolicy: NavigationFocusPolicy.Focusable
                        background: tabFocused ? Color.create("#2c2c2c") : Color.Transparent
                        layout: DockLayout {
                        }
                        onFocusedChanged: {
                            tabFocused = focused
                            if (focused) {
                                focusedTopTab = 1
                                page.clearChatFocus()
                            }
                        }
                        onTouch: {
                            if (event.touchType == TouchType.Up) {
                                page.activateTopTab(1)
                            }
                        }

                        Label {
                            text: "전화"
                            horizontalAlignment: HorizontalAlignment.Center
                            verticalAlignment: VerticalAlignment.Center
                            textStyle.color: (activeTab == 1 || focusedTopTab == 1) ? Color.White : Color.create("#9b9b9b")
                            textStyle.base: pretendardTextStyle.style
                            textStyle.fontWeight: FontWeight.Normal
                            textStyle.fontSize: FontSize.Medium
                        }

                        Button {
                            text: ""
                            opacity: 0.01
                            horizontalAlignment: HorizontalAlignment.Fill
                            verticalAlignment: VerticalAlignment.Fill
                            focusPolicy: FocusPolicy.KeyAndTouch
                            navigation.focusPolicy: NavigationFocusPolicy.Focusable
                            onFocusedChanged: {
                                callsTab.tabFocused = focused
                                if (focused) {
                                    focusedTopTab = 1
                                    page.clearChatFocus()
                                }
                            }
                            onClicked: {
                                page.activateTopTab(1)
                            }
                        }

                        keyListeners: [
                            KeyListener {
                                onKeyPressed: {
                                    if (page.isConfirmKey(event.key)) {
                                        page.activateTopTab(1)
                                        event.accepted = true
                                    }
                                }
                                onKeyReleased: {
                                    if (page.isConfirmKey(event.key)) {
                                        page.activateTopTab(1)
                                        event.accepted = true
                                    }
                                }
                            }
                        ]
                    }
                }

                ImageButton {
                    preferredWidth: 50
                    preferredHeight: 50
                    focusPolicy: FocusPolicy.KeyAndTouch
                    navigation.focusPolicy: NavigationFocusPolicy.Focusable
                    defaultImageSource: "asset:///icons/search.png"
                    pressedImageSource: "asset:///icons/search.png"
                    horizontalAlignment: HorizontalAlignment.Right
                    verticalAlignment: VerticalAlignment.Center
                    onFocusedChanged: {
                        if (focused) {
                            page.clearChatFocus()
                        }
                    }
                    onClicked: {
                        setScreen("search")
                    }
                }
            }

            Container {
                visible: activeTab == 2
                background: Color.create("#050505")
                horizontalAlignment: HorizontalAlignment.Fill
                verticalAlignment: VerticalAlignment.Fill
                layoutProperties: StackLayoutProperties {
                    spaceQuota: 1
                }
                layout: StackLayout {
                }

                Container {
                    visible: false
                    background: Color.create("#101010")
                    leftPadding: 12
                    rightPadding: 12
                    topPadding: 8
                    bottomPadding: 8
                    horizontalAlignment: HorizontalAlignment.Fill
                    layout: StackLayout {
                        orientation: LayoutOrientation.LeftToRight
                    }

                    Button {
                        text: "전체"
                        layoutProperties: StackLayoutProperties {
                            spaceQuota: 1
                        }
                        onClicked: {
                            chatFolder = 0
                        }
                    }

                    Button {
                        text: "읽지 않음"
                        layoutProperties: StackLayoutProperties {
                            spaceQuota: 1
                        }
                        onClicked: {
                            chatFolder = 1
                        }
                    }

                    Button {
                        text: "그룹"
                        layoutProperties: StackLayoutProperties {
                            spaceQuota: 1
                        }
                        onClicked: {
                            chatFolder = 2
                        }
                    }

                    Button {
                        text: "보관함"
                        layoutProperties: StackLayoutProperties {
                            spaceQuota: 1
                        }
                        onClicked: {
                            chatFolder = 3
                        }
                    }
                }

                ListView {
                    id: chatList
                    property string focusedChatId: page.focusedChatId
                    property int folder: page.chatFolder
                    implicitLayoutAnimationsEnabled: false
                    function focusIndexPath(indexPath) {
                        page.focusChatInList(indexPath, chatList, dataModel)
                    }
                    function chatDelete(chatId, chatType, title) {
                        page.confirmChatDelete(chatId, chatType, title)
                    }
                    function chatPin(chatId, pinned) {
                        page.localStatus = app.toggleChatPinned(chatId, pinned)
                    }
                    dataModel: chatModel
                    focusPolicy: showMainMenu ? FocusPolicy.None : FocusPolicy.KeyAndTouch
                    horizontalAlignment: HorizontalAlignment.Fill
                    verticalAlignment: VerticalAlignment.Fill
                    layoutProperties: StackLayoutProperties {
                        spaceQuota: 1
                    }
                    onActivationChanged: {
                        if (active) {
                            focusIndexPath(indexPath)
                        }
                    }
                    onSelectionChanged: {
                        if (selected) {
                            page.focusChat(indexPath, dataModel)
                        }
                    }
                    onTriggered: {
                        focusIndexPath(indexPath)
                        page.openChatRow(dataModel.data(indexPath))
                    }

                    listItemComponents: [
                        ListItemComponent {
                            type: ""

                            CustomListItem {
                                id: itemRoot
                                dividerVisible: false
                                highlightAppearance: HighlightAppearance.None
                                implicitLayoutAnimationsEnabled: false
                                focusPolicy: FocusPolicy.KeyAndTouch
                                navigation.focusPolicy: NavigationFocusPolicy.Focusable

                                // ListItemData isn't reliably in scope inside
                                // contextActions, so mirror the fields we need.
                                property string ctxChatId: ListItemData.chatId ? "" + ListItemData.chatId : ""
                                property string ctxChatType: ListItemData.chatType ? "" + ListItemData.chatType : ""
                                property string ctxTitle: ListItemData.title ? "" + ListItemData.title : ""
                                property bool ctxGroup: ListItemData.chatType
                                        && (("" + ListItemData.chatType).toLowerCase().indexOf("group") >= 0
                                            || ("" + ListItemData.chatType).toLowerCase().indexOf("channel") >= 0)
                                property bool ctxPinned: ListItemData.pinned === true

                                contextActions: [
                                    ActionSet {
                                        title: itemRoot.ctxTitle
                                        subtitle: itemRoot.ctxGroup ? "대화방" : "대화"

                                        ActionItem {
                                            title: itemRoot.ctxPinned ? "고정 해제" : "맨 위에 고정"
                                            onTriggered: {
                                                itemRoot.ListItem.view.chatPin(itemRoot.ctxChatId,
                                                        !itemRoot.ctxPinned)
                                            }
                                        }

                                        DeleteActionItem {
                                            title: itemRoot.ctxGroup ? "나가기" : "삭제"
                                            onTriggered: {
                                                itemRoot.ListItem.view.chatDelete(itemRoot.ctxChatId,
                                                        itemRoot.ctxChatType, itemRoot.ctxTitle)
                                            }
                                        }
                                    }
                                ]

                                // Exactly one row is highlighted: the one the
                                // shared focusedChatId points at. Relying on the
                                // per-control focused/active state let a trackpad
                                // cursor and a touch highlight show at once.
                                property bool rowFocused:
                                        ListItemData.chatId == itemRoot.ListItem.view.focusedChatId
                                property bool rowVisible: itemRoot.ListItem.view.folder == 0
                                        || (itemRoot.ListItem.view.folder == 1 && ListItemData.unreadText && ListItemData.unreadText.length > 0)
                                        || (itemRoot.ListItem.view.folder == 2 && ListItemData.chatType && ListItemData.chatType.indexOf("group") >= 0)
                                        || (itemRoot.ListItem.view.folder == 3 && false)

                                visible: rowVisible
                                preferredHeight: rowVisible ? (page.compactChatList ? 88 : 112) : 0
                                minHeight: rowVisible ? (page.compactChatList ? 88 : 112) : 0
                                maxHeight: rowVisible ? (page.compactChatList ? 88 : 112) : 0
                                onFocusedChanged: {
                                    if (focused && rowVisible) {
                                        itemRoot.ListItem.view.focusIndexPath(itemRoot.ListItem.indexPath)
                                    }
                                }

                                Container {
                                    implicitLayoutAnimationsEnabled: false
                                    background: itemRoot.rowFocused ? Color.create("#1d1d1d") : Color.create("#090909")
                                    horizontalAlignment: HorizontalAlignment.Fill
                                    topPadding: 0
                                    bottomPadding: 0
                                    layout: StackLayout {
                                    }

                                    Container {
                                        visible: itemRoot.rowFocused
                                        preferredHeight: 2
                                        background: Color.create("#5a5a5a")
                                        horizontalAlignment: HorizontalAlignment.Fill
                                    }

                                    Container {
                                        leftPadding: 0
                                        rightPadding: 20
                                        topPadding: 8
                                        bottomPadding: 8
                                        horizontalAlignment: HorizontalAlignment.Fill
                                        layout: StackLayout {
                                            orientation: LayoutOrientation.LeftToRight
                                        }

                                        Container {
                                            preferredWidth: itemRoot.rowFocused ? 8 : 0
                                            background: itemRoot.rowFocused ? Color.create("#5a5a5a") : Color.Transparent
                                            verticalAlignment: VerticalAlignment.Fill
                                        }

                                        Container {
                                            preferredWidth: 86
                                            minWidth: 86
                                            maxWidth: 86
                                            preferredHeight: 86
                                            minHeight: 86
                                            maxHeight: 86
                                            leftMargin: 12
                                            verticalAlignment: VerticalAlignment.Center
                                            clipContentToBounds: true
                                            layout: DockLayout {
                                            }

                                            Container {
                                                visible: ListItemData.deletedAccount === true
                                                preferredWidth: 86
                                                preferredHeight: 86
                                                background: Color.create("#4a4a4a")
                                            }

                                            ImageView {
                                                implicitLayoutAnimationsEnabled: false
                                                visible: !(ListItemData.deletedAccount === true)
                                                preferredWidth: 86
                                                preferredHeight: 86
                                                imageSource: (ListItemData.avatarSource && ListItemData.avatarSource.length > 0)
                                                        ? ListItemData.avatarSource
                                                        : ListItemData.avatarCircleSource
                                                horizontalAlignment: HorizontalAlignment.Center
                                                verticalAlignment: VerticalAlignment.Center
                                                scalingMethod: ScalingMethod.AspectFill
                                            }

                                            Label {
                                                visible: !(ListItemData.avatarSource && ListItemData.avatarSource.length > 0)
                                                horizontalAlignment: HorizontalAlignment.Center
                                                verticalAlignment: VerticalAlignment.Center
                                                text: ListItemData.avatarInitials ? ListItemData.avatarInitials : "T"
                                                textStyle.color: Color.White
                                                textStyle.base: pretendardTextStyle.style
                                                textStyle.fontWeight: FontWeight.Normal
                                                textStyle.fontSize: FontSize.Large
                                            }
                                        }

                                        Container {
                                            leftMargin: 20
                                            verticalAlignment: VerticalAlignment.Center
                                            layoutProperties: StackLayoutProperties {
                                                spaceQuota: 1
                                            }
                                            layout: StackLayout {
                                            }

                                            Container {
                                                horizontalAlignment: HorizontalAlignment.Fill
                                                layout: StackLayout {
                                                    orientation: LayoutOrientation.LeftToRight
                                                }

                                                ImageView {
                                                    visible: ListItemData.chatType == "chatTypeSecret"
                                                    implicitLayoutAnimationsEnabled: false
                                                    imageSource: "asset:///icons/lock.png"
                                                    preferredWidth: 32
                                                    preferredHeight: 32
                                                    rightMargin: 8
                                                    verticalAlignment: VerticalAlignment.Center
                                                    scalingMethod: ScalingMethod.AspectFit
                                                }

                                                Label {
                                                    text: ListItemData.title
                                                    textStyle.color: Color.White
                                                    textStyle.base: pretendardTextStyle.style
                                                    textStyle.fontWeight: FontWeight.Normal
                                                    textStyle.fontSize: FontSize.Medium
                                                    multiline: false
                                                    layoutProperties: StackLayoutProperties {
                                                        spaceQuota: 1
                                                    }
                                                }

                                            Label {
                                                visible: ListItemData.pinned === true
                                                text: "📌"
                                                verticalAlignment: VerticalAlignment.Center
                                                textStyle.fontSize: FontSize.XSmall
                                            }

                                            ImageView {
                                                visible: ListItemData.muted
                                                implicitLayoutAnimationsEnabled: false
                                                imageSource: "asset:///icons/mute.png"
                                                    preferredWidth: 42
                                                    preferredHeight: 42
                                                    verticalAlignment: VerticalAlignment.Center
                                                    scalingMethod: ScalingMethod.AspectFit
                                                }
                                            }

                                            Label {
                                                visible: !page.compactChatList
                                                text: ListItemData.lastText
                                                textStyle.color: Color.create("#9a9a9a")
                                                textStyle.base: pretendardTextStyle.style
                                                textStyle.fontSize: FontSize.Small
                                                multiline: false
                                            }
                                        }

                                        Container {
                                            preferredWidth: 92
                                            horizontalAlignment: HorizontalAlignment.Right
                                            verticalAlignment: VerticalAlignment.Center

                                            Label {
                                                text: ListItemData.dateText
                                                horizontalAlignment: HorizontalAlignment.Right
                                                textStyle.color: Color.create("#8f8f8f")
                                                textStyle.base: pretendardTextStyle.style
                                                textStyle.fontSize: FontSize.XSmall
                                            }

                                            ImageView {
                                                visible: ListItemData.lastOutgoing
                                                implicitLayoutAnimationsEnabled: false
                                                imageSource: "asset:///icons/check_double.png"
                                                preferredWidth: 58
                                                preferredHeight: 34
                                                horizontalAlignment: HorizontalAlignment.Right
                                                verticalAlignment: VerticalAlignment.Center
                                                topMargin: 8
                                                scalingMethod: ScalingMethod.AspectFit
                                            }

                                            Container {
                                                visible: ListItemData.unreadText && ListItemData.unreadText.length > 0
                                                background: Color.create("#3a3a3a")
                                                preferredWidth: 40
                                                preferredHeight: 28
                                                horizontalAlignment: HorizontalAlignment.Right
                                                topMargin: 4

                                                Label {
                                                    text: ListItemData.unreadText
                                                    horizontalAlignment: HorizontalAlignment.Center
                                                    verticalAlignment: VerticalAlignment.Center
                                                    textStyle.color: Color.White
                                                    textStyle.base: pretendardTextStyle.style
                                                    textStyle.fontSize: FontSize.XXSmall
                                                    textStyle.fontWeight: FontWeight.Normal
                                                }
                                            }
                                        }
                                    }

                                    Container {
                                        visible: itemRoot.rowFocused
                                        preferredHeight: 2
                                        background: Color.create("#5a5a5a")
                                        horizontalAlignment: HorizontalAlignment.Fill
                                    }
                                }
                            }
                        }
                    ]
                }

            }

            Container {
                visible: activeTab == 0
                leftPadding: 20
                rightPadding: 20
                topPadding: 20
                horizontalAlignment: HorizontalAlignment.Fill
                verticalAlignment: VerticalAlignment.Fill
                layoutProperties: StackLayoutProperties {
                    spaceQuota: 1
                }
                layout: StackLayout {
                }

                Button {
                    text: "연락처 동기화"
                    horizontalAlignment: HorizontalAlignment.Fill
                    onClicked: {
                        localStatus = app.importDeviceContacts()
                        app.requestContacts()
                        contactSyncToast.show()
                    }
                }

                ListView {
                    topMargin: 14
                    dataModel: contactModel
                    horizontalAlignment: HorizontalAlignment.Fill
                    layoutProperties: StackLayoutProperties {
                        spaceQuota: 1
                    }

                    onTriggered: {
                        var row = dataModel.data(indexPath)
                        if (row && row.userId) {
                            app.openPrivateChat(row.userId)
                        }
                    }

                    listItemComponents: [
                        ListItemComponent {
                            type: ""

                            CustomListItem {
                                dividerVisible: true
                                highlightAppearance: HighlightAppearance.Default
                                focusPolicy: FocusPolicy.KeyAndTouch
                                navigation.focusPolicy: NavigationFocusPolicy.Focusable

                                Container {
                                    leftPadding: 6
                                    rightPadding: 6
                                    topPadding: 10
                                    bottomPadding: 10
                                    horizontalAlignment: HorizontalAlignment.Fill
                                    layout: StackLayout {
                                        orientation: LayoutOrientation.LeftToRight
                                    }

                                    Container {
                                        preferredWidth: 46
                                        minWidth: 46
                                        maxWidth: 46
                                        preferredHeight: 46
                                        minHeight: 46
                                        maxHeight: 46
                                        background: Color.create("#3e8bff")
                                        verticalAlignment: VerticalAlignment.Center
                                        layout: DockLayout {
                                        }

                                        Label {
                                            text: ListItemData.name && ListItemData.name.length > 0
                                                    ? ListItemData.name.substring(0, 1) : "?"
                                            horizontalAlignment: HorizontalAlignment.Center
                                            verticalAlignment: VerticalAlignment.Center
                                            textStyle.color: Color.White
                                            textStyle.base: pretendardTextStyle.style
                                            textStyle.fontSize: FontSize.Small
                                        }
                                    }

                                    Label {
                                        leftMargin: 14
                                        verticalAlignment: VerticalAlignment.Center
                                        layoutProperties: StackLayoutProperties {
                                            spaceQuota: 1
                                        }
                                        text: ListItemData.name && ListItemData.name.length > 0
                                                ? ListItemData.name : ("사용자 " + ListItemData.userId)
                                        multiline: false
                                        textStyle.color: Color.White
                                        textStyle.base: pretendardTextStyle.style
                                        textStyle.fontSize: FontSize.Small
                                    }
                                }
                            }
                        }
                    ]
                }
            }

            Container {
                visible: activeTab == 1
                leftPadding: 20
                rightPadding: 20
                topPadding: 20
                horizontalAlignment: HorizontalAlignment.Fill
                verticalAlignment: VerticalAlignment.Fill
                layoutProperties: StackLayoutProperties {
                    spaceQuota: 1
                }
                layout: StackLayout {
                }

                Label {
                    text: "전화"
                    textStyle.fontSize: FontSize.Large
                    textStyle.fontWeight: FontWeight.Normal
                    textStyle.color: Color.White
                    textStyle.base: pretendardTextStyle.style
                }

                Button {
                    text: "음성 통화 시작"
                    horizontalAlignment: HorizontalAlignment.Fill
                    onClicked: {
                        localStatus = "먼저 대화방을 연 뒤 통화 버튼을 사용해 주세요."
                    }
                }

                Button {
                    text: "통화 설정"
                    horizontalAlignment: HorizontalAlignment.Fill
                    onClicked: {
                        setScreen("settings")
                    }
                }
            }

            }

            Container {
                id: mainMenuOverlay
                visible: showMainMenu
                horizontalAlignment: HorizontalAlignment.Fill
                verticalAlignment: VerticalAlignment.Fill
                layout: DockLayout {
                }

                onVisibleChanged: {
                    if (visible) {
                        mainMenuList.clearSelection()
                        mainMenuList.select([ 0 ], true)
                        mainMenuList.requestFocus()
                    }
                }

                Container {
                    horizontalAlignment: HorizontalAlignment.Fill
                    verticalAlignment: VerticalAlignment.Fill
                    background: Color.create("#000000")
                    opacity: 0.35
                    onTouch: {
                        if (event.touchType == TouchType.Up) {
                            page.closeMainMenu(false)
                        }
                    }
                }

                Container {
                    id: mainMenuPanel
                    background: Color.create("#050505")
                    horizontalAlignment: HorizontalAlignment.Left
                    verticalAlignment: VerticalAlignment.Fill
                    preferredWidth: 360
                    leftPadding: 0
                    rightPadding: 0
                    topPadding: 16
                    bottomPadding: 16
                    layout: StackLayout {
                    }

                    Container {
                        leftPadding: 22
                        rightPadding: 18
                        bottomPadding: 16
                        horizontalAlignment: HorizontalAlignment.Fill
                        layout: StackLayout {
                            orientation: LayoutOrientation.LeftToRight
                        }

                        Container {
                            preferredWidth: 56
                            minWidth: 56
                            maxWidth: 56
                            preferredHeight: 56
                            minHeight: 56
                            maxHeight: 56
                            verticalAlignment: VerticalAlignment.Center
                            background: Color.create(colorForText(app.selfName))
                            clipContentToBounds: true
                            layout: DockLayout {
                            }

                            Label {
                                visible: !(app.selfAvatarSource && app.selfAvatarSource.length > 0)
                                text: app.selfName && app.selfName.length > 0 ? app.selfName.substring(0, 1).toUpperCase() : "T"
                                horizontalAlignment: HorizontalAlignment.Center
                                verticalAlignment: VerticalAlignment.Center
                                textStyle.color: Color.White
                                textStyle.base: pretendardTextStyle.style
                                textStyle.fontSize: FontSize.Medium
                            }

                            ImageView {
                                visible: app.selfAvatarSource && app.selfAvatarSource.length > 0
                                imageSource: app.selfAvatarSource ? app.selfAvatarSource : ""
                                preferredWidth: 56
                                preferredHeight: 56
                                horizontalAlignment: HorizontalAlignment.Fill
                                verticalAlignment: VerticalAlignment.Fill
                                scalingMethod: ScalingMethod.AspectFill
                            }
                        }

                        Container {
                            leftMargin: 14
                            verticalAlignment: VerticalAlignment.Center
                            layoutProperties: StackLayoutProperties {
                                spaceQuota: 1
                            }

                            Label {
                                text: app.selfName && app.selfName.length > 0 ? app.selfName : "텔레그램 X BB10"
                                textStyle.color: Color.White
                                textStyle.base: pretendardTextStyle.style
                                textStyle.fontWeight: FontWeight.Normal
                                textStyle.fontSize: FontSize.Small
                            }
                        }
                    }

                    ListView {
                        id: mainMenuList
                        dataModel: mainMenuModel
                        focusPolicy: FocusPolicy.KeyAndTouch
                        horizontalAlignment: HorizontalAlignment.Fill
                        verticalAlignment: VerticalAlignment.Fill
                        layoutProperties: StackLayoutProperties {
                            spaceQuota: 1
                        }

                        onTriggered: {
                            page.activateMainMenu(dataModel.data(indexPath))
                        }

                        listItemComponents: [
                            ListItemComponent {
                                type: ""

                                CustomListItem {
                                    id: mainMenuItem
                                    dividerVisible: false
                                    highlightAppearance: HighlightAppearance.None
                                    preferredHeight: 76
                                    focusPolicy: FocusPolicy.KeyAndTouch
                                    navigation.focusPolicy: NavigationFocusPolicy.Focusable

                                    property bool rowFocused: mainMenuItem.focused
                                            || mainMenuItem.ListItem.active
                                            || mainMenuItem.ListItem.selected

                                    onFocusedChanged: {
                                        if (focused) {
                                            mainMenuItem.ListItem.view.clearSelection()
                                            mainMenuItem.ListItem.view.select(mainMenuItem.ListItem.indexPath, true)
                                        }
                                    }

                                    Container {
                                        background: rowFocused ? Color.create("#2c2c2c") : Color.create("#050505")
                                        leftPadding: 0
                                        rightPadding: 18
                                        topPadding: 8
                                        bottomPadding: 8
                                        horizontalAlignment: HorizontalAlignment.Fill
                                        layout: StackLayout {
                                            orientation: LayoutOrientation.LeftToRight
                                        }

                                        Container {
                                            preferredWidth: rowFocused ? 7 : 3
                                            background: rowFocused ? Color.create("#5a5a5a") : Color.Transparent
                                            verticalAlignment: VerticalAlignment.Fill
                                        }

                                        ImageView {
                                            preferredWidth: 42
                                            preferredHeight: 42
                                            leftMargin: 18
                                            imageSource: ListItemData.icon
                                            verticalAlignment: VerticalAlignment.Center
                                        }

                                        Container {
                                            leftMargin: 16
                                            verticalAlignment: VerticalAlignment.Center
                                            layoutProperties: StackLayoutProperties {
                                                spaceQuota: 1
                                            }

                                            Label {
                                                text: ListItemData.title
                                                textStyle.color: Color.White
                                                textStyle.base: pretendardTextStyle.style
                                                textStyle.fontWeight: FontWeight.Normal
                                                textStyle.fontSize: FontSize.Small
                                                multiline: false
                                            }

                                            Label {
                                                visible: ListItemData.subtitle && ListItemData.subtitle.length > 0
                                                text: ListItemData.subtitle
                                                textStyle.color: Color.create("#9a9a9a")
                                                textStyle.base: pretendardTextStyle.style
                                                textStyle.fontSize: FontSize.XXSmall
                                                multiline: false
                                            }
                                        }
                                    }
                                }
                            }
                        ]
                    }
                }
            }
        }

        Container {
            id: topicsPane
            visible: mainAvailable && screen == "topics"
            horizontalAlignment: HorizontalAlignment.Fill
            verticalAlignment: VerticalAlignment.Fill
            layoutProperties: StackLayoutProperties {
                spaceQuota: 1
            }
            layout: StackLayout {
            }

            ListView {
                id: topicList
                dataModel: topicModel
                focusPolicy: FocusPolicy.KeyAndTouch
                horizontalAlignment: HorizontalAlignment.Fill
                verticalAlignment: VerticalAlignment.Fill
                layoutProperties: StackLayoutProperties {
                    spaceQuota: 1
                }

                onTriggered: {
                    page.openTopicRow(dataModel.data(indexPath))
                }

                listItemComponents: [
                    ListItemComponent {
                        type: ""

                        CustomListItem {
                            id: topicItem
                            dividerVisible: false
                            highlightAppearance: HighlightAppearance.None
                            focusPolicy: FocusPolicy.KeyAndTouch
                            navigation.focusPolicy: NavigationFocusPolicy.Focusable

                            Container {
                                background: topicItem.focused || topicItem.ListItem.active || topicItem.ListItem.selected
                                        ? Color.create("#1d1d1d") : Color.create("#050505")
                                leftPadding: 0
                                rightPadding: 16
                                topPadding: 10
                                bottomPadding: 10
                                horizontalAlignment: HorizontalAlignment.Fill
                                layout: StackLayout {
                                    orientation: LayoutOrientation.LeftToRight
                                }

                                Container {
                                    preferredWidth: topicItem.focused ? 8 : 0
                                    background: topicItem.focused ? Color.create("#5a5a5a") : Color.Transparent
                                    verticalAlignment: VerticalAlignment.Fill
                                }

                                Container {
                                    preferredWidth: 58
                                    minWidth: 58
                                    maxWidth: 58
                                    preferredHeight: 58
                                    minHeight: 58
                                    maxHeight: 58
                                    leftMargin: 14
                                    background: ListItemData.isGeneral ? Color.create("#3e8bff") : Color.create("#2c2c2c")
                                    verticalAlignment: VerticalAlignment.Center
                                    layout: DockLayout {
                                    }

                                    Label {
                                        text: ListItemData.isGeneral ? "#" : (ListItemData.avatarInitials ? ListItemData.avatarInitials : "#")
                                        horizontalAlignment: HorizontalAlignment.Center
                                        verticalAlignment: VerticalAlignment.Center
                                        textStyle.color: Color.White
                                        textStyle.base: pretendardTextStyle.style
                                        textStyle.fontSize: FontSize.Small
                                    }
                                }

                                Container {
                                    leftMargin: 16
                                    verticalAlignment: VerticalAlignment.Center
                                    layoutProperties: StackLayoutProperties {
                                        spaceQuota: 1
                                    }

                                    Label {
                                        text: ListItemData.title
                                        textStyle.color: Color.White
                                        textStyle.base: pretendardTextStyle.style
                                        textStyle.fontWeight: FontWeight.Normal
                                        textStyle.fontSize: FontSize.Small
                                        multiline: false
                                    }

                                    Label {
                                        text: ListItemData.lastText
                                        textStyle.color: Color.create("#8f8f8f")
                                        textStyle.base: pretendardTextStyle.style
                                        textStyle.fontSize: FontSize.XSmall
                                        multiline: false
                                    }
                                }

                                Container {
                                    preferredWidth: 86
                                    verticalAlignment: VerticalAlignment.Center

                                    Label {
                                        text: ListItemData.dateText
                                        horizontalAlignment: HorizontalAlignment.Right
                                        textStyle.color: Color.create("#8f8f8f")
                                        textStyle.base: pretendardTextStyle.style
                                        textStyle.fontSize: FontSize.XXSmall
                                    }

                                    Container {
                                        visible: ListItemData.unreadText && ListItemData.unreadText.length > 0
                                        background: Color.create("#3a3a3a")
                                        preferredWidth: 40
                                        preferredHeight: 28
                                        horizontalAlignment: HorizontalAlignment.Right
                                        topMargin: 4

                                        Label {
                                            text: ListItemData.unreadText
                                            horizontalAlignment: HorizontalAlignment.Center
                                            verticalAlignment: VerticalAlignment.Center
                                            textStyle.color: Color.White
                                            textStyle.base: pretendardTextStyle.style
                                            textStyle.fontSize: FontSize.XXSmall
                                        }
                                    }
                                }
                            }
                        }
                    }
                ]
            }
        }

        Container {
            id: searchPane
            visible: authorized && screen == "search"
            horizontalAlignment: HorizontalAlignment.Fill
            verticalAlignment: VerticalAlignment.Fill
            layoutProperties: StackLayoutProperties {
                spaceQuota: 1
            }
            layout: StackLayout {
            }

            Container {
                leftPadding: 16
                rightPadding: 16
                topPadding: 12
                bottomPadding: 12
                background: Color.create("#050505")
                horizontalAlignment: HorizontalAlignment.Fill
                layout: StackLayout {
                    orientation: LayoutOrientation.LeftToRight
                }

                TextField {
                    id: searchField
                    hintText: "대화 및 계정 검색"
                    text: page.searchQuery
                    clearButtonVisible: true
                    textFormat: TextFormat.Plain
                    verticalAlignment: VerticalAlignment.Center
                    layoutProperties: StackLayoutProperties {
                        spaceQuota: 1
                    }
                    onTextChanged: {
                        page.searchQuery = text
                    }
                    input {
                        submitKey: SubmitKey.Search
                        onSubmitted: {
                            app.searchAccounts(searchField.text)
                        }
                    }
                }

                Button {
                    text: "계정 검색"
                    leftMargin: 10
                    preferredWidth: 220
                    verticalAlignment: VerticalAlignment.Center
                    onClicked: {
                        app.searchAccounts(searchField.text)
                    }
                }
            }

            Container {
                visible: app.searchResultCount > 0
                horizontalAlignment: HorizontalAlignment.Fill
                background: Color.create("#050505")
                leftPadding: 16
                rightPadding: 16
                topPadding: 4
                bottomPadding: 4

                Label {
                    text: "계정 및 공개 채팅"
                    textStyle.color: Color.create("#8fb8e8")
                    textStyle.base: pretendardTextStyle.style
                    textStyle.fontSize: FontSize.XSmall
                }
            }

            ListView {
                id: accountSearchList
                visible: app.searchResultCount > 0
                dataModel: searchResultModel
                focusPolicy: FocusPolicy.KeyAndTouch
                horizontalAlignment: HorizontalAlignment.Fill
                preferredHeight: Math.min(app.searchResultCount, 4) * 100
                onTriggered: {
                    var row = dataModel.data(indexPath)
                    if (row && row.chatId) {
                        app.logUiEvent("search_open chat=" + row.chatId)
                        page.openChatRow({ chatId: "" + row.chatId,
                                title: row.title ? row.title : "",
                                chatType: row.chatType ? row.chatType : "" })
                    }
                }

                listItemComponents: [
                    ListItemComponent {
                        type: ""

                        CustomListItem {
                            dividerVisible: true
                            highlightAppearance: HighlightAppearance.Default
                            focusPolicy: FocusPolicy.KeyAndTouch
                            navigation.focusPolicy: NavigationFocusPolicy.Focusable

                            Container {
                                leftPadding: 16
                                rightPadding: 16
                                topPadding: 10
                                bottomPadding: 10
                                horizontalAlignment: HorizontalAlignment.Fill
                                layout: StackLayout {
                                    orientation: LayoutOrientation.LeftToRight
                                }

                                Container {
                                    preferredWidth: 56
                                    minWidth: 56
                                    maxWidth: 56
                                    preferredHeight: 56
                                    minHeight: 56
                                    maxHeight: 56
                                    clipContentToBounds: true
                                    verticalAlignment: VerticalAlignment.Center
                                    layout: DockLayout {
                                    }

                                    ImageView {
                                        preferredWidth: 56
                                        preferredHeight: 56
                                        imageSource: ListItemData.avatarCircleSource ? ListItemData.avatarCircleSource : ""
                                        scalingMethod: ScalingMethod.AspectFill
                                    }

                                    Label {
                                        visible: !(ListItemData.avatarSource && ListItemData.avatarSource.length > 0)
                                        horizontalAlignment: HorizontalAlignment.Center
                                        verticalAlignment: VerticalAlignment.Center
                                        text: ListItemData.avatarInitials ? ListItemData.avatarInitials : "?"
                                        textStyle.color: Color.White
                                        textStyle.base: SystemDefaults.TextStyles.SmallText
                                    }

                                    ImageView {
                                        visible: !!(ListItemData.avatarSource && ListItemData.avatarSource.length > 0)
                                        preferredWidth: 56
                                        preferredHeight: 56
                                        imageSource: ListItemData.avatarSource ? ListItemData.avatarSource : ""
                                        scalingMethod: ScalingMethod.AspectFill
                                    }
                                }

                                Label {
                                    leftMargin: 14
                                    verticalAlignment: VerticalAlignment.Center
                                    text: ListItemData.title ? ListItemData.title : ""
                                    textStyle.color: Color.White
                                    textStyle.fontSize: FontSize.Small
                                    layoutProperties: StackLayoutProperties {
                                        spaceQuota: 1
                                    }
                                    multiline: false
                                }

                                Label {
                                    verticalAlignment: VerticalAlignment.Center
                                    text: ListItemData.typeLabel ? ListItemData.typeLabel : ""
                                    textStyle.color: Color.create("#8f8f8f")
                                    textStyle.fontSize: FontSize.XXSmall
                                    multiline: false
                                }
                            }
                        }
                    }
                ]
            }

            Container {
                visible: app.searchMessageCount > 0
                horizontalAlignment: HorizontalAlignment.Fill
                background: Color.create("#050505")
                leftPadding: 16
                rightPadding: 16
                topPadding: 4
                bottomPadding: 4

                Label {
                    text: "메시지"
                    textStyle.color: Color.create("#8fb8e8")
                    textStyle.base: pretendardTextStyle.style
                    textStyle.fontSize: FontSize.XSmall
                }
            }

            ListView {
                id: searchMessageList
                visible: app.searchMessageCount > 0
                dataModel: searchMessageModel
                focusPolicy: FocusPolicy.KeyAndTouch
                horizontalAlignment: HorizontalAlignment.Fill
                preferredHeight: Math.min(app.searchMessageCount, 4) * 100
                onTriggered: {
                    var row = dataModel.data(indexPath)
                    if (row && row.chatId && row.messageId) {
                        app.logUiEvent("search_msg_open chat=" + row.chatId + " id=" + row.messageId)
                        page.openChatRow({ chatId: "" + row.chatId,
                                title: row.title ? row.title : "",
                                chatType: "" })
                        page.jumpToMessageId(row.messageId)
                    }
                }

                listItemComponents: [
                    ListItemComponent {
                        type: ""

                        CustomListItem {
                            dividerVisible: true
                            highlightAppearance: HighlightAppearance.Default
                            focusPolicy: FocusPolicy.KeyAndTouch
                            navigation.focusPolicy: NavigationFocusPolicy.Focusable

                            Container {
                                leftPadding: 16
                                rightPadding: 16
                                topPadding: 10
                                bottomPadding: 10
                                horizontalAlignment: HorizontalAlignment.Fill
                                layout: StackLayout {
                                    orientation: LayoutOrientation.LeftToRight
                                }

                                Container {
                                    preferredWidth: 56
                                    minWidth: 56
                                    maxWidth: 56
                                    preferredHeight: 56
                                    minHeight: 56
                                    maxHeight: 56
                                    clipContentToBounds: true
                                    verticalAlignment: VerticalAlignment.Center
                                    layout: DockLayout {
                                    }

                                    ImageView {
                                        preferredWidth: 56
                                        preferredHeight: 56
                                        imageSource: ListItemData.avatarCircleSource ? ListItemData.avatarCircleSource : ""
                                        scalingMethod: ScalingMethod.AspectFill
                                    }

                                    Label {
                                        horizontalAlignment: HorizontalAlignment.Center
                                        verticalAlignment: VerticalAlignment.Center
                                        text: ListItemData.avatarInitials ? ListItemData.avatarInitials : "?"
                                        textStyle.color: Color.White
                                        textStyle.base: SystemDefaults.TextStyles.SmallText
                                    }
                                }

                                Container {
                                    leftMargin: 14
                                    verticalAlignment: VerticalAlignment.Center
                                    layoutProperties: StackLayoutProperties {
                                        spaceQuota: 1
                                    }

                                    Label {
                                        text: ListItemData.title ? ListItemData.title : ""
                                        multiline: false
                                        textStyle.color: Color.White
                                        textStyle.fontSize: FontSize.Small
                                    }

                                    Label {
                                        text: ListItemData.text ? ListItemData.text : ""
                                        multiline: false
                                        textStyle.color: Color.create("#8f8f8f")
                                        textStyle.fontSize: FontSize.XSmall
                                    }
                                }
                            }
                        }
                    }
                ]
            }

            ListView {
                id: searchList
                property string focusedChatId: page.focusedChatId
                property string filterText: page.searchQuery.toLowerCase()
                function focusIndexPath(indexPath) {
                    page.focusChatInList(indexPath, searchList, dataModel)
                }
                dataModel: chatModel
                focusPolicy: FocusPolicy.KeyAndTouch
                horizontalAlignment: HorizontalAlignment.Fill
                verticalAlignment: VerticalAlignment.Fill
                layoutProperties: StackLayoutProperties {
                    spaceQuota: 1
                }
                onActivationChanged: {
                    if (active) {
                        focusIndexPath(indexPath)
                    }
                }
                onSelectionChanged: {
                    if (selected) {
                        page.focusChat(indexPath, dataModel)
                    }
                }
                onTriggered: {
                    focusIndexPath(indexPath)
                    page.openChatRow(dataModel.data(indexPath))
                }

                listItemComponents: [
                    ListItemComponent {
                        type: ""

                        CustomListItem {
                            id: searchItem
                            dividerVisible: false
                            highlightAppearance: HighlightAppearance.None
                            focusPolicy: FocusPolicy.KeyAndTouch
                            navigation.focusPolicy: NavigationFocusPolicy.Focusable
                            property bool rowFocused: searchItem.focused
                                    || searchItem.ListItem.active
                                    || searchItem.ListItem.selected
                                    || ListItemData.chatId == searchItem.ListItem.view.focusedChatId
                            property bool rowVisible: searchItem.ListItem.view.filterText.length == 0
                                    || (ListItemData.title && ListItemData.title.toLowerCase().indexOf(searchItem.ListItem.view.filterText) >= 0)
                                    || (ListItemData.lastText && ListItemData.lastText.toLowerCase().indexOf(searchItem.ListItem.view.filterText) >= 0)
                            visible: rowVisible
                            preferredHeight: rowVisible ? 88 : 0
                            onFocusedChanged: {
                                if (focused && rowVisible) {
                                    searchItem.ListItem.view.focusIndexPath(searchItem.ListItem.indexPath)
                                }
                            }

                            Container {
                                background: rowFocused ? Color.create("#1d1d1d") : Color.create("#050505")
                                leftPadding: 0
                                rightPadding: 16
                                topPadding: 10
                                bottomPadding: 10
                                horizontalAlignment: HorizontalAlignment.Fill
                                layout: StackLayout {
                                    orientation: LayoutOrientation.LeftToRight
                                }

                                Container {
                                    preferredWidth: rowFocused ? 9 : 3
                                    background: rowFocused ? Color.create("#5a5a5a") : Color.create("#101010")
                                    verticalAlignment: VerticalAlignment.Fill
                                }

                                ImageView {
                                    preferredWidth: 44
                                    preferredHeight: 44
                                    leftMargin: 13
                                    imageSource: "asset:///icons/chat.png"
                                    verticalAlignment: VerticalAlignment.Center
                                }

                                Container {
                                    leftMargin: 14
                                    verticalAlignment: VerticalAlignment.Center
                                    layoutProperties: StackLayoutProperties {
                                        spaceQuota: 1
                                    }

                                    Label {
                                        text: ListItemData.title
                                        textStyle.color: Color.White
                                        textStyle.base: pretendardTextStyle.style
                                        textStyle.fontWeight: FontWeight.Normal
                                        textStyle.fontSize: FontSize.Small
                                        multiline: false
                                    }

                                    Label {
                                        visible: !page.compactChatList
                                        text: ListItemData.lastText
                                        textStyle.color: Color.create("#8f8f8f")
                                        textStyle.base: pretendardTextStyle.style
                                        textStyle.fontSize: FontSize.XSmall
                                        multiline: false
                                    }
                                }
                            }
                        }
                    }
                ]
            }
        }

        Container {
            visible: authorized && screen == "sessions"
            horizontalAlignment: HorizontalAlignment.Fill
            verticalAlignment: VerticalAlignment.Fill
            layoutProperties: StackLayoutProperties {
                spaceQuota: 1
            }
            layout: StackLayout {
            }

            Container {
                leftPadding: 20
                rightPadding: 20
                topPadding: 20
                bottomPadding: 10
                horizontalAlignment: HorizontalAlignment.Fill

                Label {
                    text: "기기"
                    textStyle.fontSize: FontSize.Large
                    textStyle.fontWeight: FontWeight.Normal
                    textStyle.color: Color.White
                    textStyle.base: pretendardTextStyle.style
                }

                Label {
                    text: "이 계정에 로그인된 세션 목록입니다. 다른 세션을 누르면 종료할 수 있습니다."
                    multiline: true
                    textStyle.color: Color.create("#8f8f8f")
                    textStyle.base: pretendardTextStyle.style
                    textStyle.fontSize: FontSize.XSmall
                }
            }

            ListView {
                dataModel: sessionModel
                focusPolicy: FocusPolicy.KeyAndTouch
                horizontalAlignment: HorizontalAlignment.Fill
                layoutProperties: StackLayoutProperties {
                    spaceQuota: 1
                }

                onTriggered: {
                    var row = dataModel.data(indexPath)
                    if (row && row.sessionId && !row.current) {
                        pendingTerminateSessionId = row.sessionId
                        terminateSessionDialog.body = (row.app && row.app.length > 0 ? row.app : "알 수 없는 앱")
                                + " 세션을 종료할까요?"
                        terminateSessionDialog.show()
                    }
                }

                listItemComponents: [
                    ListItemComponent {
                        type: ""

                        CustomListItem {
                            dividerVisible: true
                            highlightAppearance: HighlightAppearance.Default
                            focusPolicy: FocusPolicy.KeyAndTouch
                            navigation.focusPolicy: NavigationFocusPolicy.Focusable

                            Container {
                                leftPadding: 20
                                rightPadding: 20
                                topPadding: 10
                                bottomPadding: 10
                                horizontalAlignment: HorizontalAlignment.Fill

                                Container {
                                    horizontalAlignment: HorizontalAlignment.Fill
                                    layout: StackLayout {
                                        orientation: LayoutOrientation.LeftToRight
                                    }

                                    Label {
                                        text: ListItemData.app && ListItemData.app.length > 0
                                                ? ListItemData.app : "알 수 없는 앱"
                                        multiline: false
                                        layoutProperties: StackLayoutProperties {
                                            spaceQuota: 1
                                        }
                                        textStyle.color: Color.White
                                        textStyle.base: pretendardTextStyle.style
                                        textStyle.fontSize: FontSize.Small
                                    }

                                    Label {
                                        visible: ListItemData.current === true
                                        text: "현재 기기"
                                        multiline: false
                                        textStyle.color: Color.create("#6bb56b")
                                        textStyle.base: pretendardTextStyle.style
                                        textStyle.fontSize: FontSize.XSmall
                                    }
                                }

                                Label {
                                    text: (ListItemData.device ? ListItemData.device : "")
                                            + "  ·  " + (ListItemData.platform ? ListItemData.platform : "")
                                    multiline: false
                                    textStyle.color: Color.create("#9a9a9a")
                                    textStyle.base: pretendardTextStyle.style
                                    textStyle.fontSize: FontSize.XSmall
                                }

                                Label {
                                    visible: ListItemData.ip && ListItemData.ip.length > 0
                                    text: "IP " + ListItemData.ip
                                    multiline: false
                                    textStyle.color: Color.create("#8f8f8f")
                                    textStyle.base: pretendardTextStyle.style
                                    textStyle.fontSize: FontSize.XXSmall
                                }
                            }
                        }
                    }
                ]
            }
        }

        Container {
            visible: authorized && screen == "new_chat"
            horizontalAlignment: HorizontalAlignment.Fill
            verticalAlignment: VerticalAlignment.Fill
            layoutProperties: StackLayoutProperties {
                spaceQuota: 1
            }
            layout: StackLayout {
            }

            Container {
                leftPadding: 20
                rightPadding: 20
                topPadding: 20
                bottomPadding: 10
                horizontalAlignment: HorizontalAlignment.Fill

                Label {
                    text: "새로운 대화"
                    textStyle.fontSize: FontSize.Large
                    textStyle.fontWeight: FontWeight.Normal
                    textStyle.color: Color.White
                    textStyle.base: pretendardTextStyle.style
                }

                Label {
                    text: "시작할 대화의 종류를 선택하세요."
                    textStyle.color: Color.create("#8f8f8f")
                    textStyle.base: pretendardTextStyle.style
                    textStyle.fontSize: FontSize.XSmall
                }
            }

            Container {
                leftPadding: 20
                rightPadding: 20
                topPadding: 8
                horizontalAlignment: HorizontalAlignment.Fill

                Button {
                    text: "대화 시작"
                    horizontalAlignment: HorizontalAlignment.Fill
                    onClicked: {
                        contactPickMode = "chat"
                        app.requestContacts()
                        setScreen("new_chat_pick")
                    }
                }

                Button {
                    text: "그룹 만들기"
                    topMargin: 12
                    horizontalAlignment: HorizontalAlignment.Fill
                    onClicked: {
                        groupPickIds = []
                        groupPickNames = []
                        groupPickSummary = ""
                        newGroupNameField.text = ""
                        app.requestContacts()
                        setScreen("new_group")
                    }
                }

                Button {
                    text: "채널 만들기"
                    topMargin: 12
                    horizontalAlignment: HorizontalAlignment.Fill
                    onClicked: {
                        newChannelNameField.text = ""
                        setScreen("new_channel")
                    }
                }

                Button {
                    text: "비밀 대화 시작"
                    topMargin: 12
                    horizontalAlignment: HorizontalAlignment.Fill
                    onClicked: {
                        contactPickMode = "secret"
                        app.requestContacts()
                        setScreen("new_chat_pick")
                    }
                }
            }
        }

        Container {
            visible: authorized && screen == "new_chat_pick"
            horizontalAlignment: HorizontalAlignment.Fill
            verticalAlignment: VerticalAlignment.Fill
            layoutProperties: StackLayoutProperties {
                spaceQuota: 1
            }
            layout: StackLayout {
            }

            Container {
                leftPadding: 20
                rightPadding: 20
                topPadding: 20
                bottomPadding: 10
                horizontalAlignment: HorizontalAlignment.Fill

                Label {
                    text: contactPickMode == "secret" ? "비밀 대화 시작" : "대화 시작"
                    textStyle.fontSize: FontSize.Large
                    textStyle.fontWeight: FontWeight.Normal
                    textStyle.color: Color.White
                    textStyle.base: pretendardTextStyle.style
                }

                Label {
                    text: contactPickMode == "secret"
                            ? "비밀 대화를 나눌 상대를 선택하세요. 종단간 암호화되며 이 기기에서만 열립니다."
                            : "대화를 시작할 상대를 선택하세요."
                    multiline: true
                    textStyle.color: Color.create("#8f8f8f")
                    textStyle.base: pretendardTextStyle.style
                    textStyle.fontSize: FontSize.XSmall
                }
            }

            ListView {
                dataModel: contactModel
                horizontalAlignment: HorizontalAlignment.Fill
                layoutProperties: StackLayoutProperties {
                    spaceQuota: 1
                }

                onTriggered: {
                    var row = dataModel.data(indexPath)
                    if (!row || !row.userId) {
                        return
                    }
                    if (page.contactPickMode == "secret") {
                        localStatus = app.createSecretChat(row.userId)
                    } else {
                        app.openPrivateChat(row.userId)
                    }
                }

                listItemComponents: [
                    ListItemComponent {
                        type: ""

                        CustomListItem {
                            dividerVisible: true
                            highlightAppearance: HighlightAppearance.Default
                            focusPolicy: FocusPolicy.KeyAndTouch
                            navigation.focusPolicy: NavigationFocusPolicy.Focusable

                            Container {
                                leftPadding: 6
                                rightPadding: 6
                                topPadding: 10
                                bottomPadding: 10
                                horizontalAlignment: HorizontalAlignment.Fill
                                layout: StackLayout {
                                    orientation: LayoutOrientation.LeftToRight
                                }

                                Container {
                                    preferredWidth: 46
                                    minWidth: 46
                                    maxWidth: 46
                                    preferredHeight: 46
                                    minHeight: 46
                                    maxHeight: 46
                                    background: Color.create("#3e8bff")
                                    verticalAlignment: VerticalAlignment.Center
                                    layout: DockLayout {
                                    }

                                    Label {
                                        text: ListItemData.name && ListItemData.name.length > 0
                                                ? ListItemData.name.substring(0, 1) : "?"
                                        horizontalAlignment: HorizontalAlignment.Center
                                        verticalAlignment: VerticalAlignment.Center
                                        textStyle.color: Color.White
                                        textStyle.base: pretendardTextStyle.style
                                        textStyle.fontSize: FontSize.Small
                                    }
                                }

                                Label {
                                    leftMargin: 14
                                    verticalAlignment: VerticalAlignment.Center
                                    layoutProperties: StackLayoutProperties {
                                        spaceQuota: 1
                                    }
                                    text: ListItemData.name && ListItemData.name.length > 0
                                            ? ListItemData.name : ("사용자 " + ListItemData.userId)
                                    multiline: false
                                    textStyle.color: Color.White
                                    textStyle.base: pretendardTextStyle.style
                                    textStyle.fontSize: FontSize.Small
                                }
                            }
                        }
                    }
                ]
            }
        }

        Container {
            visible: authorized && screen == "new_group"
            horizontalAlignment: HorizontalAlignment.Fill
            verticalAlignment: VerticalAlignment.Fill
            layoutProperties: StackLayoutProperties {
                spaceQuota: 1
            }
            layout: StackLayout {
            }

            Container {
                leftPadding: 20
                rightPadding: 20
                topPadding: 20
                bottomPadding: 10
                horizontalAlignment: HorizontalAlignment.Fill

                Label {
                    text: "그룹 만들기"
                    textStyle.fontSize: FontSize.Large
                    textStyle.fontWeight: FontWeight.Normal
                    textStyle.color: Color.White
                    textStyle.base: pretendardTextStyle.style
                }

                TextField {
                    id: newGroupNameField
                    topMargin: 12
                    hintText: "그룹 이름"
                    clearButtonVisible: true
                    textFormat: TextFormat.Plain
                    horizontalAlignment: HorizontalAlignment.Fill
                }

                Label {
                    topMargin: 8
                    text: groupPickSummary.length > 0
                            ? groupPickSummary
                            : "아래 연락처를 눌러 멤버를 추가하거나 다시 눌러 제외하세요. 멤버 없이 나 혼자인 그룹도 만들 수 있습니다."
                    multiline: true
                    textStyle.color: Color.create("#8fb8e8")
                    textStyle.base: pretendardTextStyle.style
                    textStyle.fontSize: FontSize.XSmall
                }
            }

            ListView {
                // Mirrored so the per-row checkmark bindings re-evaluate when
                // the page-level selection array is reassigned.
                property variant pickedIds: page.groupPickIds
                dataModel: contactModel
                horizontalAlignment: HorizontalAlignment.Fill
                layoutProperties: StackLayoutProperties {
                    spaceQuota: 1
                }

                onTriggered: {
                    page.toggleGroupMember(dataModel.data(indexPath))
                }

                listItemComponents: [
                    ListItemComponent {
                        type: ""

                        CustomListItem {
                            id: groupPickItem
                            dividerVisible: true
                            highlightAppearance: HighlightAppearance.Default
                            focusPolicy: FocusPolicy.KeyAndTouch
                            navigation.focusPolicy: NavigationFocusPolicy.Focusable

                            property bool picked: groupPickItem.ListItem.view.pickedIds
                                    && groupPickItem.ListItem.view.pickedIds.indexOf("" + ListItemData.userId) >= 0

                            Container {
                                leftPadding: 6
                                rightPadding: 6
                                topPadding: 10
                                bottomPadding: 10
                                horizontalAlignment: HorizontalAlignment.Fill
                                layout: StackLayout {
                                    orientation: LayoutOrientation.LeftToRight
                                }

                                Container {
                                    preferredWidth: 46
                                    minWidth: 46
                                    maxWidth: 46
                                    preferredHeight: 46
                                    minHeight: 46
                                    maxHeight: 46
                                    background: groupPickItem.picked
                                            ? Color.create("#2d7f68") : Color.create("#3e8bff")
                                    verticalAlignment: VerticalAlignment.Center
                                    layout: DockLayout {
                                    }

                                    Label {
                                        text: groupPickItem.picked
                                                ? "✓"
                                                : (ListItemData.name && ListItemData.name.length > 0
                                                        ? ListItemData.name.substring(0, 1) : "?")
                                        horizontalAlignment: HorizontalAlignment.Center
                                        verticalAlignment: VerticalAlignment.Center
                                        textStyle.color: Color.White
                                        textStyle.base: pretendardTextStyle.style
                                        textStyle.fontSize: FontSize.Small
                                    }
                                }

                                Label {
                                    leftMargin: 14
                                    verticalAlignment: VerticalAlignment.Center
                                    layoutProperties: StackLayoutProperties {
                                        spaceQuota: 1
                                    }
                                    text: ListItemData.name && ListItemData.name.length > 0
                                            ? ListItemData.name : ("사용자 " + ListItemData.userId)
                                    multiline: false
                                    textStyle.color: Color.White
                                    textStyle.base: pretendardTextStyle.style
                                    textStyle.fontSize: FontSize.Small
                                }

                                Label {
                                    visible: groupPickItem.picked
                                    leftMargin: 8
                                    verticalAlignment: VerticalAlignment.Center
                                    text: "선택됨 ✓"
                                    multiline: false
                                    textStyle.color: Color.create("#6bb56b")
                                    textStyle.base: pretendardTextStyle.style
                                    textStyle.fontSize: FontSize.XSmall
                                }
                            }
                        }
                    }
                ]
            }

            Container {
                leftPadding: 20
                rightPadding: 20
                topPadding: 10
                bottomPadding: 16
                horizontalAlignment: HorizontalAlignment.Fill

                Button {
                    text: groupPickIds.length > 0
                            ? ("그룹 만들기 (" + groupPickIds.length + "명)")
                            : "그룹 만들기"
                    horizontalAlignment: HorizontalAlignment.Fill
                    onClicked: {
                        localStatus = app.createGroupChat(newGroupNameField.text, groupPickIds)
                    }
                }
            }
        }

        Container {
            visible: authorized && screen == "new_channel"
            horizontalAlignment: HorizontalAlignment.Fill
            verticalAlignment: VerticalAlignment.Fill
            layoutProperties: StackLayoutProperties {
                spaceQuota: 1
            }
            layout: StackLayout {
            }

            Container {
                leftPadding: 20
                rightPadding: 20
                topPadding: 20
                horizontalAlignment: HorizontalAlignment.Fill

                Label {
                    text: "채널 만들기"
                    textStyle.fontSize: FontSize.Large
                    textStyle.fontWeight: FontWeight.Normal
                    textStyle.color: Color.White
                    textStyle.base: pretendardTextStyle.style
                }

                Label {
                    topMargin: 6
                    text: "채널 이름을 입력하면 새 채널이 만들어지고 내가 관리자가 됩니다. 구독자 초대와 공개 설정은 만든 뒤 텔레그램에서 관리할 수 있습니다."
                    multiline: true
                    textStyle.color: Color.create("#8f8f8f")
                    textStyle.base: pretendardTextStyle.style
                    textStyle.fontSize: FontSize.XSmall
                }

                TextField {
                    id: newChannelNameField
                    topMargin: 14
                    hintText: "채널 이름"
                    clearButtonVisible: true
                    textFormat: TextFormat.Plain
                    horizontalAlignment: HorizontalAlignment.Fill
                }

                Button {
                    text: "채널 만들기"
                    topMargin: 16
                    horizontalAlignment: HorizontalAlignment.Fill
                    onClicked: {
                        localStatus = app.createChannelChat(newChannelNameField.text)
                    }
                }
            }
        }

        Container {
            id: chatPane
            visible: mainAvailable && screen == "chat"
            horizontalAlignment: HorizontalAlignment.Fill
            verticalAlignment: VerticalAlignment.Fill
            layoutProperties: StackLayoutProperties {
                spaceQuota: 1
            }
            layout: DockLayout {
            }

            Container {
                id: chatContent
                enabled: !page.attachmentMenuOpen
                horizontalAlignment: HorizontalAlignment.Fill
                verticalAlignment: VerticalAlignment.Fill
                layout: StackLayout {
                }

            ListView {
                id: messageList
                property string focusedMessageId: page.focusedMessageId
                function focusIndexPath(indexPath) {
                    page.focusMessageInList(indexPath, messageList, dataModel)
                }
                // event handlers inside listItemComponents cannot resolve the
                // document ids at runtime on this OS build, so cells call back
                // through ListItem.view into these forwarders
                function slotTapped(row, index) {
                    page.openPhotoSlot(row, index)
                }
                function msgReply(messageId, text, mediaType) {
                    page.beginReplyToMessage(messageId, text, mediaType)
                }
                function msgCopy(text) {
                    page.copyMessageText(text)
                }
                function msgForward(messageId, text, mediaType) {
                    page.beginForwardMessage(messageId, text, mediaType)
                }
                function msgEdit(messageId, outgoing, text) {
                    page.beginEditMessage(messageId, outgoing, text)
                }
                function msgDelete(messageId) {
                    page.requestDeleteMessage(messageId)
                }
                function msgReact(messageId, emoji) {
                    app.logUiEvent("CTX_REACT id=" + messageId + " emoji=" + emoji)
                    localStatus = app.reactToMessage(messageId, emoji)
                }
                function inlineTap(messageId, kind, data) {
                    app.logUiEvent("INLINE_TAP id=" + messageId + " kind=" + kind)
                    localStatus = app.tapInlineButton(messageId, kind, data)
                }
                function msgPin(messageId, pin) {
                    app.logUiEvent("CTX_PIN id=" + messageId + " pin=" + pin)
                    localStatus = app.pinChatMessage(messageId, pin)
                }
                dataModel: messageModel
                stickToEdgePolicy: ListViewStickToEdgePolicy.None
                focusPolicy: FocusPolicy.KeyAndTouch
                horizontalAlignment: HorizontalAlignment.Fill
                verticalAlignment: VerticalAlignment.Fill
                layoutProperties: StackLayoutProperties {
                    spaceQuota: 1
                }

                attachedObjects: [
                    ListScrollStateHandler {
                        id: messageScrollState

                        onAtBeginningChanged: {
                            if (atBeginning && inChat && messageCountMirror > 0 && !olderLoadPending) {
                                page.cancelAutoScroll()
                                page.tryLoadOlderMessages()
                            }
                        }

                        onAtEndChanged: {
                            page.messageAtEnd = atEnd
                            if (atEnd) {
                                page.chatBottomReached = true
                            }
                        }
                    }
                ]

                onTouch: {
                    if (event.touchType == TouchType.Move) {
                        page.cancelAutoScroll()
                    }
                }

                onCreationCompleted: {
                    page.requestMessageScrollToBottom("list_created", 4)
                }

                onActivationChanged: {
                    if (active) {
                        focusIndexPath(indexPath)
                    }
                }

                onSelectionChanged: {
                    if (selected) {
                        page.focusMessage(indexPath, dataModel)
                    }
                }

                onTriggered: {
                    focusIndexPath(indexPath)
                    page.handleMessageMediaAction(dataModel.data(indexPath))
                }

                listItemComponents: [
                    ListItemComponent {
                        type: ""

                        CustomListItem {
                            id: messageRoot
                            dividerVisible: false
                            highlightAppearance: HighlightAppearance.None
                            focusPolicy: FocusPolicy.KeyAndTouch
                            navigation.focusPolicy: NavigationFocusPolicy.Focusable

                            // ListItemData is not reliably in scope inside
                            // contextActions, so mirror the fields on the root
                            property string ctxMessageId: ListItemData.messageId ? "" + ListItemData.messageId : ""
                            property string ctxText: ListItemData.text ? "" + ListItemData.text : ""
                            property string ctxMediaType: ListItemData.mediaType ? "" + ListItemData.mediaType : ""
                            property bool ctxOutgoing: ListItemData.outgoing === true
                            // binding (allowed in list items) so the pin toggle
                            // handler doesn't have to touch `app` (not allowed)
                            property bool ctxIsPinnedMsg: app.pinnedMessageId == ctxMessageId

                            contextActions: [
                                ActionSet {
                                    title: messageRoot.ctxOutgoing ? "나" : "메시지"
                                    subtitle: messageRoot.ctxText

                                    ActionItem {
                                        title: "답장"
                                        imageSource: "asset:///icons/compose.png"
                                        onTriggered: {
                                            messageRoot.ListItem.view.msgReply(messageRoot.ctxMessageId, messageRoot.ctxText, messageRoot.ctxMediaType)
                                        }
                                    }

                                    ActionItem {
                                        title: "👍 반응"
                                        onTriggered: {
                                            messageRoot.ListItem.view.msgReact(messageRoot.ctxMessageId, "👍")
                                        }
                                    }

                                    ActionItem {
                                        title: "❤️ 반응"
                                        onTriggered: {
                                            messageRoot.ListItem.view.msgReact(messageRoot.ctxMessageId, "❤️")
                                        }
                                    }

                                    ActionItem {
                                        title: "🤣 반응"
                                        onTriggered: {
                                            messageRoot.ListItem.view.msgReact(messageRoot.ctxMessageId, "🤣")
                                        }
                                    }

                                    ActionItem {
                                        title: "🔥 반응"
                                        onTriggered: {
                                            messageRoot.ListItem.view.msgReact(messageRoot.ctxMessageId, "🔥")
                                        }
                                    }

                                    ActionItem {
                                        title: "복사"
                                        imageSource: "asset:///icons/bookmark.png"
                                        enabled: messageRoot.ctxText.length > 0
                                        onTriggered: {
                                            messageRoot.ListItem.view.msgCopy(messageRoot.ctxText)
                                        }
                                    }

                                    ActionItem {
                                        title: messageRoot.ctxIsPinnedMsg ? "고정 해제" : "고정"
                                        imageSource: "asset:///icons/lock.png"
                                        onTriggered: {
                                            messageRoot.ListItem.view.msgPin(messageRoot.ctxMessageId,
                                                    !messageRoot.ctxIsPinnedMsg)
                                        }
                                    }

                                    ActionItem {
                                        title: "전달"
                                        imageSource: "asset:///icons/send.png"
                                        onTriggered: {
                                            messageRoot.ListItem.view.msgForward(messageRoot.ctxMessageId, messageRoot.ctxText, messageRoot.ctxMediaType)
                                        }
                                    }

                                    ActionItem {
                                        title: "편집"
                                        imageSource: "asset:///icons/edit.png"
                                        enabled: messageRoot.ctxOutgoing && messageRoot.ctxText.length > 0
                                        onTriggered: {
                                            messageRoot.ListItem.view.msgEdit(messageRoot.ctxMessageId, messageRoot.ctxOutgoing, messageRoot.ctxText)
                                        }
                                    }

                                    DeleteActionItem {
                                        title: "삭제"
                                        onTriggered: {
                                            messageRoot.ListItem.view.msgDelete(messageRoot.ctxMessageId)
                                        }
                                    }
                                }
                            ]

                            property bool rowFocused: messageRoot.focused
                                    || messageRoot.ListItem.active
                                    || messageRoot.ListItem.selected
                                    || ListItemData.messageId == messageRoot.ListItem.view.focusedMessageId

                            onFocusedChanged: {
                                if (focused) {
                                    messageRoot.ListItem.view.focusIndexPath(messageRoot.ListItem.indexPath)
                                }
                            }

                            onCreationCompleted: {
                                page.logPhotoRowDelegateState(ListItemData, "root_created")
                            }

                            Container {
                                horizontalAlignment: HorizontalAlignment.Fill

                                Container {
                                    visible: ListItemData.serviceMessage === true
                                    horizontalAlignment: HorizontalAlignment.Fill
                                    background: messageRoot.rowFocused ? Color.create("#0d0d0d") : Color.create("#050505")
                                    leftPadding: 24
                                    rightPadding: 24
                                    topPadding: 10
                                    bottomPadding: 10

                                    Label {
                                        horizontalAlignment: HorizontalAlignment.Center
                                        text: ListItemData.text ? ListItemData.text : ""
                                        multiline: true
                                        textStyle.color: Color.create("#8f8f8f")
                                        textStyle.base: pretendardTextStyle.style
                                        textStyle.fontSize: FontSize.XSmall
                                        textStyle.textAlign: TextAlign.Center
                                    }
                                }

                            Container {
                                visible: ListItemData.serviceMessage !== true
                                background: messageRoot.rowFocused ? Color.create("#0d0d0d") : Color.create("#050505")
                                leftPadding: ListItemData.outgoing ? 98 : 14
                                rightPadding: ListItemData.outgoing ? 14 : 98
                                topPadding: 6
                                bottomPadding: 6
                                horizontalAlignment: HorizontalAlignment.Fill
                                layout: StackLayout {
                                    orientation: LayoutOrientation.LeftToRight
                                }

                                Container {
                                    visible: ListItemData.outgoing
                                    layoutProperties: StackLayoutProperties {
                                        spaceQuota: 1
                                    }
                                }

                                Container {
                                    visible: !ListItemData.outgoing
                                    preferredWidth: 64
                                    minWidth: 64
                                    maxWidth: 64
                                    preferredHeight: 50
                                    verticalAlignment: VerticalAlignment.Bottom
                                    layout: DockLayout {
                                    }

                                    Container {
                                        visible: true
                                        opacity: ListItemData.showSenderAvatar ? 1.0 : 0.01
                                        preferredWidth: 46
                                        minWidth: 46
                                        maxWidth: 46
                                        preferredHeight: 46
                                        horizontalAlignment: HorizontalAlignment.Center
                                        verticalAlignment: VerticalAlignment.Bottom
                                        layout: DockLayout {
                                        }

                                        ImageView {
                                            imageSource: ListItemData.senderAvatarSource && ListItemData.senderAvatarSource.length > 0 ? ListItemData.senderAvatarSource : ListItemData.senderAvatarCircleSource
                                            preferredWidth: 46
                                            preferredHeight: 46
                                            scalingMethod: ScalingMethod.AspectFill
                                        }

                                        Label {
                                            visible: !(ListItemData.senderAvatarSource && ListItemData.senderAvatarSource.length > 0)
                                            text: ListItemData.senderInitials ? ListItemData.senderInitials : "T"
                                            horizontalAlignment: HorizontalAlignment.Center
                                            verticalAlignment: VerticalAlignment.Center
                                            textStyle.color: Color.White
                                            textStyle.base: pretendardTextStyle.style
                                            textStyle.fontWeight: FontWeight.Normal
                                            textStyle.fontSize: FontSize.Small
                                        }
                                    }
                                }

                                Container {
                                    visible: messageRoot.rowFocused && ListItemData.outgoing === true
                                    preferredWidth: 6
                                    minWidth: 6
                                    maxWidth: 6
                                    background: Color.White
                                    verticalAlignment: VerticalAlignment.Fill
                                }

                                Container {
                                    background: messageRoot.rowFocused
                                            ? (ListItemData.outgoing ? Color.create("#263b66") : Color.create("#1c1c1c"))
                                            : (ListItemData.outgoing ? Color.create("#1b2f55") : Color.create("#101010"))
                                    leftPadding: 16
                                    rightPadding: 16
                                    topPadding: 10
                                    bottomPadding: 9
                                    horizontalAlignment: ListItemData.outgoing ? HorizontalAlignment.Right : HorizontalAlignment.Left
                                    verticalAlignment: VerticalAlignment.Center
                                    maxWidth: page.messageBubbleMaxWidth(ListItemData.outgoing)
                                    layout: StackLayout {
                                    }

                                        Label {
                                            visible: ListItemData.showSenderName && ListItemData.sender && ListItemData.sender.length > 0
                                            text: ListItemData.sender
                                            textStyle.color: Color.create(ListItemData.senderColor ? ListItemData.senderColor : "#b0b0b0")
                                            textStyle.base: pretendardTextStyle.style
                                            textStyle.fontSize: FontSize.XXSmall
                                            textStyle.fontWeight: FontWeight.Normal
                                            multiline: false
                                        }

                                        Container {
                                            visible: ListItemData.replyText && ListItemData.replyText.length > 0
                                            topMargin: 2
                                            bottomMargin: 7
                                            leftPadding: 9
                                            rightPadding: 9
                                            topPadding: 6
                                            bottomPadding: 6
                                            background: ListItemData.outgoing ? Color.create("#172847") : Color.create("#241a22")
                                            horizontalAlignment: HorizontalAlignment.Fill
                                            layout: StackLayout {
                                                orientation: LayoutOrientation.LeftToRight
                                            }

                                            Container {
                                                background: Color.create(ListItemData.replyColor ? ListItemData.replyColor : (ListItemData.senderColor ? ListItemData.senderColor : "#d96ba8"))
                                                preferredWidth: 4
                                                verticalAlignment: VerticalAlignment.Fill
                                            }

                                            Container {
                                                leftMargin: 8
                                                layoutProperties: StackLayoutProperties {
                                                    spaceQuota: 1
                                                }

                                                Label {
                                                    visible: ListItemData.replySender && ListItemData.replySender.length > 0
                                                    text: ListItemData.replySender
                                                    textStyle.color: Color.create(ListItemData.replyColor ? ListItemData.replyColor : (ListItemData.senderColor ? ListItemData.senderColor : "#d96ba8"))
                                                    textStyle.base: pretendardTextStyle.style
                                                    textStyle.fontSize: FontSize.XXSmall
                                                    multiline: false
                                                }

                                                Label {
                                                    text: ListItemData.replyText
                                                    textStyle.color: Color.create("#d7d7d7")
                                                    textStyle.base: pretendardTextStyle.style
                                                    textStyle.fontSize: FontSize.XXSmall
                                                    multiline: false
                                                }
                                            }
                                        }

                                        Container {
                                            visible: ListItemData.photoThumbCount && ListItemData.photoThumbCount > 0
                                            topMargin: 4
                                            bottomMargin: ListItemData.text && ListItemData.text.length > 0 ? 8 : 2
                                            horizontalAlignment: HorizontalAlignment.Left
                                            layout: StackLayout {
                                            }

                                            onCreationCompleted: {
                                                page.logPhotoLayoutState(ListItemData, "created")
                                            }

                                            Container {
                                                visible: ListItemData.photoThumbSource0 && ListItemData.photoThumbSource0.length > 0
                                                layout: StackLayout {
                                                    orientation: LayoutOrientation.LeftToRight
                                                }

                                                Container {
                                                    visible: ListItemData.photoThumbSource0 && ListItemData.photoThumbSource0.length > 0
                                                    preferredWidth: 90
                                                    minWidth: 90
                                                    maxWidth: 90
                                                    preferredHeight: 90
                                                    minHeight: 90
                                                    maxHeight: 90
                                                    clipContentToBounds: true
                                                    layout: DockLayout {
                                                    }

                                                    ImageView {
                                                        horizontalAlignment: HorizontalAlignment.Fill
                                                        verticalAlignment: VerticalAlignment.Fill
                                                        preferredWidth: 90
                                                        preferredHeight: 90
                                                        imageSource: ListItemData.photoThumbSource0 ? ListItemData.photoThumbSource0 : ""
                                                        scalingMethod: ScalingMethod.AspectFill
                                                    }
                                                    ImageButton {
                                                        defaultImageSource: "asset:///icons/transparent.png"
                                                        pressedImageSource: "asset:///icons/transparent.png"
                                                        preferredWidth: 90
                                                        preferredHeight: 90
                                                        horizontalAlignment: HorizontalAlignment.Fill
                                                        verticalAlignment: VerticalAlignment.Fill
                                                        onClicked: {
                                                            messageRoot.ListItem.view.slotTapped(ListItemData, 0)
                                                        }
                                                    }
                                                }

                                                Container {
                                                    visible: ListItemData.photoThumbSource1 && ListItemData.photoThumbSource1.length > 0
                                                    preferredWidth: 15
                                                    minWidth: 15
                                                    maxWidth: 15
                                                    preferredHeight: 90
                                                }

                                                Container {
                                                    visible: ListItemData.photoThumbSource1 && ListItemData.photoThumbSource1.length > 0
                                                    preferredWidth: 90
                                                    minWidth: 90
                                                    maxWidth: 90
                                                    preferredHeight: 90
                                                    minHeight: 90
                                                    maxHeight: 90
                                                    clipContentToBounds: true
                                                    layout: DockLayout {
                                                    }

                                                    ImageView {
                                                        horizontalAlignment: HorizontalAlignment.Fill
                                                        verticalAlignment: VerticalAlignment.Fill
                                                        preferredWidth: 90
                                                        preferredHeight: 90
                                                        imageSource: ListItemData.photoThumbSource1 ? ListItemData.photoThumbSource1 : ""
                                                        scalingMethod: ScalingMethod.AspectFill
                                                    }
                                                    ImageButton {
                                                        defaultImageSource: "asset:///icons/transparent.png"
                                                        pressedImageSource: "asset:///icons/transparent.png"
                                                        preferredWidth: 90
                                                        preferredHeight: 90
                                                        horizontalAlignment: HorizontalAlignment.Fill
                                                        verticalAlignment: VerticalAlignment.Fill
                                                        onClicked: {
                                                            messageRoot.ListItem.view.slotTapped(ListItemData, 1)
                                                        }
                                                    }
                                                }

                                                Container {
                                                    visible: ListItemData.photoThumbSource2 && ListItemData.photoThumbSource2.length > 0
                                                    preferredWidth: 15
                                                    minWidth: 15
                                                    maxWidth: 15
                                                    preferredHeight: 90
                                                }

                                                Container {
                                                    visible: ListItemData.photoThumbSource2 && ListItemData.photoThumbSource2.length > 0
                                                    preferredWidth: 90
                                                    minWidth: 90
                                                    maxWidth: 90
                                                    preferredHeight: 90
                                                    minHeight: 90
                                                    maxHeight: 90
                                                    clipContentToBounds: true
                                                    layout: DockLayout {
                                                    }

                                                    ImageView {
                                                        horizontalAlignment: HorizontalAlignment.Fill
                                                        verticalAlignment: VerticalAlignment.Fill
                                                        preferredWidth: 90
                                                        preferredHeight: 90
                                                        imageSource: ListItemData.photoThumbSource2 ? ListItemData.photoThumbSource2 : ""
                                                        scalingMethod: ScalingMethod.AspectFill
                                                    }
                                                    ImageButton {
                                                        defaultImageSource: "asset:///icons/transparent.png"
                                                        pressedImageSource: "asset:///icons/transparent.png"
                                                        preferredWidth: 90
                                                        preferredHeight: 90
                                                        horizontalAlignment: HorizontalAlignment.Fill
                                                        verticalAlignment: VerticalAlignment.Fill
                                                        onClicked: {
                                                            messageRoot.ListItem.view.slotTapped(ListItemData, 2)
                                                        }
                                                    }
                                                }

                                                Container {
                                                    visible: ListItemData.photoThumbSource3 && ListItemData.photoThumbSource3.length > 0
                                                    preferredWidth: 15
                                                    minWidth: 15
                                                    maxWidth: 15
                                                    preferredHeight: 90
                                                }

                                                Container {
                                                    visible: ListItemData.photoThumbSource3 && ListItemData.photoThumbSource3.length > 0
                                                    preferredWidth: 90
                                                    minWidth: 90
                                                    maxWidth: 90
                                                    preferredHeight: 90
                                                    minHeight: 90
                                                    maxHeight: 90
                                                    clipContentToBounds: true
                                                    layout: DockLayout {
                                                    }

                                                    ImageView {
                                                        horizontalAlignment: HorizontalAlignment.Fill
                                                        verticalAlignment: VerticalAlignment.Fill
                                                        preferredWidth: 90
                                                        preferredHeight: 90
                                                        imageSource: ListItemData.photoThumbSource3 ? ListItemData.photoThumbSource3 : ""
                                                        scalingMethod: ScalingMethod.AspectFill
                                                    }
                                                    ImageButton {
                                                        defaultImageSource: "asset:///icons/transparent.png"
                                                        pressedImageSource: "asset:///icons/transparent.png"
                                                        preferredWidth: 90
                                                        preferredHeight: 90
                                                        horizontalAlignment: HorizontalAlignment.Fill
                                                        verticalAlignment: VerticalAlignment.Fill
                                                        onClicked: {
                                                            messageRoot.ListItem.view.slotTapped(ListItemData, 3)
                                                        }
                                                    }
                                                }
                                            }

                                            Container {
                                                visible: ListItemData.photoThumbSource4 && ListItemData.photoThumbSource4.length > 0
                                                topMargin: 15
                                                layout: StackLayout {
                                                    orientation: LayoutOrientation.LeftToRight
                                                }

                                                Container {
                                                    visible: ListItemData.photoThumbSource4 && ListItemData.photoThumbSource4.length > 0
                                                    preferredWidth: 90
                                                    minWidth: 90
                                                    maxWidth: 90
                                                    preferredHeight: 90
                                                    minHeight: 90
                                                    maxHeight: 90
                                                    clipContentToBounds: true
                                                    layout: DockLayout {
                                                    }

                                                    ImageView {
                                                        horizontalAlignment: HorizontalAlignment.Fill
                                                        verticalAlignment: VerticalAlignment.Fill
                                                        preferredWidth: 90
                                                        preferredHeight: 90
                                                        imageSource: ListItemData.photoThumbSource4 ? ListItemData.photoThumbSource4 : ""
                                                        scalingMethod: ScalingMethod.AspectFill
                                                    }
                                                    ImageButton {
                                                        defaultImageSource: "asset:///icons/transparent.png"
                                                        pressedImageSource: "asset:///icons/transparent.png"
                                                        preferredWidth: 90
                                                        preferredHeight: 90
                                                        horizontalAlignment: HorizontalAlignment.Fill
                                                        verticalAlignment: VerticalAlignment.Fill
                                                        onClicked: {
                                                            messageRoot.ListItem.view.slotTapped(ListItemData, 4)
                                                        }
                                                    }
                                                }

                                                Container {
                                                    visible: ListItemData.photoThumbSource5 && ListItemData.photoThumbSource5.length > 0
                                                    preferredWidth: 15
                                                    minWidth: 15
                                                    maxWidth: 15
                                                    preferredHeight: 90
                                                }

                                                Container {
                                                    visible: ListItemData.photoThumbSource5 && ListItemData.photoThumbSource5.length > 0
                                                    preferredWidth: 90
                                                    minWidth: 90
                                                    maxWidth: 90
                                                    preferredHeight: 90
                                                    minHeight: 90
                                                    maxHeight: 90
                                                    clipContentToBounds: true
                                                    layout: DockLayout {
                                                    }

                                                    ImageView {
                                                        horizontalAlignment: HorizontalAlignment.Fill
                                                        verticalAlignment: VerticalAlignment.Fill
                                                        preferredWidth: 90
                                                        preferredHeight: 90
                                                        imageSource: ListItemData.photoThumbSource5 ? ListItemData.photoThumbSource5 : ""
                                                        scalingMethod: ScalingMethod.AspectFill
                                                    }
                                                    ImageButton {
                                                        defaultImageSource: "asset:///icons/transparent.png"
                                                        pressedImageSource: "asset:///icons/transparent.png"
                                                        preferredWidth: 90
                                                        preferredHeight: 90
                                                        horizontalAlignment: HorizontalAlignment.Fill
                                                        verticalAlignment: VerticalAlignment.Fill
                                                        onClicked: {
                                                            messageRoot.ListItem.view.slotTapped(ListItemData, 5)
                                                        }
                                                    }
                                                }

                                                Container {
                                                    visible: ListItemData.photoThumbSource6 && ListItemData.photoThumbSource6.length > 0
                                                    preferredWidth: 15
                                                    minWidth: 15
                                                    maxWidth: 15
                                                    preferredHeight: 90
                                                }

                                                Container {
                                                    visible: ListItemData.photoThumbSource6 && ListItemData.photoThumbSource6.length > 0
                                                    preferredWidth: 90
                                                    minWidth: 90
                                                    maxWidth: 90
                                                    preferredHeight: 90
                                                    minHeight: 90
                                                    maxHeight: 90
                                                    clipContentToBounds: true
                                                    layout: DockLayout {
                                                    }

                                                    ImageView {
                                                        horizontalAlignment: HorizontalAlignment.Fill
                                                        verticalAlignment: VerticalAlignment.Fill
                                                        preferredWidth: 90
                                                        preferredHeight: 90
                                                        imageSource: ListItemData.photoThumbSource6 ? ListItemData.photoThumbSource6 : ""
                                                        scalingMethod: ScalingMethod.AspectFill
                                                    }
                                                    ImageButton {
                                                        defaultImageSource: "asset:///icons/transparent.png"
                                                        pressedImageSource: "asset:///icons/transparent.png"
                                                        preferredWidth: 90
                                                        preferredHeight: 90
                                                        horizontalAlignment: HorizontalAlignment.Fill
                                                        verticalAlignment: VerticalAlignment.Fill
                                                        onClicked: {
                                                            messageRoot.ListItem.view.slotTapped(ListItemData, 6)
                                                        }
                                                    }
                                                }

                                                Container {
                                                    visible: ListItemData.photoThumbSource7 && ListItemData.photoThumbSource7.length > 0
                                                    preferredWidth: 15
                                                    minWidth: 15
                                                    maxWidth: 15
                                                    preferredHeight: 90
                                                }

                                                Container {
                                                    visible: ListItemData.photoThumbSource7 && ListItemData.photoThumbSource7.length > 0
                                                    preferredWidth: 90
                                                    minWidth: 90
                                                    maxWidth: 90
                                                    preferredHeight: 90
                                                    minHeight: 90
                                                    maxHeight: 90
                                                    clipContentToBounds: true
                                                    layout: DockLayout {
                                                    }

                                                    ImageView {
                                                        horizontalAlignment: HorizontalAlignment.Fill
                                                        verticalAlignment: VerticalAlignment.Fill
                                                        preferredWidth: 90
                                                        preferredHeight: 90
                                                        imageSource: ListItemData.photoThumbSource7 ? ListItemData.photoThumbSource7 : ""
                                                        scalingMethod: ScalingMethod.AspectFill
                                                    }
                                                    ImageButton {
                                                        defaultImageSource: "asset:///icons/transparent.png"
                                                        pressedImageSource: "asset:///icons/transparent.png"
                                                        preferredWidth: 90
                                                        preferredHeight: 90
                                                        horizontalAlignment: HorizontalAlignment.Fill
                                                        verticalAlignment: VerticalAlignment.Fill
                                                        onClicked: {
                                                            messageRoot.ListItem.view.slotTapped(ListItemData, 7)
                                                        }
                                                    }
                                                }
                                            }

                                            Container {
                                                visible: ListItemData.photoThumbSource8 && ListItemData.photoThumbSource8.length > 0
                                                topMargin: 15
                                                layout: StackLayout {
                                                    orientation: LayoutOrientation.LeftToRight
                                                }

                                                Container {
                                                    visible: ListItemData.photoThumbSource8 && ListItemData.photoThumbSource8.length > 0
                                                    preferredWidth: 90
                                                    minWidth: 90
                                                    maxWidth: 90
                                                    preferredHeight: 90
                                                    minHeight: 90
                                                    maxHeight: 90
                                                    clipContentToBounds: true
                                                    layout: DockLayout {
                                                    }

                                                    ImageView {
                                                        horizontalAlignment: HorizontalAlignment.Fill
                                                        verticalAlignment: VerticalAlignment.Fill
                                                        preferredWidth: 90
                                                        preferredHeight: 90
                                                        imageSource: ListItemData.photoThumbSource8 ? ListItemData.photoThumbSource8 : ""
                                                        scalingMethod: ScalingMethod.AspectFill
                                                    }
                                                    ImageButton {
                                                        defaultImageSource: "asset:///icons/transparent.png"
                                                        pressedImageSource: "asset:///icons/transparent.png"
                                                        preferredWidth: 90
                                                        preferredHeight: 90
                                                        horizontalAlignment: HorizontalAlignment.Fill
                                                        verticalAlignment: VerticalAlignment.Fill
                                                        onClicked: {
                                                            messageRoot.ListItem.view.slotTapped(ListItemData, 8)
                                                        }
                                                    }
                                                }

                                                Container {
                                                    visible: ListItemData.photoThumbSource9 && ListItemData.photoThumbSource9.length > 0
                                                    preferredWidth: 15
                                                    minWidth: 15
                                                    maxWidth: 15
                                                    preferredHeight: 90
                                                }

                                                Container {
                                                    visible: ListItemData.photoThumbSource9 && ListItemData.photoThumbSource9.length > 0
                                                    preferredWidth: 90
                                                    minWidth: 90
                                                    maxWidth: 90
                                                    preferredHeight: 90
                                                    minHeight: 90
                                                    maxHeight: 90
                                                    clipContentToBounds: true
                                                    layout: DockLayout {
                                                    }

                                                    ImageView {
                                                        horizontalAlignment: HorizontalAlignment.Fill
                                                        verticalAlignment: VerticalAlignment.Fill
                                                        preferredWidth: 90
                                                        preferredHeight: 90
                                                        imageSource: ListItemData.photoThumbSource9 ? ListItemData.photoThumbSource9 : ""
                                                        scalingMethod: ScalingMethod.AspectFill
                                                    }
                                                    ImageButton {
                                                        defaultImageSource: "asset:///icons/transparent.png"
                                                        pressedImageSource: "asset:///icons/transparent.png"
                                                        preferredWidth: 90
                                                        preferredHeight: 90
                                                        horizontalAlignment: HorizontalAlignment.Fill
                                                        verticalAlignment: VerticalAlignment.Fill
                                                        onClicked: {
                                                            messageRoot.ListItem.view.slotTapped(ListItemData, 9)
                                                        }
                                                    }
                                                }
                                            }
                                        }


                                        Container {
                                            visible: ListItemData.mediaType == "document"
                                            topMargin: 4
                                            bottomMargin: ListItemData.text && ListItemData.text.length > 0 ? 8 : 2
                                            leftPadding: 0
                                            rightPadding: 0
                                            horizontalAlignment: HorizontalAlignment.Fill
                                            layout: StackLayout {
                                                orientation: LayoutOrientation.LeftToRight
                                            }

                                            Container {
                                                preferredWidth: 56
                                                preferredHeight: 56
                                                minWidth: 56
                                                maxWidth: 56
                                                background: Color.create(ListItemData.outgoing ? "#274a78" : "#3e8bff")
                                                verticalAlignment: VerticalAlignment.Center
                                                layout: DockLayout {
                                                }

                                                Label {
                                                    text: ListItemData.mediaSource && ListItemData.mediaSource.length > 0 ? "✓" : "↓"
                                                    horizontalAlignment: HorizontalAlignment.Center
                                                    verticalAlignment: VerticalAlignment.Center
                                                    textStyle.color: Color.White
                                                    textStyle.base: pretendardTextStyle.style
                                                    textStyle.fontSize: FontSize.Large
                                                }
                                            }

                                            Container {
                                                leftMargin: 12
                                                verticalAlignment: VerticalAlignment.Center
                                                layoutProperties: StackLayoutProperties {
                                                    spaceQuota: 1
                                                }

                                                Label {
                                                    text: ListItemData.fileName && ListItemData.fileName.length > 0 ? ListItemData.fileName : "파일"
                                                    multiline: false
                                                    textStyle.color: Color.create(ListItemData.outgoing ? "#d9e6ff" : "#3e8bff")
                                                    textStyle.base: pretendardTextStyle.style
                                                    textStyle.fontSize: FontSize.Small
                                                }

                                                Label {
                                                    visible: (ListItemData.mediaSource && ListItemData.mediaSource.length > 0)
                                                            || (ListItemData.fileSizeText && ListItemData.fileSizeText.length > 0)
                                                    text: ListItemData.mediaSource && ListItemData.mediaSource.length > 0 ? "저장 위치 선택" : ListItemData.fileSizeText
                                                    multiline: false
                                                    textStyle.color: Color.create("#9a9a9a")
                                                    textStyle.base: pretendardTextStyle.style
                                                    textStyle.fontSize: FontSize.XXSmall
                                                }
                                            }
                                        }

                                        Container {
                                            visible: ListItemData.mediaType == "video"
                                            topMargin: 4
                                            bottomMargin: ListItemData.text && ListItemData.text.length > 0 ? 8 : 2
                                            leftPadding: 0
                                            rightPadding: 0
                                            horizontalAlignment: HorizontalAlignment.Fill
                                            layout: StackLayout {
                                                orientation: LayoutOrientation.LeftToRight
                                            }

                                            Container {
                                                preferredWidth: 56
                                                preferredHeight: 56
                                                minWidth: 56
                                                maxWidth: 56
                                                background: Color.create("#2d7f68")
                                                verticalAlignment: VerticalAlignment.Center
                                                layout: DockLayout {
                                                }

                                                Label {
                                                    text: ListItemData.mediaSource && ListItemData.mediaSource.length > 0 ? "▶" : "↓"
                                                    horizontalAlignment: HorizontalAlignment.Center
                                                    verticalAlignment: VerticalAlignment.Center
                                                    textStyle.color: Color.White
                                                    textStyle.base: pretendardTextStyle.style
                                                    textStyle.fontSize: FontSize.Large
                                                }
                                            }

                                            Container {
                                                leftMargin: 12
                                                verticalAlignment: VerticalAlignment.Center
                                                layoutProperties: StackLayoutProperties {
                                                    spaceQuota: 1
                                                }

                                                Label {
                                                    text: ListItemData.fileName && ListItemData.fileName.length > 0 ? ListItemData.fileName : "동영상"
                                                    multiline: false
                                                    textStyle.color: Color.create("#4bc19f")
                                                    textStyle.base: pretendardTextStyle.style
                                                    textStyle.fontSize: FontSize.Small
                                                }

                                                Label {
                                                    visible: (ListItemData.mediaSource && ListItemData.mediaSource.length > 0)
                                                            || (ListItemData.fileSizeText && ListItemData.fileSizeText.length > 0)
                                                    text: ListItemData.mediaSource && ListItemData.mediaSource.length > 0 ? "재생 가능" : ListItemData.fileSizeText
                                                    multiline: false
                                                    textStyle.color: Color.create("#9a9a9a")
                                                    textStyle.base: pretendardTextStyle.style
                                                    textStyle.fontSize: FontSize.XXSmall
                                                }
                                            }
                                        }

                                        Label {
                                            visible: ListItemData.text && ListItemData.text.length > 0
                                            preferredWidth: page.messageTextWidth(ListItemData)
                                            maxWidth: page.messageTextWidth(ListItemData)
                                            text: ListItemData.text
                                            multiline: true
                                            textStyle.color: Color.White
                                            textStyle.base: pretendardTextStyle.style
                                            // A sticker without a renderable JPEG thumbnail shows
                                            // its emoji extra large as the stand-in.
                                            textStyle.fontSize: (ListItemData.contentType == "messageSticker"
                                                    && !(ListItemData.mediaSource && ListItemData.mediaSource.length > 0))
                                                    ? FontSize.XXLarge : FontSize.Small
                                        }

                                        Label {
                                            visible: ListItemData.reactionsText && ListItemData.reactionsText.length > 0
                                            text: ListItemData.reactionsText ? ListItemData.reactionsText : ""
                                            topMargin: 4
                                            textStyle.color: Color.create("#e8c26a")
                                            textStyle.base: pretendardTextStyle.style
                                            textStyle.fontSize: FontSize.XSmall
                                            multiline: false
                                        }

                                        Container {
                                            horizontalAlignment: HorizontalAlignment.Right
                                            layout: StackLayout {
                                                orientation: LayoutOrientation.LeftToRight
                                            }

                                            Label {
                                                text: ListItemData.dateText
                                                textStyle.color: ListItemData.outgoing ? Color.create("#c9d6ef") : Color.create("#8f8f8f")
                                                textStyle.base: pretendardTextStyle.style
                                                textStyle.fontSize: FontSize.XXSmall
                                            }

                                            Label {
                                                visible: ListItemData.outgoing === true
                                                leftMargin: 6
                                                text: ListItemData.readByPeer === true ? "✓✓" : "✓"
                                                textStyle.color: ListItemData.readByPeer === true
                                                        ? Color.create("#6bb56b") : Color.create("#8f8f8f")
                                                textStyle.base: pretendardTextStyle.style
                                                textStyle.fontSize: FontSize.XXSmall
                                            }
                                        }

                                        InlineKbButton {
                                            button: (ListItemData.inlineButtons && ListItemData.inlineButtons.length > 0) ? ListItemData.inlineButtons[0] : undefined
                                            onTapped: messageRoot.ListItem.view.inlineTap(ListItemData.messageId, kind, data)
                                        }
                                        InlineKbButton {
                                            button: (ListItemData.inlineButtons && ListItemData.inlineButtons.length > 1) ? ListItemData.inlineButtons[1] : undefined
                                            onTapped: messageRoot.ListItem.view.inlineTap(ListItemData.messageId, kind, data)
                                        }
                                        InlineKbButton {
                                            button: (ListItemData.inlineButtons && ListItemData.inlineButtons.length > 2) ? ListItemData.inlineButtons[2] : undefined
                                            onTapped: messageRoot.ListItem.view.inlineTap(ListItemData.messageId, kind, data)
                                        }
                                        InlineKbButton {
                                            button: (ListItemData.inlineButtons && ListItemData.inlineButtons.length > 3) ? ListItemData.inlineButtons[3] : undefined
                                            onTapped: messageRoot.ListItem.view.inlineTap(ListItemData.messageId, kind, data)
                                        }
                                        InlineKbButton {
                                            button: (ListItemData.inlineButtons && ListItemData.inlineButtons.length > 4) ? ListItemData.inlineButtons[4] : undefined
                                            onTapped: messageRoot.ListItem.view.inlineTap(ListItemData.messageId, kind, data)
                                        }
                                        InlineKbButton {
                                            button: (ListItemData.inlineButtons && ListItemData.inlineButtons.length > 5) ? ListItemData.inlineButtons[5] : undefined
                                            onTapped: messageRoot.ListItem.view.inlineTap(ListItemData.messageId, kind, data)
                                        }
                                        InlineKbButton {
                                            button: (ListItemData.inlineButtons && ListItemData.inlineButtons.length > 6) ? ListItemData.inlineButtons[6] : undefined
                                            onTapped: messageRoot.ListItem.view.inlineTap(ListItemData.messageId, kind, data)
                                        }
                                        InlineKbButton {
                                            button: (ListItemData.inlineButtons && ListItemData.inlineButtons.length > 7) ? ListItemData.inlineButtons[7] : undefined
                                            onTapped: messageRoot.ListItem.view.inlineTap(ListItemData.messageId, kind, data)
                                        }

                                        Label {
                                            visible: ListItemData.inlineButtons && ListItemData.inlineButtons.length > 8
                                            text: "그 외 버튼은 텔레그램 공식 앱에서 눌러 주세요."
                                            topMargin: 6
                                            multiline: true
                                            textStyle.color: Color.create("#8f8f8f")
                                            textStyle.base: pretendardTextStyle.style
                                            textStyle.fontSize: FontSize.XXSmall
                                        }
                                }

                                Container {
                                    visible: messageRoot.rowFocused && ListItemData.outgoing !== true
                                    preferredWidth: 6
                                    minWidth: 6
                                    maxWidth: 6
                                    background: Color.White
                                    verticalAlignment: VerticalAlignment.Fill
                                }

                                Container {
                                    visible: !ListItemData.outgoing
                                    layoutProperties: StackLayoutProperties {
                                        spaceQuota: 1
                                    }
                                }
                            }
                            }
                        }
                    }
                ]
            }

            Container {
                background: Color.create("#080808")
                leftPadding: 8
                rightPadding: 8
                topPadding: 8
                bottomPadding: 8
                horizontalAlignment: HorizontalAlignment.Fill
                layout: StackLayout {
                }

                Container {
                    visible: emojiStripOpen
                    background: Color.create("#101010")
                    topPadding: 8
                    bottomPadding: 8
                    bottomMargin: 6
                    horizontalAlignment: HorizontalAlignment.Fill

                    ScrollView {
                        scrollViewProperties {
                            scrollMode: ScrollMode.Horizontal
                        }
                        horizontalAlignment: HorizontalAlignment.Fill

                        Container {
                            layout: StackLayout {
                            }

                            Container {
                                layout: StackLayout {
                                    orientation: LayoutOrientation.LeftToRight
                                }

                                Button { text: quickEmojis[0]; preferredWidth: 88; preferredHeight: 76; leftMargin: 6; onClicked: { appendEmoji(quickEmojis[0]) } }
                                Button { text: quickEmojis[1]; preferredWidth: 88; preferredHeight: 76; leftMargin: 6; onClicked: { appendEmoji(quickEmojis[1]) } }
                                Button { text: quickEmojis[2]; preferredWidth: 88; preferredHeight: 76; leftMargin: 6; onClicked: { appendEmoji(quickEmojis[2]) } }
                                Button { text: quickEmojis[3]; preferredWidth: 88; preferredHeight: 76; leftMargin: 6; onClicked: { appendEmoji(quickEmojis[3]) } }
                                Button { text: quickEmojis[4]; preferredWidth: 88; preferredHeight: 76; leftMargin: 6; onClicked: { appendEmoji(quickEmojis[4]) } }
                                Button { text: quickEmojis[5]; preferredWidth: 88; preferredHeight: 76; leftMargin: 6; onClicked: { appendEmoji(quickEmojis[5]) } }
                                Button { text: quickEmojis[6]; preferredWidth: 88; preferredHeight: 76; leftMargin: 6; onClicked: { appendEmoji(quickEmojis[6]) } }
                                Button { text: quickEmojis[7]; preferredWidth: 88; preferredHeight: 76; leftMargin: 6; onClicked: { appendEmoji(quickEmojis[7]) } }
                            }

                            Container {
                                layout: StackLayout {
                                    orientation: LayoutOrientation.LeftToRight
                                }
                                topMargin: 10

                                Button { text: quickEmojis[8]; preferredWidth: 88; preferredHeight: 76; leftMargin: 6; onClicked: { appendEmoji(quickEmojis[8]) } }
                                Button { text: quickEmojis[9]; preferredWidth: 88; preferredHeight: 76; leftMargin: 6; onClicked: { appendEmoji(quickEmojis[9]) } }
                                Button { text: quickEmojis[10]; preferredWidth: 88; preferredHeight: 76; leftMargin: 6; onClicked: { appendEmoji(quickEmojis[10]) } }
                                Button { text: quickEmojis[11]; preferredWidth: 88; preferredHeight: 76; leftMargin: 6; onClicked: { appendEmoji(quickEmojis[11]) } }
                                Button { text: quickEmojis[12]; preferredWidth: 88; preferredHeight: 76; leftMargin: 6; onClicked: { appendEmoji(quickEmojis[12]) } }
                                Button { text: quickEmojis[13]; preferredWidth: 88; preferredHeight: 76; leftMargin: 6; onClicked: { appendEmoji(quickEmojis[13]) } }
                                Button { text: quickEmojis[14]; preferredWidth: 88; preferredHeight: 76; leftMargin: 6; onClicked: { appendEmoji(quickEmojis[14]) } }
                                Button { text: quickEmojis[15]; preferredWidth: 88; preferredHeight: 76; leftMargin: 6; onClicked: { appendEmoji(quickEmojis[15]) } }
                            }

                            Container {
                                layout: StackLayout {
                                    orientation: LayoutOrientation.LeftToRight
                                }
                                topMargin: 10

                                Button { text: quickEmojis[16]; preferredWidth: 88; preferredHeight: 76; leftMargin: 6; onClicked: { appendEmoji(quickEmojis[16]) } }
                                Button { text: quickEmojis[17]; preferredWidth: 88; preferredHeight: 76; leftMargin: 6; onClicked: { appendEmoji(quickEmojis[17]) } }
                                Button { text: quickEmojis[18]; preferredWidth: 88; preferredHeight: 76; leftMargin: 6; onClicked: { appendEmoji(quickEmojis[18]) } }
                                Button { text: quickEmojis[19]; preferredWidth: 88; preferredHeight: 76; leftMargin: 6; onClicked: { appendEmoji(quickEmojis[19]) } }
                                Button { text: quickEmojis[20]; preferredWidth: 88; preferredHeight: 76; leftMargin: 6; onClicked: { appendEmoji(quickEmojis[20]) } }
                                Button { text: quickEmojis[21]; preferredWidth: 88; preferredHeight: 76; leftMargin: 6; onClicked: { appendEmoji(quickEmojis[21]) } }
                                Button { text: quickEmojis[22]; preferredWidth: 88; preferredHeight: 76; leftMargin: 6; onClicked: { appendEmoji(quickEmojis[22]) } }
                                Button { text: quickEmojis[23]; preferredWidth: 88; preferredHeight: 76; leftMargin: 6; onClicked: { appendEmoji(quickEmojis[23]) } }
                            }

                            Container {
                                layout: StackLayout {
                                    orientation: LayoutOrientation.LeftToRight
                                }
                                topMargin: 10

                                Button { text: quickEmojis[24]; preferredWidth: 88; preferredHeight: 76; leftMargin: 6; onClicked: { appendEmoji(quickEmojis[24]) } }
                                Button { text: quickEmojis[25]; preferredWidth: 88; preferredHeight: 76; leftMargin: 6; onClicked: { appendEmoji(quickEmojis[25]) } }
                                Button { text: quickEmojis[26]; preferredWidth: 88; preferredHeight: 76; leftMargin: 6; onClicked: { appendEmoji(quickEmojis[26]) } }
                                Button { text: quickEmojis[27]; preferredWidth: 88; preferredHeight: 76; leftMargin: 6; onClicked: { appendEmoji(quickEmojis[27]) } }
                                Button { text: quickEmojis[28]; preferredWidth: 88; preferredHeight: 76; leftMargin: 6; onClicked: { appendEmoji(quickEmojis[28]) } }
                                Button { text: quickEmojis[29]; preferredWidth: 88; preferredHeight: 76; leftMargin: 6; onClicked: { appendEmoji(quickEmojis[29]) } }
                                Button { text: quickEmojis[30]; preferredWidth: 88; preferredHeight: 76; leftMargin: 6; onClicked: { appendEmoji(quickEmojis[30]) } }
                                Button { text: quickEmojis[31]; preferredWidth: 88; preferredHeight: 76; leftMargin: 6; onClicked: { appendEmoji(quickEmojis[31]) } }
                            }
                        }
                    }
                }

                Container {
                    visible: replyTargetId.length > 0 || editTargetId.length > 0
                    background: Color.create("#151515")
                    leftPadding: 10
                    rightPadding: 8
                    topPadding: 7
                    bottomPadding: 7
                    bottomMargin: 6
                    horizontalAlignment: HorizontalAlignment.Fill
                    layout: StackLayout {
                        orientation: LayoutOrientation.LeftToRight
                    }

                    Container {
                        preferredWidth: 4
                        background: Color.create("#3e8bff")
                        verticalAlignment: VerticalAlignment.Fill
                    }

                    Label {
                        leftMargin: 10
                        verticalAlignment: VerticalAlignment.Center
                        layoutProperties: StackLayoutProperties {
                            spaceQuota: 1
                        }
                        text: editTargetId.length > 0 ? "메시지 편집 중" : ("답장: " + replyPreview)
                        multiline: false
                        textStyle.color: Color.create("#c9d6ef")
                        textStyle.base: pretendardTextStyle.style
                        textStyle.fontSize: FontSize.XSmall
                    }

                    ImageButton {
                        preferredWidth: 44
                        preferredHeight: 44
                        defaultImageSource: "asset:///icons/close.png"
                        pressedImageSource: "asset:///icons/close.png"
                        verticalAlignment: VerticalAlignment.Center
                        onClicked: {
                            cancelComposerContext()
                        }
                    }
                }

                Container {
                    visible: page.hasPendingAttachment()
                    background: Color.create("#151515")
                    leftPadding: 10
                    rightPadding: 8
                    topPadding: 7
                    bottomPadding: 7
                    bottomMargin: 6
                    horizontalAlignment: HorizontalAlignment.Fill
                    layout: StackLayout {
                        orientation: LayoutOrientation.LeftToRight
                    }

                    ImageView {
                        preferredWidth: 52
                        preferredHeight: 52
                        imageSource: page.pendingAttachmentPreviewSource()
                        verticalAlignment: VerticalAlignment.Center
                        scalingMethod: ScalingMethod.AspectFill
                    }

                    Container {
                        visible: page.pendingPhotoCount() > 1
                        preferredWidth: 34
                        preferredHeight: 26
                        leftMargin: 6
                        verticalAlignment: VerticalAlignment.Center
                        background: Color.create("#cc000000")
                        layout: DockLayout {
                        }

                        Label {
                            text: "+" + (page.pendingPhotoCount() - 1)
                            horizontalAlignment: HorizontalAlignment.Center
                            verticalAlignment: VerticalAlignment.Center
                            textStyle.color: Color.White
                            textStyle.base: pretendardTextStyle.style
                            textStyle.fontSize: FontSize.XXSmall
                        }
                    }

                    Container {
                        leftMargin: 10
                        verticalAlignment: VerticalAlignment.Center
                        layoutProperties: StackLayoutProperties {
                            spaceQuota: 1
                        }

                        Label {
                            text: page.pendingAttachmentTitle()
                            textStyle.color: Color.White
                            textStyle.base: pretendardTextStyle.style
                            textStyle.fontSize: FontSize.XXSmall
                            multiline: false
                        }

                        Label {
                            text: page.pendingAttachmentSubtitle()
                            textStyle.color: Color.create("#9a9a9a")
                            textStyle.base: pretendardTextStyle.style
                            textStyle.fontSize: FontSize.XXSmall
                            multiline: false
                        }
                    }

                    ImageButton {
                        preferredWidth: 38
                        preferredHeight: 38
                        defaultImageSource: "asset:///icons/close.png"
                        pressedImageSource: "asset:///icons/close.png"
                        verticalAlignment: VerticalAlignment.Center
                        onClicked: {
                            page.clearPendingAttachment()
                        }
                    }
                }

                Container {
                    layout: StackLayout {
                        orientation: LayoutOrientation.LeftToRight
                    }

                    ImageButton {
                        preferredWidth: 50
                        preferredHeight: 50
                        defaultImageSource: "asset:///icons/emoji.png"
                        pressedImageSource: "asset:///icons/emoji.png"
                        verticalAlignment: VerticalAlignment.Center
                        onClicked: {
                            emojiStripOpen = !emojiStripOpen
                        }
                    }

                    ImageButton {
                        preferredWidth: 50
                        preferredHeight: 50
                        defaultImageSource: "asset:///icons/paperclip.png"
                        pressedImageSource: "asset:///icons/paperclip.png"
                        verticalAlignment: VerticalAlignment.Center
                        onClicked: {
                            page.openAttachmentMenu()
                        }
                    }

                    TextArea {
                        id: messageField
                        hintText: "메시지"
                        inputMode: TextAreaInputMode.Chat
                        textFormat: TextFormat.Auto
                        preferredHeight: page.messageInputPreferredHeight()
                        focusHighlightEnabled: true
                        verticalAlignment: VerticalAlignment.Center
                        horizontalAlignment: HorizontalAlignment.Fill
                        layoutProperties: StackLayoutProperties {
                            spaceQuota: 1
                        }
                        autoSize {
                            maxLineCount: 3
                        }
                        onTextChanging: {
                            page.updateMessageInputLinesForText(text)
                        }
                        onCreationCompleted: {
                            page.updateMessageInputLines()
                        }
                        shortcuts: [
                            Shortcut {
                                key: "Enter"
                                onTriggered: {
                                    if (enterSendsMessage) {
                                        page.sendCurrentMessage()
                                    } else {
                                        messageField.text = messageField.text + "\n"
                                    }
                                }
                            },
                            Shortcut {
                                key: "Shift+Enter"
                                onTriggered: {
                                    messageField.text = messageField.text + "\n"
                                }
                            }
                        ]
                        input {
                            submitKey: SubmitKey.Send
                            submitKeyFocusBehavior: SubmitKeyFocusBehavior.Keep
                            onSubmitted: {
                                page.sendCurrentMessage()
                            }
                        }
                    }

                    ImageButton {
                        preferredWidth: 54
                        preferredHeight: 54
                        defaultImageSource: "asset:///icons/send.png"
                        pressedImageSource: "asset:///icons/send.png"
                        verticalAlignment: VerticalAlignment.Center
                        onClicked: {
                            page.sendCurrentMessage()
                        }
                    }
                }
            }

            }

            Container {
                id: attachmentMenuOverlay
                visible: page.attachmentMenuOpen
                focusPolicy: FocusPolicy.None
                horizontalAlignment: HorizontalAlignment.Fill
                verticalAlignment: VerticalAlignment.Fill
                layout: DockLayout {
                }
                onVisibleChanged: {
                    if (visible) {
                        page.focusAttachmentMenuAction("photo")
                    }
                }

                Container {
                    horizontalAlignment: HorizontalAlignment.Fill
                    verticalAlignment: VerticalAlignment.Fill
                    background: Color.create("#000000")
                    opacity: 0.35
                    onTouch: {
                        if (event.touchType == TouchType.Up) {
                            page.closeAttachmentMenu()
                        }
                    }
                }

                Container {
                    background: Color.create("#050505")
                    horizontalAlignment: HorizontalAlignment.Left
                    verticalAlignment: VerticalAlignment.Bottom
                    leftMargin: 12
                    bottomMargin: 84
                    preferredWidth: 328
                    maxWidth: 328
                    leftPadding: 0
                    rightPadding: 0
                    topPadding: 8
                    bottomPadding: 8
                    layout: StackLayout {
                    }

                    Container {
                        id: attachmentPhotoMenuItem
                        property bool rowFocused: attachmentPhotoMenuItem.focused
                        preferredHeight: 76
                        background: Color.create("#050505")
                        horizontalAlignment: HorizontalAlignment.Fill
                        focusPolicy: FocusPolicy.KeyAndTouch
                        navigation.focusPolicy: NavigationFocusPolicy.Focusable
                        leftPadding: 0
                        rightPadding: 18
                        topPadding: 8
                        bottomPadding: 8
                        layout: StackLayout {
                            orientation: LayoutOrientation.LeftToRight
                        }

                        Container {
                            preferredWidth: 0
                            background: Color.Transparent
                            verticalAlignment: VerticalAlignment.Fill
                        }

                        ImageView {
                            preferredWidth: 42
                            preferredHeight: 42
                            leftMargin: 18
                            imageSource: "asset:///icons/photo.png"
                            verticalAlignment: VerticalAlignment.Center
                        }

                        Container {
                            leftMargin: 16
                            verticalAlignment: VerticalAlignment.Center
                            layoutProperties: StackLayoutProperties {
                                spaceQuota: 1
                            }

                            Label {
                                text: "사진"
                                textStyle.color: Color.White
                                textStyle.base: pretendardTextStyle.style
                                textStyle.fontWeight: FontWeight.Normal
                                textStyle.fontSize: FontSize.Small
                                multiline: false
                            }
                        }

                        onTouch: {
                            if (event.touchType == TouchType.Up) {
                                page.focusAttachmentMenuAction("photo")
                                page.activateAttachmentMenuAction("photo")
                            }
                        }
                        onFocusedChanged: {
                            if (focused) {
                                page.focusedAttachmentMenuAction = "photo"
                            }
                        }
                        gestureHandlers: [
                            TapHandler {
                                onTapped: {
                                    page.focusAttachmentMenuAction("photo")
                                    page.activateAttachmentMenuAction("photo")
                                }
                            }
                        ]
                        shortcuts: [
                            Shortcut {
                                key: "Enter"
                                onTriggered: {
                                    page.activateAttachmentMenuAction("photo")
                                }
                            },
                            Shortcut {
                                key: "Space"
                                onTriggered: {
                                    page.activateAttachmentMenuAction("photo")
                                }
                            }
                        ]
                        keyListeners: [
                            KeyListener {
                                onKeyPressed: {
                                    if (page.handleAttachmentMenuKey(event.key)) {
                                        event.accepted = true
                                    }
                                }
                                onKeyReleased: {
                                    if (page.handleAttachmentMenuConfirmKey(event.key)) {
                                        event.accepted = true
                                    }
                                }
                            }
                        ]
                    }

                    Container {
                        id: attachmentFileMenuItem
                        property bool rowFocused: attachmentFileMenuItem.focused
                        preferredHeight: 76
                        background: Color.create("#050505")
                        horizontalAlignment: HorizontalAlignment.Fill
                        focusPolicy: FocusPolicy.KeyAndTouch
                        navigation.focusPolicy: NavigationFocusPolicy.Focusable
                        leftPadding: 0
                        rightPadding: 18
                        topPadding: 8
                        bottomPadding: 8
                        layout: StackLayout {
                            orientation: LayoutOrientation.LeftToRight
                        }

                        Container {
                            preferredWidth: 0
                            background: Color.Transparent
                            verticalAlignment: VerticalAlignment.Fill
                        }

                        ImageView {
                            preferredWidth: 42
                            preferredHeight: 42
                            leftMargin: 18
                            imageSource: "asset:///icons/paperclip.png"
                            verticalAlignment: VerticalAlignment.Center
                        }

                        Container {
                            leftMargin: 16
                            verticalAlignment: VerticalAlignment.Center
                            layoutProperties: StackLayoutProperties {
                                spaceQuota: 1
                            }

                            Label {
                                text: "파일"
                                textStyle.color: Color.White
                                textStyle.base: pretendardTextStyle.style
                                textStyle.fontWeight: FontWeight.Normal
                                textStyle.fontSize: FontSize.Small
                                multiline: false
                            }
                        }

                        onTouch: {
                            if (event.touchType == TouchType.Up) {
                                page.focusAttachmentMenuAction("file")
                                page.activateAttachmentMenuAction("file")
                            }
                        }
                        onFocusedChanged: {
                            if (focused) {
                                page.focusedAttachmentMenuAction = "file"
                            }
                        }
                        gestureHandlers: [
                            TapHandler {
                                onTapped: {
                                    page.focusAttachmentMenuAction("file")
                                    page.activateAttachmentMenuAction("file")
                                }
                            }
                        ]
                        shortcuts: [
                            Shortcut {
                                key: "Enter"
                                onTriggered: {
                                    page.activateAttachmentMenuAction("file")
                                }
                            },
                            Shortcut {
                                key: "Space"
                                onTriggered: {
                                    page.activateAttachmentMenuAction("file")
                                }
                            }
                        ]
                        keyListeners: [
                            KeyListener {
                                onKeyPressed: {
                                    if (page.handleAttachmentMenuKey(event.key)) {
                                        event.accepted = true
                                    }
                                }
                                onKeyReleased: {
                                    if (page.handleAttachmentMenuConfirmKey(event.key)) {
                                        event.accepted = true
                                    }
                                }
                            }
                        ]
                    }

                    Container {
                        id: attachmentVideoMenuItem
                        property bool rowFocused: attachmentVideoMenuItem.focused
                        preferredHeight: 76
                        background: Color.create("#050505")
                        horizontalAlignment: HorizontalAlignment.Fill
                        focusPolicy: FocusPolicy.KeyAndTouch
                        navigation.focusPolicy: NavigationFocusPolicy.Focusable
                        leftPadding: 0
                        rightPadding: 18
                        topPadding: 8
                        bottomPadding: 8
                        layout: StackLayout {
                            orientation: LayoutOrientation.LeftToRight
                        }

                        Container {
                            preferredWidth: 0
                            background: Color.Transparent
                            verticalAlignment: VerticalAlignment.Fill
                        }

                        ImageView {
                            preferredWidth: 42
                            preferredHeight: 42
                            leftMargin: 18
                            imageSource: "asset:///icons/video.png"
                            verticalAlignment: VerticalAlignment.Center
                        }

                        Container {
                            leftMargin: 16
                            verticalAlignment: VerticalAlignment.Center
                            layoutProperties: StackLayoutProperties {
                                spaceQuota: 1
                            }

                            Label {
                                text: "동영상"
                                textStyle.color: Color.White
                                textStyle.base: pretendardTextStyle.style
                                textStyle.fontWeight: FontWeight.Normal
                                textStyle.fontSize: FontSize.Small
                                multiline: false
                            }
                        }

                        onTouch: {
                            if (event.touchType == TouchType.Up) {
                                page.focusAttachmentMenuAction("video")
                                page.activateAttachmentMenuAction("video")
                            }
                        }
                        onFocusedChanged: {
                            if (focused) {
                                page.focusedAttachmentMenuAction = "video"
                            }
                        }
                        gestureHandlers: [
                            TapHandler {
                                onTapped: {
                                    page.focusAttachmentMenuAction("video")
                                    page.activateAttachmentMenuAction("video")
                                }
                            }
                        ]
                        shortcuts: [
                            Shortcut {
                                key: "Enter"
                                onTriggered: {
                                    page.activateAttachmentMenuAction("video")
                                }
                            },
                            Shortcut {
                                key: "Space"
                                onTriggered: {
                                    page.activateAttachmentMenuAction("video")
                                }
                            }
                        ]
                        keyListeners: [
                            KeyListener {
                                onKeyPressed: {
                                    if (page.handleAttachmentMenuKey(event.key)) {
                                        event.accepted = true
                                    }
                                }
                                onKeyReleased: {
                                    if (page.handleAttachmentMenuConfirmKey(event.key)) {
                                        event.accepted = true
                                    }
                                }
                            }
                        ]
                    }
                }
            }

        }

        Container {
            visible: authorized && (screen == "settings" || screen == "profile" || screen == "saved"
                    || screen == "help" || screen == "profile_edit" || screen == "storage")
            horizontalAlignment: HorizontalAlignment.Fill
            verticalAlignment: VerticalAlignment.Fill
            layoutProperties: StackLayoutProperties {
                spaceQuota: 1
            }
            layout: StackLayout {
            }

            ScrollView {
                scrollViewProperties {
                    scrollMode: ScrollMode.Vertical
                }
                horizontalAlignment: HorizontalAlignment.Fill
                verticalAlignment: VerticalAlignment.Fill

                Container {
                    leftPadding: 18
                    rightPadding: 18
                    topPadding: 18
                    bottomPadding: 24
                    horizontalAlignment: HorizontalAlignment.Fill
                    layout: StackLayout {
                    }

                    Container {
                        visible: screen == "profile"
                        horizontalAlignment: HorizontalAlignment.Fill
                        layout: StackLayout {
                        }

                        Container {
                            horizontalAlignment: HorizontalAlignment.Center
                            preferredWidth: 110
                            preferredHeight: 110
                            background: Color.create(colorForText(currentChatTitle))
                            clipContentToBounds: true
                            layout: DockLayout {
                            }

                            Label {
                                visible: currentChatAvatar.length == 0
                                text: currentChatTitle.length > 0 ? currentChatTitle.charAt(0).toUpperCase() : "T"
                                horizontalAlignment: HorizontalAlignment.Center
                                verticalAlignment: VerticalAlignment.Center
                                textStyle.color: Color.White
                                textStyle.base: pretendardTextStyle.style
                                textStyle.fontSize: FontSize.XLarge
                                textStyle.fontWeight: FontWeight.Normal
                            }

                            ImageView {
                                visible: currentChatAvatar.length > 0
                                imageSource: currentChatAvatar
                                preferredWidth: 110
                                preferredHeight: 110
                                horizontalAlignment: HorizontalAlignment.Fill
                                verticalAlignment: VerticalAlignment.Fill
                                scalingMethod: ScalingMethod.AspectFill
                            }
                        }

                        Label {
                            text: currentChatGroup ? "그룹 대화" : "1:1 대화"
                            horizontalAlignment: HorizontalAlignment.Center
                            topMargin: 6
                            textStyle.color: Color.create("#8f8f8f")
                            textStyle.base: pretendardTextStyle.style
                            textStyle.fontSize: FontSize.XSmall
                        }

                        Label {
                            text: currentChatTitle.length > 0 ? currentChatTitle : "Telegram"
                            horizontalAlignment: HorizontalAlignment.Center
                            topMargin: 12
                            textStyle.color: Color.White
                            textStyle.base: pretendardTextStyle.style
                            textStyle.fontWeight: FontWeight.Normal
                            textStyle.fontSize: FontSize.Large
                        }

                        Container {
                            horizontalAlignment: HorizontalAlignment.Fill
                            layout: DockLayout {
                            }

                            Container {
                                horizontalAlignment: HorizontalAlignment.Fill
                                leftPadding: 6
                                rightPadding: 6
                                topPadding: 14
                                bottomPadding: 12

                                Label {
                                    text: "대화방 검색"
                                    textStyle.color: Color.White
                                    textStyle.base: pretendardTextStyle.style
                                    textStyle.fontSize: FontSize.Small
                                    multiline: false
                                }

                                Label {
                                    text: "이 대화에서 메시지를 찾습니다"
                                    textStyle.color: Color.create("#8f8f8f")
                                    textStyle.base: pretendardTextStyle.style
                                    textStyle.fontSize: FontSize.XXSmall
                                    multiline: true
                                }
                            }

                            ImageButton {
                                defaultImageSource: "asset:///icons/transparent.png"
                                pressedImageSource: "asset:///icons/transparent.png"
                                horizontalAlignment: HorizontalAlignment.Fill
                                verticalAlignment: VerticalAlignment.Fill
                                onClicked: {
                                    setScreen("search")
                                }
                            }
                        }

                        Container {
                            horizontalAlignment: HorizontalAlignment.Fill
                            preferredHeight: 2
                            background: Color.create("#1c1c1c")
                        }

                        Container {
                            horizontalAlignment: HorizontalAlignment.Fill
                            layout: DockLayout {
                            }

                            Container {
                                horizontalAlignment: HorizontalAlignment.Fill
                                leftPadding: 6
                                rightPadding: 6
                                topPadding: 14
                                bottomPadding: 12

                                Label {
                                    text: "알림 끄기"
                                    textStyle.color: Color.White
                                    textStyle.base: pretendardTextStyle.style
                                    textStyle.fontSize: FontSize.Small
                                    multiline: false
                                }

                                Label {
                                    text: "이 대화방의 알림을 켜거나 끕니다"
                                    textStyle.color: Color.create("#8f8f8f")
                                    textStyle.base: pretendardTextStyle.style
                                    textStyle.fontSize: FontSize.XXSmall
                                    multiline: true
                                }
                            }

                            ImageButton {
                                defaultImageSource: "asset:///icons/transparent.png"
                                pressedImageSource: "asset:///icons/transparent.png"
                                horizontalAlignment: HorizontalAlignment.Fill
                                verticalAlignment: VerticalAlignment.Fill
                                onClicked: {
                                    localStatus = app.runCurrentChatAction("mute")
                                }
                            }
                        }

                        Container {
                            horizontalAlignment: HorizontalAlignment.Fill
                            preferredHeight: 2
                            background: Color.create("#1c1c1c")
                        }

                        Container {
                            horizontalAlignment: HorizontalAlignment.Fill
                            layout: DockLayout {
                            }

                            Container {
                                horizontalAlignment: HorizontalAlignment.Fill
                                leftPadding: 6
                                rightPadding: 6
                                topPadding: 14
                                bottomPadding: 12

                                Label {
                                    text: "공유 미디어"
                                    textStyle.color: Color.White
                                    textStyle.base: pretendardTextStyle.style
                                    textStyle.fontSize: FontSize.Small
                                    multiline: false
                                }

                                Label {
                                    text: "대화방 정보를 새로 고칩니다"
                                    textStyle.color: Color.create("#8f8f8f")
                                    textStyle.base: pretendardTextStyle.style
                                    textStyle.fontSize: FontSize.XXSmall
                                    multiline: true
                                }
                            }

                            ImageButton {
                                defaultImageSource: "asset:///icons/transparent.png"
                                pressedImageSource: "asset:///icons/transparent.png"
                                horizontalAlignment: HorizontalAlignment.Fill
                                verticalAlignment: VerticalAlignment.Fill
                                onClicked: {
                                    localStatus = app.runCurrentChatAction("info")
                                }
                            }
                        }

                        Container {
                            horizontalAlignment: HorizontalAlignment.Fill
                            preferredHeight: 2
                            background: Color.create("#1c1c1c")
                        }

                        Container {
                            horizontalAlignment: HorizontalAlignment.Fill
                            layout: DockLayout {
                            }

                            Container {
                                horizontalAlignment: HorizontalAlignment.Fill
                                leftPadding: 6
                                rightPadding: 6
                                topPadding: 14
                                bottomPadding: 12

                                Label {
                                    text: "대화 기록 지우기"
                                    textStyle.color: Color.White
                                    textStyle.base: pretendardTextStyle.style
                                    textStyle.fontSize: FontSize.Small
                                    multiline: false
                                }

                                Label {
                                    text: "이 대화의 메시지 기록을 삭제합니다"
                                    textStyle.color: Color.create("#8f8f8f")
                                    textStyle.base: pretendardTextStyle.style
                                    textStyle.fontSize: FontSize.XXSmall
                                    multiline: true
                                }
                            }

                            ImageButton {
                                defaultImageSource: "asset:///icons/transparent.png"
                                pressedImageSource: "asset:///icons/transparent.png"
                                horizontalAlignment: HorizontalAlignment.Fill
                                verticalAlignment: VerticalAlignment.Fill
                                onClicked: {
                                    confirmDestructiveAction("clear", "대화 기록 지우기", "이 대화의 모든 메시지를 삭제할까요?")
                                }
                            }
                        }

                        Container {
                            horizontalAlignment: HorizontalAlignment.Fill
                            preferredHeight: 2
                            background: Color.create("#1c1c1c")
                        }

                        Container {
                            // Leaving only makes sense for groups/channels; a
                            // 1:1 chat gets the delete row below instead.
                            visible: currentChatGroup
                            horizontalAlignment: HorizontalAlignment.Fill
                            layout: DockLayout {
                            }

                            Container {
                                horizontalAlignment: HorizontalAlignment.Fill
                                leftPadding: 6
                                rightPadding: 6
                                topPadding: 14
                                bottomPadding: 12

                                Label {
                                    text: "대화방 나가기"
                                    textStyle.color: Color.create("#e17076")
                                    textStyle.base: pretendardTextStyle.style
                                    textStyle.fontSize: FontSize.Small
                                    multiline: false
                                }

                                Label {
                                    text: "그룹/채널에서 나가고 대화를 목록에서 삭제합니다"
                                    textStyle.color: Color.create("#8f8f8f")
                                    textStyle.base: pretendardTextStyle.style
                                    textStyle.fontSize: FontSize.XXSmall
                                    multiline: true
                                }
                            }

                            ImageButton {
                                defaultImageSource: "asset:///icons/transparent.png"
                                pressedImageSource: "asset:///icons/transparent.png"
                                horizontalAlignment: HorizontalAlignment.Fill
                                verticalAlignment: VerticalAlignment.Fill
                                onClicked: {
                                    confirmDestructiveAction("leave", "대화방 나가기", "이 대화방에서 나가고 목록에서 삭제할까요?")
                                }
                            }
                        }

                        Container {
                            visible: currentChatGroup
                            horizontalAlignment: HorizontalAlignment.Fill
                            preferredHeight: 2
                            background: Color.create("#1c1c1c")
                        }

                        Container {
                            visible: !currentChatGroup
                            horizontalAlignment: HorizontalAlignment.Fill
                            layout: DockLayout {
                            }

                            Container {
                                horizontalAlignment: HorizontalAlignment.Fill
                                leftPadding: 6
                                rightPadding: 6
                                topPadding: 14
                                bottomPadding: 12

                                Label {
                                    text: "대화방 삭제"
                                    textStyle.color: Color.create("#e17076")
                                    textStyle.base: pretendardTextStyle.style
                                    textStyle.fontSize: FontSize.Small
                                    multiline: false
                                }

                                Label {
                                    text: "대화를 목록에서 삭제합니다"
                                    textStyle.color: Color.create("#8f8f8f")
                                    textStyle.base: pretendardTextStyle.style
                                    textStyle.fontSize: FontSize.XXSmall
                                    multiline: true
                                }
                            }

                            ImageButton {
                                defaultImageSource: "asset:///icons/transparent.png"
                                pressedImageSource: "asset:///icons/transparent.png"
                                horizontalAlignment: HorizontalAlignment.Fill
                                verticalAlignment: VerticalAlignment.Fill
                                onClicked: {
                                    confirmDestructiveAction("delete", "대화방 삭제", "이 대화를 목록에서 삭제할까요?")
                                }
                            }
                        }

                        Container {
                            horizontalAlignment: HorizontalAlignment.Fill
                            preferredHeight: 2
                            background: Color.create("#1c1c1c")
                        }
                    }

                    Container {
                        visible: screen == "settings"
                        horizontalAlignment: HorizontalAlignment.Fill
                        layout: StackLayout {
                        }

                        Label {
                            text: "설정"
                            textStyle.color: Color.White
                            textStyle.base: pretendardTextStyle.style
                            textStyle.fontSize: FontSize.Large
                            textStyle.fontWeight: FontWeight.Normal
                        }

                        Label {
                            text: "계정"
                            textStyle.color: Color.create("#868686")
                            textStyle.base: pretendardTextStyle.style
                            textStyle.fontSize: FontSize.Small
                            topMargin: 18
                        }

                        Container {
                            background: Color.create("#141414")
                            horizontalAlignment: HorizontalAlignment.Fill
                            leftPadding: 14
                            rightPadding: 14
                            topPadding: 12
                            bottomPadding: 12
                            layout: StackLayout {
                                orientation: LayoutOrientation.LeftToRight
                            }

                            Container {
                                preferredWidth: 58
                                minWidth: 58
                                maxWidth: 58
                                preferredHeight: 58
                                minHeight: 58
                                maxHeight: 58
                                background: Color.create(colorForText(app.selfName))
                                verticalAlignment: VerticalAlignment.Center
                                clipContentToBounds: true
                                layout: DockLayout {
                                }

                                Label {
                                    visible: !(app.selfAvatarSource && app.selfAvatarSource.length > 0)
                                    text: app.selfName && app.selfName.length > 0 ? app.selfName.substring(0, 1).toUpperCase() : "T"
                                    horizontalAlignment: HorizontalAlignment.Center
                                    verticalAlignment: VerticalAlignment.Center
                                    textStyle.color: Color.White
                                    textStyle.base: pretendardTextStyle.style
                                    textStyle.fontWeight: FontWeight.Normal
                                    textStyle.fontSize: FontSize.Medium
                                }

                                ImageView {
                                    visible: app.selfAvatarSource && app.selfAvatarSource.length > 0
                                    imageSource: app.selfAvatarSource ? app.selfAvatarSource : ""
                                    preferredWidth: 58
                                    preferredHeight: 58
                                    horizontalAlignment: HorizontalAlignment.Fill
                                    verticalAlignment: VerticalAlignment.Fill
                                    scalingMethod: ScalingMethod.AspectFill
                                }
                            }

                            Container {
                                leftMargin: 14
                                verticalAlignment: VerticalAlignment.Center
                                layoutProperties: StackLayoutProperties {
                                    spaceQuota: 1
                                }

                                Label {
                                    text: app.selfName && app.selfName.length > 0 ? app.selfName : "텔레그램 X BB10"
                                    textStyle.color: Color.White
                                    textStyle.base: pretendardTextStyle.style
                                    textStyle.fontWeight: FontWeight.Normal
                                    textStyle.fontSize: FontSize.Small
                                }
                            }
                        }

                        Container {
                            horizontalAlignment: HorizontalAlignment.Fill
                            layout: DockLayout {
                            }

                            Container {
                                horizontalAlignment: HorizontalAlignment.Fill
                                leftPadding: 6
                                rightPadding: 6
                                topPadding: 14
                                bottomPadding: 12

                                Label {
                                    text: "프로필 편집"
                                    textStyle.color: Color.White
                                    textStyle.base: pretendardTextStyle.style
                                    textStyle.fontSize: FontSize.Small
                                    multiline: false
                                }

                                Label {
                                    text: "이름과 소개를 변경합니다"
                                    textStyle.color: Color.create("#8f8f8f")
                                    textStyle.base: pretendardTextStyle.style
                                    textStyle.fontSize: FontSize.XXSmall
                                    multiline: true
                                }
                            }

                            ImageButton {
                                defaultImageSource: "asset:///icons/transparent.png"
                                pressedImageSource: "asset:///icons/transparent.png"
                                horizontalAlignment: HorizontalAlignment.Fill
                                verticalAlignment: VerticalAlignment.Fill
                                onClicked: {
                                    profileFirstNameField.text = app.selfFirstName
                                    profileLastNameField.text = app.selfLastName
                                    profileBioField.text = app.selfBio
                                    setScreen("profile_edit")
                                }
                            }
                        }

                        Container {
                            horizontalAlignment: HorizontalAlignment.Fill
                            preferredHeight: 2
                            background: Color.create("#1c1c1c")
                        }

                        Label {
                            text: "알림"
                            textStyle.color: Color.create("#868686")
                            textStyle.base: pretendardTextStyle.style
                            textStyle.fontSize: FontSize.Small
                            topMargin: 18
                        }

                        Label {
                            text: "현재 알림: " + notificationModeLabel(notificationModeMirror)
                            textStyle.color: Color.White
                            textStyle.base: pretendardTextStyle.style
                            textStyle.fontSize: FontSize.Small
                        }

                        Container {
                            horizontalAlignment: HorizontalAlignment.Fill
                            layout: DockLayout {
                            }

                            Container {
                                horizontalAlignment: HorizontalAlignment.Fill
                                leftPadding: 6
                                rightPadding: 6
                                topPadding: 14
                                bottomPadding: 12

                                Label {
                                    text: (notificationModeMirror == "private_vps_push" ? "✓ " : "") + "개인 VPS 푸시"
                                    textStyle.color: pushDaemonAvailableMirror ? Color.White : Color.create("#5a5a5a")
                                    textStyle.base: pretendardTextStyle.style
                                    textStyle.fontSize: FontSize.Small
                                    multiline: false
                                }

                                Label {
                                    text: pushDaemonAvailableMirror
                                            ? "개인 VPS 서버를 통해 앱이 꺼져 있어도 알림을 받습니다"
                                            : "이 기능을 쓰려면 'TGXBB10 Push' 헬퍼 앱을 먼저 설치하세요"
                                    textStyle.color: pushDaemonAvailableMirror ? Color.create("#8f8f8f") : Color.create("#e17076")
                                    textStyle.base: pretendardTextStyle.style
                                    textStyle.fontSize: FontSize.XXSmall
                                    multiline: true
                                }
                            }

                            ImageButton {
                                defaultImageSource: "asset:///icons/transparent.png"
                                pressedImageSource: "asset:///icons/transparent.png"
                                horizontalAlignment: HorizontalAlignment.Fill
                                verticalAlignment: VerticalAlignment.Fill
                                enabled: pushDaemonAvailableMirror
                                onClicked: {
                                    if (pushDaemonAvailableMirror) {
                                        selectNotificationMode("private_vps_push")
                                    } else {
                                        localStatus = "TGXBB10 Push 헬퍼 앱이 설치되어 있지 않습니다."
                                    }
                                }
                            }
                        }

                        Container {
                            horizontalAlignment: HorizontalAlignment.Fill
                            preferredHeight: 2
                            background: Color.create("#1c1c1c")
                        }

                        Container {
                            horizontalAlignment: HorizontalAlignment.Fill
                            layout: DockLayout {
                            }

                            Container {
                                horizontalAlignment: HorizontalAlignment.Fill
                                leftPadding: 6
                                rightPadding: 6
                                topPadding: 14
                                bottomPadding: 12

                                Label {
                                    text: (notificationModeMirror == "tbbx_local" ? "✓ " : "") + "로컬 알림"
                                    textStyle.color: Color.White
                                    textStyle.base: pretendardTextStyle.style
                                    textStyle.fontSize: FontSize.Small
                                    multiline: false
                                }

                                Label {
                                    text: "앱 실행 중 도착한 메시지를 BlackBerry Hub에 알립니다"
                                    textStyle.color: Color.create("#8f8f8f")
                                    textStyle.base: pretendardTextStyle.style
                                    textStyle.fontSize: FontSize.XXSmall
                                    multiline: true
                                }
                            }

                            ImageButton {
                                defaultImageSource: "asset:///icons/transparent.png"
                                pressedImageSource: "asset:///icons/transparent.png"
                                horizontalAlignment: HorizontalAlignment.Fill
                                verticalAlignment: VerticalAlignment.Fill
                                onClicked: {
                                    selectNotificationMode("tbbx_local")
                                }
                            }
                        }

                        Container {
                            horizontalAlignment: HorizontalAlignment.Fill
                            preferredHeight: 2
                            background: Color.create("#1c1c1c")
                        }

                        Container {
                            horizontalAlignment: HorizontalAlignment.Fill
                            layout: DockLayout {
                            }

                            Container {
                                horizontalAlignment: HorizontalAlignment.Fill
                                leftPadding: 6
                                rightPadding: 6
                                topPadding: 14
                                bottomPadding: 12

                                Label {
                                    text: "테스트 알림 보내기"
                                    textStyle.color: Color.White
                                    textStyle.base: pretendardTextStyle.style
                                    textStyle.fontSize: FontSize.Small
                                    multiline: false
                                }

                                Label {
                                    text: "Hub에 테스트 알림을 게시합니다 (앱을 나가서 확인)"
                                    textStyle.color: Color.create("#8f8f8f")
                                    textStyle.base: pretendardTextStyle.style
                                    textStyle.fontSize: FontSize.XXSmall
                                    multiline: true
                                }
                            }

                            ImageButton {
                                defaultImageSource: "asset:///icons/transparent.png"
                                pressedImageSource: "asset:///icons/transparent.png"
                                horizontalAlignment: HorizontalAlignment.Fill
                                verticalAlignment: VerticalAlignment.Fill
                                onClicked: {
                                    localStatus = app.sendTestLocalNotification()
                                }
                            }
                        }

                        Container {
                            horizontalAlignment: HorizontalAlignment.Fill
                            preferredHeight: 2
                            background: Color.create("#1c1c1c")
                        }

                        Label {
                            topMargin: 4
                            text: "테스트 알림은 BlackBerry Hub에 표시됩니다. 앱을 최소화한 상태에서 메시지가 오면 알림이 나타납니다."
                            textStyle.color: Color.create("#8f8f8f")
                            textStyle.base: pretendardTextStyle.style
                            textStyle.fontSize: FontSize.XSmall
                            multiline: true
                        }

                        Label {
                            visible: notificationModeMirror == "private_vps_push"
                            text: "깨우기 채널: " + wakeConnectionStateMirror
                            textStyle.color: Color.White
                            textStyle.base: pretendardTextStyle.style
                            textStyle.fontSize: FontSize.Small
                            multiline: true
                        }

                        Label {
                            visible: notificationModeMirror == "private_vps_push" && lastTelegramSyncTimeMirror.length > 0
                            text: "마지막 동기화: " + lastTelegramSyncTimeMirror
                            textStyle.color: Color.create("#8f8f8f")
                            textStyle.base: pretendardTextStyle.style
                            textStyle.fontSize: FontSize.Small
                            multiline: true
                        }

                        Label {
                            text: "채팅"
                            textStyle.color: Color.create("#868686")
                            textStyle.base: pretendardTextStyle.style
                            textStyle.fontSize: FontSize.Small
                            topMargin: 18
                        }

                        CheckBox {
                            text: "간결한 대화 목록"
                            checked: compactChatList
                            onCheckedChanged: {
                                compactChatList = checked
                                app.setUiPreference("compact_chats", checked ? "1" : "0")
                            }
                        }

                        Label {
                            text: "마지막 메시지 미리보기를 숨기고 행 높이를 줄여 한 화면에 더 많은 대화를 보여줍니다."
                            textStyle.color: Color.create("#8f8f8f")
                            textStyle.base: pretendardTextStyle.style
                            textStyle.fontSize: FontSize.XXSmall
                            multiline: true
                        }

                        CheckBox {
                            text: "Enter로 보내기"
                            checked: enterSendsMessage
                            onCheckedChanged: {
                                enterSendsMessage = checked
                                app.setUiPreference("enter_sends", checked ? "1" : "0")
                            }
                        }

                        Container {
                            horizontalAlignment: HorizontalAlignment.Fill
                            layout: DockLayout {
                            }

                            Container {
                                horizontalAlignment: HorizontalAlignment.Fill
                                leftPadding: 6
                                rightPadding: 6
                                topPadding: 14
                                bottomPadding: 12

                                Label {
                                    text: "데이터 및 저장공간"
                                    textStyle.color: Color.White
                                    textStyle.base: pretendardTextStyle.style
                                    textStyle.fontSize: FontSize.Small
                                    multiline: false
                                }

                                Label {
                                    text: "미디어/DB/섬네일 사용량 확인과 캐시 정리"
                                    textStyle.color: Color.create("#8f8f8f")
                                    textStyle.base: pretendardTextStyle.style
                                    textStyle.fontSize: FontSize.XXSmall
                                    multiline: true
                                }
                            }

                            ImageButton {
                                defaultImageSource: "asset:///icons/transparent.png"
                                pressedImageSource: "asset:///icons/transparent.png"
                                horizontalAlignment: HorizontalAlignment.Fill
                                verticalAlignment: VerticalAlignment.Fill
                                onClicked: {
                                    storageSummaryText = app.storageUsageSummary()
                                    setScreen("storage")
                                }
                            }
                        }

                        Container {
                            horizontalAlignment: HorizontalAlignment.Fill
                            layout: DockLayout {
                            }

                            Container {
                                horizontalAlignment: HorizontalAlignment.Fill
                                leftPadding: 6
                                rightPadding: 6
                                topPadding: 14
                                bottomPadding: 12

                                Label {
                                    text: "기기 (세션 관리)"
                                    textStyle.color: Color.White
                                    textStyle.base: pretendardTextStyle.style
                                    textStyle.fontSize: FontSize.Small
                                    multiline: false
                                }

                                Label {
                                    text: "로그인된 기기 목록을 보고 원격으로 로그아웃합니다"
                                    textStyle.color: Color.create("#8f8f8f")
                                    textStyle.base: pretendardTextStyle.style
                                    textStyle.fontSize: FontSize.XXSmall
                                    multiline: true
                                }
                            }

                            ImageButton {
                                defaultImageSource: "asset:///icons/transparent.png"
                                pressedImageSource: "asset:///icons/transparent.png"
                                horizontalAlignment: HorizontalAlignment.Fill
                                verticalAlignment: VerticalAlignment.Fill
                                onClicked: {
                                    app.requestSessions()
                                    setScreen("sessions")
                                }
                            }
                        }

                        Container {
                            horizontalAlignment: HorizontalAlignment.Fill
                            layout: DockLayout {
                            }

                            Container {
                                horizontalAlignment: HorizontalAlignment.Fill
                                leftPadding: 6
                                rightPadding: 6
                                topPadding: 14
                                bottomPadding: 12

                                Label {
                                    text: "2단계 인증 비밀번호"
                                    textStyle.color: Color.White
                                    textStyle.base: pretendardTextStyle.style
                                    textStyle.fontSize: FontSize.Small
                                    multiline: false
                                }

                                Label {
                                    text: "로그인 시 추가로 묻는 비밀번호를 설정/변경합니다"
                                    textStyle.color: Color.create("#8f8f8f")
                                    textStyle.base: pretendardTextStyle.style
                                    textStyle.fontSize: FontSize.XXSmall
                                    multiline: true
                                }
                            }

                            ImageButton {
                                defaultImageSource: "asset:///icons/transparent.png"
                                pressedImageSource: "asset:///icons/transparent.png"
                                horizontalAlignment: HorizontalAlignment.Fill
                                verticalAlignment: VerticalAlignment.Fill
                                onClicked: {
                                    twoFaOldPrompt.inputField.defaultText = ""
                                    twoFaOldPrompt.show()
                                }
                            }
                        }

                        Container {
                            horizontalAlignment: HorizontalAlignment.Fill
                            preferredHeight: 2
                            background: Color.create("#1c1c1c")
                        }

                        Container {
                            horizontalAlignment: HorizontalAlignment.Fill
                            layout: DockLayout {
                            }

                            Container {
                                horizontalAlignment: HorizontalAlignment.Fill
                                leftPadding: 6
                                rightPadding: 6
                                topPadding: 14
                                bottomPadding: 12

                                Label {
                                    text: "저장된 대화 데이터 삭제"
                                    textStyle.color: Color.White
                                    textStyle.base: pretendardTextStyle.style
                                    textStyle.fontSize: FontSize.Small
                                    multiline: false
                                }

                                Label {
                                    text: "대화 목록·메시지·사진 캐시를 이 기기에서 삭제합니다"
                                    textStyle.color: Color.create("#8f8f8f")
                                    textStyle.base: pretendardTextStyle.style
                                    textStyle.fontSize: FontSize.XXSmall
                                    multiline: true
                                }
                            }

                            ImageButton {
                                defaultImageSource: "asset:///icons/transparent.png"
                                pressedImageSource: "asset:///icons/transparent.png"
                                horizontalAlignment: HorizontalAlignment.Fill
                                verticalAlignment: VerticalAlignment.Fill
                                onClicked: {
                                    clearCachedDataDialog.show()
                                }
                            }
                        }

                        Container {
                            horizontalAlignment: HorizontalAlignment.Fill
                            preferredHeight: 2
                            background: Color.create("#1c1c1c")
                        }

                        Container {
                            horizontalAlignment: HorizontalAlignment.Fill
                            layout: DockLayout {
                            }

                            Container {
                                horizontalAlignment: HorizontalAlignment.Fill
                                leftPadding: 6
                                rightPadding: 6
                                topPadding: 14
                                bottomPadding: 12

                                Label {
                                    text: "로그아웃"
                                    textStyle.color: Color.create("#e17076")
                                    textStyle.base: pretendardTextStyle.style
                                    textStyle.fontSize: FontSize.Small
                                    multiline: false
                                }

                                Label {
                                    text: "이 기기에서 계정 연결을 해제합니다"
                                    textStyle.color: Color.create("#8f8f8f")
                                    textStyle.base: pretendardTextStyle.style
                                    textStyle.fontSize: FontSize.XXSmall
                                    multiline: true
                                }
                            }

                            ImageButton {
                                defaultImageSource: "asset:///icons/transparent.png"
                                pressedImageSource: "asset:///icons/transparent.png"
                                horizontalAlignment: HorizontalAlignment.Fill
                                verticalAlignment: VerticalAlignment.Fill
                                onClicked: {
                                    logoutSession()
                                }
                            }
                        }

                        Container {
                            horizontalAlignment: HorizontalAlignment.Fill
                            preferredHeight: 2
                            background: Color.create("#1c1c1c")
                        }
                    }

                    Container {
                        visible: screen == "saved"
                        horizontalAlignment: HorizontalAlignment.Fill
                        layout: StackLayout {
                        }

                        Label {
                            text: "저장한 메시지"
                            textStyle.color: Color.White
                            textStyle.base: pretendardTextStyle.style
                            textStyle.fontSize: FontSize.Large
                            textStyle.fontWeight: FontWeight.Normal
                        }

                        Label {
                            text: "저장한 메시지를 여는 중입니다..."
                            multiline: true
                            textStyle.color: Color.create("#898989")
                            textStyle.base: pretendardTextStyle.style
                            textStyle.fontSize: FontSize.Small
                        }
                    }

                    Container {
                        visible: screen == "profile_edit"
                        horizontalAlignment: HorizontalAlignment.Fill
                        layout: StackLayout {
                        }

                        Label {
                            text: "프로필 편집"
                            textStyle.color: Color.White
                            textStyle.base: pretendardTextStyle.style
                            textStyle.fontSize: FontSize.Large
                            textStyle.fontWeight: FontWeight.Normal
                        }

                        Container {
                            topMargin: 18
                            horizontalAlignment: HorizontalAlignment.Center
                            preferredWidth: 112
                            preferredHeight: 112
                            background: Color.create(colorForText(app.selfName))
                            clipContentToBounds: true
                            layout: DockLayout {
                            }

                            ImageView {
                                visible: app.selfAvatarSource.length > 0
                                imageSource: app.selfAvatarSource
                                horizontalAlignment: HorizontalAlignment.Fill
                                verticalAlignment: VerticalAlignment.Fill
                                scalingMethod: ScalingMethod.AspectFill
                            }

                            Label {
                                visible: app.selfAvatarSource.length == 0
                                text: app.selfName.length > 0 ? app.selfName.charAt(0).toUpperCase() : "T"
                                horizontalAlignment: HorizontalAlignment.Center
                                verticalAlignment: VerticalAlignment.Center
                                textStyle.color: Color.White
                                textStyle.base: pretendardTextStyle.style
                                textStyle.fontSize: FontSize.Large
                            }
                        }

                        Button {
                            topMargin: 10
                            text: "프로필 사진 변경"
                            horizontalAlignment: HorizontalAlignment.Fill
                            onClicked: {
                                profilePhotoPicker.open()
                            }
                        }

                        TextField {
                            id: profileFirstNameField
                            topMargin: 14
                            hintText: "이름"
                            horizontalAlignment: HorizontalAlignment.Fill
                        }

                        TextField {
                            id: profileLastNameField
                            topMargin: 10
                            hintText: "성 (선택)"
                            horizontalAlignment: HorizontalAlignment.Fill
                        }

                        Button {
                            topMargin: 12
                            text: "이름 저장"
                            horizontalAlignment: HorizontalAlignment.Fill
                            onClicked: {
                                localStatus = app.updateProfileName(profileFirstNameField.text, profileLastNameField.text)
                            }
                        }

                        TextArea {
                            id: profileBioField
                            topMargin: 20
                            hintText: "소개 (자기소개)"
                            preferredHeight: 130
                            horizontalAlignment: HorizontalAlignment.Fill
                        }

                        Button {
                            topMargin: 10
                            text: "소개 저장"
                            horizontalAlignment: HorizontalAlignment.Fill
                            onClicked: {
                                localStatus = app.updateProfileBio(profileBioField.text)
                            }
                        }
                    }

                    Container {
                        visible: screen == "storage"
                        horizontalAlignment: HorizontalAlignment.Fill
                        layout: StackLayout {
                        }

                        Label {
                            text: "데이터 및 저장공간"
                            textStyle.color: Color.White
                            textStyle.base: pretendardTextStyle.style
                            textStyle.fontSize: FontSize.Large
                            textStyle.fontWeight: FontWeight.Normal
                        }

                        Label {
                            topMargin: 14
                            text: storageSummaryText.length > 0 ? storageSummaryText : "계산 중..."
                            multiline: true
                            textStyle.color: Color.create("#b8b8b8")
                            textStyle.base: pretendardTextStyle.style
                            textStyle.fontSize: FontSize.Small
                        }

                        Button {
                            topMargin: 18
                            text: "다시 계산"
                            horizontalAlignment: HorizontalAlignment.Fill
                            onClicked: {
                                storageSummaryText = app.storageUsageSummary()
                            }
                        }

                        Button {
                            topMargin: 10
                            text: "저장된 대화 데이터 삭제"
                            horizontalAlignment: HorizontalAlignment.Fill
                            onClicked: {
                                clearCachedDataDialog.show()
                            }
                        }
                    }

                    Container {
                        visible: screen == "help"
                        horizontalAlignment: HorizontalAlignment.Fill
                        layout: StackLayout {
                        }

                        Label {
                            text: "도움말"
                            textStyle.color: Color.White
                            textStyle.base: pretendardTextStyle.style
                            textStyle.fontSize: FontSize.Large
                            textStyle.fontWeight: FontWeight.Normal
                        }

                        Label {
                            topMargin: 12
                            text: "TGXBB10 — BlackBerry 10용 네이티브 텔레그램 클라이언트"
                            multiline: true
                            textStyle.color: Color.White
                            textStyle.base: pretendardTextStyle.style
                            textStyle.fontSize: FontSize.Small
                        }

                        Label {
                            topMargin: 12
                            text: "· 메시지를 길게 누르면 답장/복사/전달/편집/삭제 메뉴가 열립니다.\n· 대화 목록 맨 위로 스크롤하면 이전 메시지를 더 불러옵니다.\n· 사진 묶음에서 원하는 사진을 탭하면 크게 볼 수 있습니다.\n· 채팅방 오른쪽 위 ⋮ 버튼에서 대화방 관리(알림/기록/나가기)를 할 수 있습니다.\n· 알림 모드는 설정에서 바꿀 수 있습니다."
                            multiline: true
                            textStyle.color: Color.create("#b8b8b8")
                            textStyle.base: pretendardTextStyle.style
                            textStyle.fontSize: FontSize.XSmall
                        }

                        Label {
                            topMargin: 16
                            text: "디버그 빌드는 앱 이름 뒤에 D가 붙습니다."
                            multiline: true
                            textStyle.color: Color.create("#7a7a7a")
                            textStyle.base: pretendardTextStyle.style
                            textStyle.fontSize: FontSize.XXSmall
                        }
                    }
                }
            }
        }

        Container {
            visible: false
            background: Color.create("#050505")
            leftPadding: 16
            rightPadding: 16
            topPadding: 8
            bottomPadding: 8
            horizontalAlignment: HorizontalAlignment.Fill

            Label {
                id: statusLabel
                multiline: true
                text: page.localStatus
                textStyle.color: Color.create("#9a9a9a")
                textStyle.base: pretendardTextStyle.style
                textStyle.fontSize: FontSize.XXSmall
            }
        }
    }
}
