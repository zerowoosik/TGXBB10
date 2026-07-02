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
    property string screen: "main"
    property bool inChat: screen == "chat"
    property string previousScreen: "main"
    property int activeTab: 2
    property int chatFolder: 0
    property bool showMainMenu: false
    property string nativeActionMode: ""
    property string currentChatId: ""
    property string currentChatTitle: ""
    property string currentChatType: ""
    property bool currentChatGroup: false
    property string focusedChatId: ""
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
    property string notificationModeMirror: app.notificationMode()
    property string wakeConnectionStateMirror: app.wakeConnectionState()
    property string lastTelegramSyncTimeMirror: app.lastTelegramSyncTime()
    property int messageInputLines: 1
    property int groupIncomingBubbleInset: 64
    property int groupIncomingBubbleMaxWidth: 544
    property int directIncomingBubbleMaxWidth: 608
    property int outgoingBubbleMaxWidth: 560
    property string imageViewerSource: ""
    property real imageViewerZoom: 1.0
    property real imageViewerPinchBaseZoom: 1.0
    property string pendingMediaSaveSource: ""
    property string pendingMediaSaveLocalPath: ""
    property string pendingMediaSaveName: "telegram-file"

    actionBarVisibility: ChromeVisibility.Hidden
    actionBarAutoHideBehavior: ActionBarAutoHideBehavior.Disabled

    actions: [
        ActionItem {
            title: page.nativeActionTitle(0)
            imageSource: page.nativeActionIcon(0)
            enabled: page.hasNativeActionSlot(0)
            ActionBar.placement: ActionBarPlacement.Signature
            onTriggered: {
                page.activateNativeAction(0)
            }
        },
        ActionItem {
            title: page.nativeActionTitle(1)
            imageSource: page.nativeActionIcon(1)
            enabled: page.hasNativeActionSlot(1)
            ActionBar.placement: ActionBarPlacement.InOverflow
            onTriggered: {
                page.activateNativeAction(1)
            }
        },
        ActionItem {
            title: page.nativeActionTitle(2)
            imageSource: page.nativeActionIcon(2)
            enabled: page.hasNativeActionSlot(2)
            ActionBar.placement: ActionBarPlacement.InOverflow
            onTriggered: {
                page.activateNativeAction(2)
            }
        },
        ActionItem {
            title: page.nativeActionTitle(3)
            imageSource: page.nativeActionIcon(3)
            enabled: page.hasNativeActionSlot(3)
            ActionBar.placement: ActionBarPlacement.InOverflow
            onTriggered: {
                page.activateNativeAction(3)
            }
        },
        ActionItem {
            title: page.nativeActionTitle(4)
            imageSource: page.nativeActionIcon(4)
            enabled: page.hasNativeActionSlot(4)
            ActionBar.placement: ActionBarPlacement.InOverflow
            onTriggered: {
                page.activateNativeAction(4)
            }
        }
    ]

    function setScreen(nextScreen) {
        if (screen != nextScreen) {
            previousScreen = screen
        }
        nativeActionMode = ""
        showMainMenu = false
        screen = nextScreen
        if (screen == "main") {
            activeTab = 2
        }
        localStatus = ""
        if (nextScreen == "settings") {
            reloadNotificationSettings()
        }
    }

    function reloadNotificationSettings() {
        notificationModeMirror = app.notificationMode()
        wakeConnectionStateMirror = app.wakeConnectionState()
        lastTelegramSyncTimeMirror = app.lastTelegramSyncTime()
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
    }

    function showMain() {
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
            app.closeCurrentChat()
            currentChatId = ""
            currentChatTitle = ""
            currentChatType = ""
            currentChatGroup = false
            messageField.text = ""
            updateMessageInputLines()
            setScreen("main")
            app.refreshChats()
        }
    }

    function navigateBack() {
        if (!authorized) {
            if (authScreen == "country") {
                authScreen = "phone"
            } else if (authScreen == "code") {
                authScreen = "phone"
            } else if (authScreen == "phone") {
                authScreen = "welcome"
            }
            localStatus = ""
        } else if (showMainMenu) {
            closeMainMenu(true)
        } else if (inChat) {
            closeChat()
        } else if (screen != "main") {
            nativeActionMode = ""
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
                codeDeliveryText = "다른 기기의 텔레그램 앱으로 코드를 보냈습니다."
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
        if (text.replace(/^\s+|\s+$/g, "").length == 0) {
            return
        }
        localStatus = app.sendCurrentChatMessage(text)
        if (localStatus.indexOf("Sending") >= 0 || localStatus.indexOf("전송") >= 0) {
            messageField.text = ""
            updateMessageInputLines()
            scrollMessagesToBottom()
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

    function scrollMessagesToBottom() {
        if (inChat) {
            messageList.scrollToPosition(ScrollPosition.End, ScrollAnimation.None)
        }
    }

    function openImageViewer(source, fileId) {
        if (source && source.length > 0) {
            imageViewerSource = source
            imageViewerZoom = 1.0
            imageViewerPinchBaseZoom = 1.0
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

    function saveDocumentMedia(fileId, source, localPath, fileName) {
        if (source && source.length > 0) {
            pendingMediaSaveSource = source
            pendingMediaSaveLocalPath = localPath ? localPath : ""
            pendingMediaSaveName = fileName && fileName.length > 0 ? fileName : "telegram-file"
            mediaSavePicker.defaultSaveFileNames = [ pendingMediaSaveName ]
            mediaSavePicker.directories = [ "/accounts/1000/shared/downloads", "/accounts/1000/shared/documents", "/accounts/1000/shared/misc" ]
            mediaSavePicker.open()
            return
        }
        localStatus = app.downloadMediaFile(fileId ? fileId : "")
        if (fileId && fileId.length > 0) {
            localStatus = localStatus + " 완료되면 다시 눌러 저장 위치를 선택하세요."
        }
    }

    function downloadMediaFile(fileId, source) {
        if (source && source.length > 0) {
            localStatus = "이미 다운로드되어 있습니다."
            return
        }
        localStatus = app.downloadMediaFile(fileId ? fileId : "")
    }

    function openLocalMediaFile(source, localPath) {
        var target = localPath && localPath.length > 0 ? localPath : source
        localStatus = app.openLocalFile(target ? target : "")
    }

    function handleMessageMediaAction(row) {
        if (!row || !row.mediaType || row.mediaType.length <= 0) {
            return
        }
        if (row.mediaType == "photo") {
            openImageViewer(row.mediaSource ? row.mediaSource : "", row.fileId ? row.fileId : "")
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
        nativeActionMode = ""
        showMainMenu = false
        currentChatId = ""
        currentChatTitle = ""
        currentChatType = ""
        currentChatGroup = false
        focusedChatId = ""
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

    function openChatRow(row) {
        if (row && row.chatId && row.chatId.length > 0) {
            focusedChatId = row.chatId
            currentChatId = row.chatId
            currentChatTitle = row.title
            currentChatType = row.chatType ? row.chatType : ""
            currentChatGroup = currentChatType.indexOf("group") >= 0 || currentChatType.indexOf("channel") >= 0
            nativeActionMode = ""
            showMainMenu = false
            screen = "chat"
            localStatus = ""
            app.openChat(row.chatId, row.title)
        }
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
        nativeActionMode = ""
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
        if (row.action == "contacts") {
            setScreen("main")
            activateTopTab(0)
        } else if (row.action == "calls") {
            setScreen("main")
            activateTopTab(1)
        } else if (row.action == "saved") {
            setScreen("saved")
        } else if (row.action == "settings") {
            setScreen("settings")
        } else if (row.action == "invite") {
            localStatus = "친구 초대 기능은 준비 중입니다."
        } else if (row.action == "help") {
            localStatus = "도움말은 아직 준비 중입니다."
        }
    }

    function openChatActionMenu() {
        if (!authorized || !inChat) {
            return
        }
        showMainMenu = false
        nativeActionMode = "chat"
        openActionMenu()
    }

    function openComposeMenu() {
        if (!authorized || screen != "main" || activeTab != 2) {
            return
        }
        showMainMenu = false
        nativeActionMode = "compose"
        clearChatFocus()
        openActionMenu()
    }

    function activateChatActionByName(action) {
        if (action == "search") {
            setScreen("search")
        } else if (action == "mute") {
            localStatus = app.runCurrentChatAction("mute")
        } else if (action == "report") {
            localStatus = "신고 기능은 준비 중입니다."
        } else if (action == "leave") {
            localStatus = app.runCurrentChatAction("leave")
            closeChat()
        } else if (action == "pinned") {
            localStatus = "고정된 메시지는 준비 중입니다."
        }
    }

    function hasNativeActionSlot(slot) {
        if (!authorized || slot < 0) {
            return false
        }
        if (nativeActionMode == "compose") {
            return screen == "main" && activeTab == 2 && slot < 5
        }
        if (nativeActionMode == "chat") {
            return inChat && slot < 5
        }
        return false
    }

    function nativeActionTitle(slot) {
        if (nativeActionMode == "compose") {
            var composeTitles = [ "새 대화", "새 그룹", "새 비밀 대화", "새 채널", "연락처" ]
            return slot < composeTitles.length ? composeTitles[slot] : ""
        }
        if (nativeActionMode == "chat") {
            var chatTitles = [ "검색", "알림 끄기", "고정된 메시지", "신고", "그룹 나가기" ]
            return slot < chatTitles.length ? chatTitles[slot] : ""
        }
        return ""
    }

    function nativeActionIcon(slot) {
        if (nativeActionMode == "compose") {
            var composeIcons = [
                "asset:///icons/compose.png",
                "asset:///icons/user.png",
                "asset:///icons/lock.png",
                "asset:///icons/add.png",
                "asset:///icons/contacts.png"
            ]
            return slot < composeIcons.length ? composeIcons[slot] : "asset:///icons/info.png"
        }
        if (nativeActionMode == "chat") {
            var chatIcons = [
                "asset:///icons/search.png",
                "asset:///icons/mute.png",
                "asset:///icons/bookmark.png",
                "asset:///icons/info.png",
                "asset:///icons/close.png"
            ]
            return slot < chatIcons.length ? chatIcons[slot] : "asset:///icons/info.png"
        }
        return "asset:///icons/info.png"
    }

    function activateNativeAction(slot) {
        if (!hasNativeActionSlot(slot)) {
            return
        }
        var mode = nativeActionMode
        nativeActionMode = ""
        if (mode == "chat") {
            var chatActions = [ "search", "mute", "pinned", "report", "leave" ]
            activateChatActionByName(chatActions[slot])
            return
        }

        if (mode != "compose") {
            return
        }
        if (slot == 0) {
            activateTopTab(0)
            localStatus = "연락처에서 새 대화를 시작해 주세요."
        } else if (slot == 1) {
            localStatus = "새 그룹 기능은 준비 중입니다."
        } else if (slot == 2) {
            localStatus = "새 비밀 대화 기능은 준비 중입니다."
        } else if (slot == 3) {
            localStatus = "새 채널 기능은 준비 중입니다."
        } else if (slot == 4) {
            activateTopTab(0)
        }
    }

    function headerTitle() {
        if (!authorized) {
            return "TGXBB10"
        }
        if (screen == "chat" && currentChatTitle.length > 0) {
            return currentChatTitle
        }
        if (screen == "settings") {
            return "설정"
        }
        if (screen == "profile") {
            return "프로필"
        }
        if (screen == "search") {
            return "검색"
        }
        return "Telegram X"
    }

    function headerSubtitle() {
        if (!authorized) {
            return app.authStateKnown ? "텔레그램으로 로그인" : "연결 중"
        }
        if (screen == "chat") {
            return "TDLib"
        }
        if (screen == "main" && activeTab == 2) {
            return app.statusText
        }
        return "BlackBerry 10 네이티브"
    }

    onCreationCompleted: {
        localStatus = ""
    }

    onAuthorizedChanged: {
        if (authorized) {
            setScreen("main")
            app.refreshChats()
            maybeShowContactPrompt()
        }
    }

    onActiveTabChanged: {
        if (activeTab == 1 || activeTab == 2) {
            focusedTopTab = activeTab
        }
        if (authorized && activeTab == 2 && !inChat) {
            app.refreshChats()
        }
    }

    onMessageCountMirrorChanged: {
        scrollMessagesToBottom()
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
                } else if (inChat) {
                    openChatActionMenu()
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
                } else {
                    app.setContactSyncPreference("deny")
                }
                localStatus = ""
            }
        },
        Sheet {
            id: imageViewerSheet

            onClosed: {
                page.imageViewerSource = ""
                page.imageViewerZoom = 1.0
                page.imageViewerPinchBaseZoom = 1.0
            }

            content: Page {
                actionBarVisibility: ChromeVisibility.Hidden

                Container {
                    background: Color.Black
                    horizontalAlignment: HorizontalAlignment.Fill
                    verticalAlignment: VerticalAlignment.Fill
                    layout: DockLayout {
                    }

                    ScrollView {
                        horizontalAlignment: HorizontalAlignment.Fill
                        verticalAlignment: VerticalAlignment.Fill
                        scrollViewProperties {
                            scrollMode: ScrollMode.Both
                        }

                        Container {
                            preferredWidth: page.imageViewerSize()
                            preferredHeight: page.imageViewerSize()
                            minWidth: 720
                            minHeight: 720
                            layout: DockLayout {
                            }
                            gestureHandlers: [
                                PinchHandler {
                                    onPinchStarted: {
                                        page.imageViewerPinchBaseZoom = page.imageViewerZoom
                                    }
                                    onPinchUpdated: {
                                        page.setImageViewerZoom(page.imageViewerPinchBaseZoom * event.pinchRatio)
                                    }
                                }
                            ]

                            ImageView {
                                imageSource: page.imageViewerSource
                                horizontalAlignment: HorizontalAlignment.Fill
                                verticalAlignment: VerticalAlignment.Fill
                                scalingMethod: ScalingMethod.AspectFit
                            }
                        }
                    }

                    Container {
                        background: Color.create("#111111")
                        horizontalAlignment: HorizontalAlignment.Fill
                        verticalAlignment: VerticalAlignment.Top
                        leftPadding: 10
                        rightPadding: 10
                        topPadding: 10
                        bottomPadding: 10
                        layout: StackLayout {
                            orientation: LayoutOrientation.LeftToRight
                        }

                        Container {
                            layoutProperties: StackLayoutProperties {
                                spaceQuota: 1
                            }
                        }

                        ImageButton {
                            preferredWidth: 54
                            preferredHeight: 54
                            defaultImageSource: "asset:///icons/close.png"
                            pressedImageSource: "asset:///icons/close.png"
                            onClicked: {
                                page.closeImageViewer()
                            }
                        }
                    }
                }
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
                    page.localStatus = app.copyMediaFileTo(sourcePath, selectedFiles[0])
                }
                page.pendingMediaSaveSource = ""
                page.pendingMediaSaveLocalPath = ""
            }

            onCanceled: {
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
            visible: authorized && screen != "main"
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

                Label {
                    text: headerTitle()
                    textStyle.color: Color.White
                    textStyle.base: pretendardTextStyle.style
                    textStyle.fontWeight: FontWeight.Normal
                    textStyle.fontSize: FontSize.Medium
                    multiline: false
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
                visible: authorized
                preferredWidth: 52
                preferredHeight: 52
                defaultImageSource: "asset:///icons/more.png"
                pressedImageSource: "asset:///icons/more.png"
                verticalAlignment: VerticalAlignment.Center
                onClicked: {
                    if (inChat) {
                        openChatActionMenu()
                    } else {
                        setScreen("settings")
                    }
                }
            }
        }

        Container {
            id: authCheckingPane
            visible: !authorized && !app.authStateKnown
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
            visible: !authorized && app.authStateKnown && authScreen == "welcome"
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
            visible: !authorized && app.authStateKnown && authScreen == "phone"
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
            visible: !authorized && app.authStateKnown && authScreen == "country"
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
            visible: !authorized && app.authStateKnown && authScreen == "code"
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
            visible: authorized && screen == "main"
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
                        focusPolicy: FocusPolicy.KeyAndTouch
                        navigation.focusPolicy: NavigationFocusPolicy.Focusable
                        background: tabFocused ? Color.create("#2c2c2c") : Color.Transparent
                        layout: DockLayout {
                        }
                        onFocusedChanged: {
                            tabFocused = focused
                            if (focused) {
                                focusedTopTab = 2
                                page.clearChatFocus()
                            }
                        }
                        onTouch: {
                            if (event.touchType == TouchType.Up) {
                                page.activateTopTab(2)
                            }
                        }

                        Label {
                            text: "대화"
                            horizontalAlignment: HorizontalAlignment.Center
                            verticalAlignment: VerticalAlignment.Center
                            textStyle.color: (activeTab == 2 || focusedTopTab == 2) ? Color.White : Color.create("#9b9b9b")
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
                    function focusIndexPath(indexPath) {
                        page.focusChatInList(indexPath, chatList, dataModel)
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
                                focusPolicy: FocusPolicy.KeyAndTouch
                                navigation.focusPolicy: NavigationFocusPolicy.Focusable

                                property bool rowFocused: itemRoot.focused
                                        || itemRoot.ListItem.active
                                        || itemRoot.ListItem.selected
                                        || ListItemData.chatId == itemRoot.ListItem.view.focusedChatId
                                property bool rowVisible: itemRoot.ListItem.view.folder == 0
                                        || (itemRoot.ListItem.view.folder == 1 && ListItemData.unreadText && ListItemData.unreadText.length > 0)
                                        || (itemRoot.ListItem.view.folder == 2 && ListItemData.chatType && ListItemData.chatType.indexOf("group") >= 0)
                                        || (itemRoot.ListItem.view.folder == 3 && false)

                                visible: rowVisible
                                preferredHeight: rowVisible ? 112 : 0
                                onFocusedChanged: {
                                    if (focused && rowVisible) {
                                        itemRoot.ListItem.view.focusIndexPath(itemRoot.ListItem.indexPath)
                                    }
                                }

                                Container {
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
                                            preferredHeight: 86
                                            leftMargin: 12
                                            verticalAlignment: VerticalAlignment.Center
                                            clipContentToBounds: true
                                            layout: DockLayout {
                                            }

                                            ImageView {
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

                                                ImageView {
                                                    visible: ListItemData.muted
                                                    imageSource: "asset:///icons/mute.png"
                                                    preferredWidth: 42
                                                    preferredHeight: 42
                                                    verticalAlignment: VerticalAlignment.Center
                                                    scalingMethod: ScalingMethod.AspectFit
                                                }
                                            }

                                            Label {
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

                Label {
                    text: "연락처"
                    textStyle.fontSize: FontSize.Large
                    textStyle.fontWeight: FontWeight.Normal
                    textStyle.color: Color.White
                    textStyle.base: pretendardTextStyle.style
                }

                Button {
                    text: "주변 사람 찾기"
                    horizontalAlignment: HorizontalAlignment.Fill
                }

                Button {
                    text: "친구 초대"
                    horizontalAlignment: HorizontalAlignment.Fill
                }

                Label {
                    text: "연락처가 없습니다."
                    multiline: true
                    textStyle.fontSize: FontSize.XSmall
                    textStyle.color: Color.create("#898989")
                    textStyle.base: pretendardTextStyle.style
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
                id: composeFab
                visible: activeTab == 2 && !showMainMenu
                horizontalAlignment: HorizontalAlignment.Right
                verticalAlignment: VerticalAlignment.Bottom
                rightPadding: 18
                bottomPadding: 22

                ImageButton {
                    preferredWidth: 84
                    preferredHeight: 84
                    defaultImageSource: "asset:///icons/compose.png"
                    pressedImageSource: "asset:///icons/compose.png"
                    onClicked: {
                        openComposeMenu()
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

                        ImageView {
                            preferredWidth: 50
                            preferredHeight: 50
                            imageSource: "asset:///icons/user.png"
                            verticalAlignment: VerticalAlignment.Center
                        }

                        Container {
                            leftMargin: 14
                            verticalAlignment: VerticalAlignment.Center
                            layoutProperties: StackLayoutProperties {
                                spaceQuota: 1
                            }

                            Label {
                                text: "텔레그램 X BB10"
                                textStyle.color: Color.White
                                textStyle.base: pretendardTextStyle.style
                                textStyle.fontWeight: FontWeight.Normal
                                textStyle.fontSize: FontSize.Small
                            }

                            Label {
                                text: "TDLib 세션"
                                textStyle.color: Color.create("#9a9a9a")
                                textStyle.base: pretendardTextStyle.style
                                textStyle.fontSize: FontSize.XXSmall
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

                TextField {
                    id: searchField
                    hintText: "검색"
                    text: page.searchQuery
                    clearButtonVisible: true
                    textFormat: TextFormat.Plain
                    horizontalAlignment: HorizontalAlignment.Fill
                    onTextChanged: {
                        page.searchQuery = text
                    }
                }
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
            id: chatPane
            visible: authorized && screen == "chat"
            horizontalAlignment: HorizontalAlignment.Fill
            verticalAlignment: VerticalAlignment.Fill
            layoutProperties: StackLayoutProperties {
                spaceQuota: 1
            }
            layout: DockLayout {
            }

            Container {
                id: chatContent
                horizontalAlignment: HorizontalAlignment.Fill
                verticalAlignment: VerticalAlignment.Fill
                layout: StackLayout {
                }

            ListView {
                id: messageList
                dataModel: messageModel
                stickToEdgePolicy: ListViewStickToEdgePolicy.End
                horizontalAlignment: HorizontalAlignment.Fill
                verticalAlignment: VerticalAlignment.Fill
                layoutProperties: StackLayoutProperties {
                    spaceQuota: 1
                }

                onCreationCompleted: {
                    page.scrollMessagesToBottom()
                }

                onTriggered: {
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

                            Container {
                                background: Color.create("#050505")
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
                                    background: ListItemData.outgoing ? Color.create("#2f6dff") : Color.create("#101010")
                                    leftPadding: 16
                                    rightPadding: 16
                                    topPadding: 10
                                    bottomPadding: 9
                                    horizontalAlignment: ListItemData.outgoing ? HorizontalAlignment.Right : HorizontalAlignment.Left
                                    verticalAlignment: VerticalAlignment.Center
                                    maxWidth: page.messageBubbleMaxWidth(ListItemData.outgoing)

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
                                            background: ListItemData.outgoing ? Color.create("#2459d6") : Color.create("#241a22")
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
                                            visible: ListItemData.mediaType == "photo"
                                            topMargin: 4
                                            bottomMargin: ListItemData.text && ListItemData.text.length > 0 ? 8 : 2
                                            horizontalAlignment: HorizontalAlignment.Fill
                                            minHeight: 180
                                            preferredHeight: 300
                                            layout: DockLayout {
                                            }

                                            ImageView {
                                                visible: ListItemData.mediaSource && ListItemData.mediaSource.length > 0
                                                imageSource: ListItemData.mediaSource
                                                horizontalAlignment: HorizontalAlignment.Fill
                                                verticalAlignment: VerticalAlignment.Fill
                                                scalingMethod: ScalingMethod.AspectFit
                                            }

                                            Container {
                                                visible: !(ListItemData.mediaSource && ListItemData.mediaSource.length > 0)
                                                background: Color.create(ListItemData.outgoing ? "#255bd3" : "#1c1c1c")
                                                horizontalAlignment: HorizontalAlignment.Fill
                                                verticalAlignment: VerticalAlignment.Fill
                                                layout: DockLayout {
                                                }

                                                Label {
                                                    text: "사진"
                                                    horizontalAlignment: HorizontalAlignment.Center
                                                    verticalAlignment: VerticalAlignment.Center
                                                    textStyle.color: Color.create("#a8a8a8")
                                                    textStyle.base: pretendardTextStyle.style
                                                    textStyle.fontSize: FontSize.Small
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
                                                background: Color.create("#3e8bff")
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
                                                    textStyle.color: Color.create("#3e8bff")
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
                                            text: ListItemData.text
                                            multiline: true
                                            textStyle.color: Color.White
                                            textStyle.base: pretendardTextStyle.style
                                            textStyle.fontSize: FontSize.Small
                                        }

                                        Label {
                                            text: ListItemData.dateText
                                            horizontalAlignment: HorizontalAlignment.Right
                                            textStyle.color: ListItemData.outgoing ? Color.create("#d9e6ff") : Color.create("#8f8f8f")
                                            textStyle.base: pretendardTextStyle.style
                                            textStyle.fontSize: FontSize.XXSmall
                                        }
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
                            localStatus = "이모지 선택은 준비 중입니다."
                        }
                    }

                    ImageButton {
                        preferredWidth: 50
                        preferredHeight: 50
                        defaultImageSource: "asset:///icons/file.png"
                        pressedImageSource: "asset:///icons/file.png"
                        verticalAlignment: VerticalAlignment.Center
                        onClicked: {
                            localStatus = "첨부 기능은 준비 중입니다."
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
                                    page.sendCurrentMessage()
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

        }

        Container {
            visible: authorized && (screen == "settings" || screen == "profile" || screen == "saved")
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
                            preferredWidth: 96
                            preferredHeight: 96
                            background: Color.create("#2a2a2a")

                            Label {
                                text: currentChatTitle.length > 0 ? currentChatTitle.charAt(0).toUpperCase() : "T"
                                horizontalAlignment: HorizontalAlignment.Center
                                verticalAlignment: VerticalAlignment.Center
                                textStyle.color: Color.White
                                textStyle.base: pretendardTextStyle.style
                                textStyle.fontSize: FontSize.XLarge
                                textStyle.fontWeight: FontWeight.Normal
                            }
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

                        Button {
                            text: "대화방 검색"
                            horizontalAlignment: HorizontalAlignment.Fill
                            topMargin: 18
                            onClicked: {
                                setScreen("search")
                            }
                        }

                        Button {
                            text: "알림 끄기"
                            horizontalAlignment: HorizontalAlignment.Fill
                            onClicked: {
                                localStatus = app.runCurrentChatAction("mute")
                            }
                        }

                        Button {
                            text: "공유 미디어"
                            horizontalAlignment: HorizontalAlignment.Fill
                            onClicked: {
                                localStatus = app.runCurrentChatAction("info")
                            }
                        }

                        Button {
                            text: "대화 기록 지우기"
                            horizontalAlignment: HorizontalAlignment.Fill
                            onClicked: {
                                localStatus = app.runCurrentChatAction("clear")
                            }
                        }

                        Button {
                            text: "대화방 나가기"
                            horizontalAlignment: HorizontalAlignment.Fill
                            onClicked: {
                                localStatus = app.runCurrentChatAction("leave")
                                closeChat()
                            }
                        }

                        Button {
                            text: "대화방 삭제"
                            horizontalAlignment: HorizontalAlignment.Fill
                            onClicked: {
                                localStatus = app.runCurrentChatAction("delete")
                                closeChat()
                            }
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
                                preferredHeight: 58
                                background: Color.create("#3a3a3a")
                                verticalAlignment: VerticalAlignment.Center

                                Label {
                                    text: "T"
                                    horizontalAlignment: HorizontalAlignment.Center
                                    verticalAlignment: VerticalAlignment.Center
                                    textStyle.color: Color.White
                                    textStyle.base: pretendardTextStyle.style
                                    textStyle.fontWeight: FontWeight.Normal
                                    textStyle.fontSize: FontSize.Medium
                                }
                            }

                            Container {
                                leftMargin: 14
                                verticalAlignment: VerticalAlignment.Center
                                layoutProperties: StackLayoutProperties {
                                    spaceQuota: 1
                                }

                                Label {
                                    text: "텔레그램 X BB10"
                                    textStyle.color: Color.White
                                    textStyle.base: pretendardTextStyle.style
                                    textStyle.fontWeight: FontWeight.Normal
                                    textStyle.fontSize: FontSize.Small
                                }

                                Label {
                                    text: app.statusText
                                    textStyle.color: Color.create("#9a9a9a")
                                    textStyle.base: pretendardTextStyle.style
                                    textStyle.fontSize: FontSize.XXSmall
                                    multiline: false
                                }
                            }
                        }

                        Button {
                            text: "프로필 편집"
                            horizontalAlignment: HorizontalAlignment.Fill
                            onClicked: {
                                localStatus = "프로필 편집은 준비 중입니다."
                            }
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

                        Button {
                            text: (notificationModeMirror == "private_vps_push" ? "✓ " : "") + "개인 VPS 푸시"
                            horizontalAlignment: HorizontalAlignment.Fill
                            onClicked: {
                                selectNotificationMode("private_vps_push")
                            }
                        }

                        Button {
                            text: (notificationModeMirror == "tbbx_local" ? "✓ " : "") + "로컬 알림"
                            horizontalAlignment: HorizontalAlignment.Fill
                            onClicked: {
                                selectNotificationMode("tbbx_local")
                            }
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
                            checked: true
                        }

                        CheckBox {
                            text: "Enter로 보내기"
                            checked: true
                        }

                        Button {
                            text: "개인정보 및 보안"
                            horizontalAlignment: HorizontalAlignment.Fill
                            onClicked: {
                                localStatus = "개인정보 및 보안 설정은 준비 중입니다."
                            }
                        }

                        Button {
                            text: "데이터 및 저장공간"
                            horizontalAlignment: HorizontalAlignment.Fill
                            onClicked: {
                                localStatus = "데이터 및 저장공간 설정은 준비 중입니다."
                            }
                        }

                        Button {
                            text: "로그아웃"
                            horizontalAlignment: HorizontalAlignment.Fill
                            onClicked: {
                                logoutSession()
                            }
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
                            text: "저장한 메시지가 없습니다."
                            multiline: true
                            textStyle.color: Color.create("#898989")
                            textStyle.base: pretendardTextStyle.style
                            textStyle.fontSize: FontSize.Small
                        }
                    }
                }
            }
        }

        Container {
            visible: page.localStatus.length > 0
            background: Color.create("#050505")
            leftPadding: 16
            rightPadding: 16
            topPadding: 8
            bottomPadding: 8
            horizontalAlignment: HorizontalAlignment.Fill

            Label {
                id: statusLabel
                multiline: true
                text: page.localStatus.length > 0 ? page.localStatus : app.statusText
                textStyle.color: Color.create("#9a9a9a")
                textStyle.base: pretendardTextStyle.style
                textStyle.fontSize: FontSize.XXSmall
            }
        }
    }
}
