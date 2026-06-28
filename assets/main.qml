/*
 * Copyright (c) 2011-2015 BlackBerry Limited.
 *
 * Licensed under the Apache License, Version 2.0
 */

import bb.cascades 1.4
import bb.system 1.2

Page {
    id: page

    property bool manualAuthorized: false
    property bool authorized: app.authorized || manualAuthorized
    property string screen: "main"
    property bool inChat: screen == "chat"
    property string previousScreen: "main"
    property int activeTab: 2
    property int chatFolder: 0
    property bool showMenu: false
    property string currentChatId: ""
    property string currentChatTitle: ""
    property string focusedChatId: ""
    property string localStatus: ""
    property string searchQuery: ""
    property string authScreen: "welcome"
    property string selectedCountryName: "South Korea"
    property string selectedCountryCode: "82"
    property string countrySearchQuery: ""
    property bool authBusy: false
    property bool contactPromptShown: false
    property int focusedTopTab: 2
    property string codeDeliveryText: "다른 기기의 텔레그램 앱으로 코드를 보냈습니다."
    property string smsCodeRequestResultMirror: app.smsCodeRequestResult
    property int messageCountMirror: app.messageCount
    property string notificationModeMirror: app.notificationMode()
    property string privatePushVpsUrlMirror: app.privatePushVpsUrl()
    property string privatePushDeviceIdMirror: app.privatePushDeviceId()
    property string privatePushDeviceSecretMaskedMirror: app.privatePushDeviceSecretMasked()
    property string privatePushSimplePushEndpointMirror: app.privatePushSimplePushEndpoint()
    property string privatePushWakeWebSocketUrlMirror: app.privatePushWakeWebSocketUrl()
    property string privatePushPairingStatusMirror: app.privatePushPairingStatus()
    property int privatePushHeartbeatMirror: app.privatePushHeartbeatSeconds()
    property string simplePushRegistrationStatusMirror: app.simplePushRegistrationStatus()
    property string wakeConnectionStateMirror: app.wakeConnectionState()
    property string wakeLastAckMirror: app.wakeLastAck()
    property string wakeLastErrorMirror: app.wakeLastError()
    property int wakeReconnectBackoffMirror: app.wakeReconnectBackoffSeconds()
    property string lastWakeTimeMirror: app.lastWakeTime()
    property string lastTelegramSyncTimeMirror: app.lastTelegramSyncTime()
    property string lastNotificationErrorMirror: app.lastNotificationError()
    property int notificationDedupWindowDaysMirror: app.notificationDedupWindowDays()
    property int notificationDedupMaxEntriesMirror: app.notificationDedupMaxEntries()

    function setScreen(nextScreen) {
        if (screen != nextScreen) {
            previousScreen = screen
        }
        showMenu = false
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
        privatePushVpsUrlMirror = app.privatePushVpsUrl()
        privatePushDeviceIdMirror = app.privatePushDeviceId()
        privatePushDeviceSecretMaskedMirror = app.privatePushDeviceSecretMasked()
        privatePushSimplePushEndpointMirror = app.privatePushSimplePushEndpoint()
        privatePushWakeWebSocketUrlMirror = app.privatePushWakeWebSocketUrl()
        privatePushPairingStatusMirror = app.privatePushPairingStatus()
        privatePushHeartbeatMirror = app.privatePushHeartbeatSeconds()
        simplePushRegistrationStatusMirror = app.simplePushRegistrationStatus()
        wakeConnectionStateMirror = app.wakeConnectionState()
        wakeLastAckMirror = app.wakeLastAck()
        wakeLastErrorMirror = app.wakeLastError()
        wakeReconnectBackoffMirror = app.wakeReconnectBackoffSeconds()
        lastWakeTimeMirror = app.lastWakeTime()
        lastTelegramSyncTimeMirror = app.lastTelegramSyncTime()
        lastNotificationErrorMirror = app.lastNotificationError()
        notificationDedupWindowDaysMirror = app.notificationDedupWindowDays()
        notificationDedupMaxEntriesMirror = app.notificationDedupMaxEntries()
    }

    function invalidResult(value) {
        return value.indexOf("Invalid") == 0
    }

    function parseSettingInteger(value, fallbackValue) {
        var parsed = parseInt(value, 10)
        if (isNaN(parsed)) {
            return fallbackValue
        }
        return parsed
    }

    function selectNotificationMode(mode) {
        localStatus = app.setNotificationMode(mode)
        reloadNotificationSettings()
    }

    function testLocalNotification() {
        localStatus = app.sendTestLocalNotification()
        reloadNotificationSettings()
    }

    function registerSimplePushEndpoint() {
        var baseUrl = notificationVpsUrlField.text.replace(/\/+$/, "")
        var deviceId = notificationDeviceIdField.text
        var endpoint = baseUrl + "/simple-push/" + encodeURIComponent(deviceId)
        localStatus = app.registerSimplePushEndpoint(endpoint)
        reloadNotificationSettings()
    }

    function startWakeChannel() {
        localStatus = app.startWakeChannel()
        reloadNotificationSettings()
    }

    function stopWakeChannel() {
        localStatus = app.stopWakeChannel()
        reloadNotificationSettings()
    }

    function simulateTelegramWake() {
        localStatus = app.simulateTelegramWake(notificationMockWakeField.text)
        reloadNotificationSettings()
    }

    function pairPrivatePushMock() {
        localStatus = app.pairPrivatePushWithMockResponse(notificationVpsUrlField.text,
                notificationPairingCodeField.text,
                notificationMockPairingResponseField.text)
        reloadNotificationSettings()
    }

    function clearPrivatePushPairing() {
        localStatus = app.clearPrivatePushPairing()
        reloadNotificationSettings()
        notificationPairingCodeField.text = ""
    }

    function saveNotificationSettings() {
        var result = app.setPrivatePushVpsUrl(notificationVpsUrlField.text)
        if (invalidResult(result)) {
            localStatus = result
            reloadNotificationSettings()
            return
        }

        result = app.setPrivatePushDeviceId(notificationDeviceIdField.text)
        if (invalidResult(result)) {
            localStatus = result
            reloadNotificationSettings()
            return
        }

        result = app.setPrivatePushHeartbeatSeconds(parseSettingInteger(notificationHeartbeatField.text, privatePushHeartbeatMirror))
        if (invalidResult(result)) {
            localStatus = result
            reloadNotificationSettings()
            return
        }

        result = app.setNotificationDedupWindowDays(parseSettingInteger(notificationDedupDaysField.text, notificationDedupWindowDaysMirror))
        if (invalidResult(result)) {
            localStatus = result
            reloadNotificationSettings()
            return
        }

        result = app.setNotificationDedupMaxEntries(parseSettingInteger(notificationDedupMaxField.text, notificationDedupMaxEntriesMirror))
        localStatus = result
        reloadNotificationSettings()
    }

    function showMain() {
        manualAuthorized = true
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
            messageField.text = ""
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
        } else if (showMenu) {
            showMenu = false
        } else if (inChat) {
            closeChat()
        } else if (screen != "main") {
            showMenu = false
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

    function runTgbbCallerTest() {
        localStatus = app.runTgbbCaller()
    }

    function runBackendVersionDiagnostic() {
        localStatus = app.runBackendVersionDiagnostic()
        reloadNotificationSettings()
    }

    function handlePhoneCodeResult(result) {
        authBusy = false
        if (result.indexOf("ALREADY_AUTHORIZED") >= 0) {
            showMain()
        } else if (result.indexOf("CODE_REQUESTED") >= 0
                || result.indexOf("SMS_CODE_REQUESTED") >= 0
                || result.indexOf("PHONE_SENT_NO_CODE_SIGNAL") >= 0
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
            localStatus = "Telegram API 설정을 확인해 주세요."
        } else if (result.indexOf("FAIL_PACKAGE") >= 0 || result.indexOf("FAIL_BACKEND") >= 0) {
            localStatus = "Telegram 백엔드를 시작하지 못했습니다."
        } else if (result.indexOf("FAIL_TDLIB_DB_LOCKED") >= 0) {
            localStatus = "Telegram 백엔드가 정리 중입니다. 잠시 후 다시 눌러 주세요."
        } else if (result.indexOf("FAIL_RESEND_UNAVAILABLE") >= 0) {
            localStatus = "아직 다시 받을 수 없습니다. 조금 기다린 뒤 다시 눌러 주세요."
        } else if (result.indexOf("FAIL_TD_ERROR") >= 0) {
            localStatus = "Telegram 서버가 인증 코드 요청을 거절했습니다. 잠시 후 다시 시도해 주세요."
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
            localStatus = "Telegram 백엔드가 정리 중입니다. 잠시 후 다시 눌러 주세요."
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
        if (localStatus.indexOf("Sending") >= 0) {
            messageField.text = ""
            scrollMessagesToBottom()
        }
    }

    function scrollMessagesToBottom() {
        if (inChat) {
            messageList.scrollToPosition(ScrollPosition.End, ScrollAnimation.None)
        }
    }

    function wrapMessageSelection(prefix, suffix) {
        if (!inChat) {
            return
        }
        var start = messageField.editor.selectionStart
        var selected = messageField.editor.selectedText
        if (selected && selected.length > 0) {
            messageField.editor.insertPlainText(prefix + selected + suffix)
            messageField.editor.setSelection(start + prefix.length, start + prefix.length + selected.length)
        } else {
            messageField.editor.insertPlainText(prefix + suffix)
            messageField.editor.setSelection(start + prefix.length, start + prefix.length)
        }
    }

    function logoutSession() {
        var result = app.logout()
        manualAuthorized = false
        authScreen = "welcome"
        showMenu = false
        currentChatId = ""
        currentChatTitle = ""
        focusedChatId = ""
        searchQuery = ""
        activeTab = 2
        chatFolder = 0
        previousScreen = "main"
        screen = "main"
        localStatus = result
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
            showMenu = false
            screen = "chat"
            localStatus = ""
            app.openChat(row.chatId, row.title)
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
            return "Settings"
        }
        if (screen == "profile") {
            return "Profile"
        }
        if (screen == "search") {
            return "Search"
        }
        if (screen == "newchat") {
            return "New Message"
        }
        return "Telegram X"
    }

    function headerSubtitle() {
        if (!authorized) {
            return app.authStateKnown ? "Sign in with Telegram" : "Connecting"
        }
        if (screen == "chat") {
            return "TDLib"
        }
        if (screen == "main" && activeTab == 2) {
            return app.statusText
        }
        return "BlackBerry 10 native"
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
        }
    ]

    attachedObjects: [
        SystemDialog {
            id: contactSyncDialog
            title: "연락처를 찾습니다"
            body: "친구들, 가족과 연락하는 데 도움을 받으려면, Telegram X BB10의 연락처 접근을 허용해 주세요."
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
        }
    ]

    Container {
        background: Color.create("#071014")
        horizontalAlignment: HorizontalAlignment.Fill
        verticalAlignment: VerticalAlignment.Fill
        layout: StackLayout {
        }

        Container {
            id: header
            visible: authorized && screen != "main"
            background: Color.create("#0a1a20")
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
                        showMenu = !showMenu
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
                    textStyle.fontWeight: FontWeight.Bold
                    textStyle.fontSize: FontSize.Medium
                    multiline: false
                }

                Label {
                    text: headerSubtitle()
                    visible: !inChat
                    textStyle.color: Color.create("#7fb6c6")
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
                visible: authorized && inChat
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
                        setScreen("profile")
                    } else {
                        setScreen("settings")
                    }
                }
            }
        }

        Container {
            id: drawer
            visible: authorized && showMenu && !inChat
            background: Color.create("#0f2229")
            horizontalAlignment: HorizontalAlignment.Fill
            leftPadding: 18
            rightPadding: 18
            topPadding: 16
            bottomPadding: 16
            layout: StackLayout {
            }

            Container {
                layout: StackLayout {
                    orientation: LayoutOrientation.LeftToRight
                }

                ImageView {
                    preferredWidth: 56
                    preferredHeight: 56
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
                        text: "Telegram X BB10"
                        textStyle.color: Color.White
                        textStyle.fontWeight: FontWeight.Bold
                        textStyle.fontSize: FontSize.Small
                    }

                    Label {
                        text: "TDLib session"
                        textStyle.color: Color.create("#7fb6c6")
                        textStyle.fontSize: FontSize.XXSmall
                    }
                }
            }

            Container {
                topMargin: 14
                layout: StackLayout {
                    orientation: LayoutOrientation.LeftToRight
                }

                Button {
                    text: "Chats"
                    layoutProperties: StackLayoutProperties {
                        spaceQuota: 1
                    }
                    onClicked: {
                        setScreen("main")
                    }
                }

                Button {
                    text: "Saved"
                    layoutProperties: StackLayoutProperties {
                        spaceQuota: 1
                    }
                    onClicked: {
                        setScreen("saved")
                    }
                }

                Button {
                    text: "Settings"
                    layoutProperties: StackLayoutProperties {
                        spaceQuota: 1
                    }
                    onClicked: {
                        setScreen("settings")
                    }
                }
            }
        }

        Container {
            id: authCheckingPane
            visible: !authorized && !app.authStateKnown
            background: Color.create("#182632")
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
        }

        Container {
            id: welcomePane
            visible: !authorized && app.authStateKnown && authScreen == "welcome"
            background: Color.create("#182632")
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
                    textStyle.fontSize: FontSize.Large
                    textStyle.fontWeight: FontWeight.Bold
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

                Button {
                    text: "tgbb_caller 테스트"
                    topMargin: 18
                    horizontalAlignment: HorizontalAlignment.Fill
                    onClicked: {
                        runTgbbCallerTest()
                    }
                }
            }
        }

        Container {
            id: phonePane
            visible: !authorized && app.authStateKnown && authScreen == "phone"
            background: Color.create("#182632")
            horizontalAlignment: HorizontalAlignment.Fill
            verticalAlignment: VerticalAlignment.Fill
            layoutProperties: StackLayoutProperties {
                spaceQuota: 1
            }
            layout: StackLayout {
            }

            Container {
                background: Color.create("#202f3b")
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
                    textStyle.fontSize: FontSize.Large
                    textStyle.fontWeight: FontWeight.Bold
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
                    textStyle.color: Color.create("#7d8b96")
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
                    background: Color.create("#0f2029")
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
                            textStyle.fontSize: FontSize.Medium
                        }

                        Container {
                            preferredHeight: 2
                            horizontalAlignment: HorizontalAlignment.Fill
                            topMargin: 16
                            background: Color.create("#0f2029")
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
                            background: Color.create("#63c8f2")
                        }
                    }
                }

                Label {
                    text: "회원님의 새 번호로 인증 코드가 담긴 SMS를 보내드립니다."
                    topMargin: 32
                    multiline: true
                    textStyle.color: Color.create("#7d8b96")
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
            background: Color.create("#182632")
            horizontalAlignment: HorizontalAlignment.Fill
            verticalAlignment: VerticalAlignment.Fill
            layoutProperties: StackLayoutProperties {
                spaceQuota: 1
            }
            layout: StackLayout {
            }

            Container {
                background: Color.create("#202f3b")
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
                    textStyle.fontSize: FontSize.Large
                    textStyle.fontWeight: FontWeight.Bold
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
                        textStyle.color: Color.create("#7d8b96")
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
                        background: Color.create("#63c8f2")
                    }

                    Button {
                        text: "Afghanistan    +93"
                        visible: countryFilterMatches("Afghanistan", "93", "afghan")
                        horizontalAlignment: HorizontalAlignment.Fill
                        topMargin: 18
                        onClicked: {
                            chooseCountry("Afghanistan", "93")
                        }
                    }

                    Button {
                        text: "Albania    +355"
                        visible: countryFilterMatches("Albania", "355", "")
                        horizontalAlignment: HorizontalAlignment.Fill
                        onClicked: {
                            chooseCountry("Albania", "355")
                        }
                    }

                    Button {
                        text: "Algeria    +21"
                        visible: countryFilterMatches("Algeria", "21", "")
                        horizontalAlignment: HorizontalAlignment.Fill
                        onClicked: {
                            chooseCountry("Algeria", "21")
                        }
                    }

                    Button {
                        text: "Algeria    +213"
                        visible: countryFilterMatches("Algeria", "213", "")
                        horizontalAlignment: HorizontalAlignment.Fill
                        onClicked: {
                            chooseCountry("Algeria", "213")
                        }
                    }

                    Button {
                        text: "American Samoa    +1684"
                        visible: countryFilterMatches("American Samoa", "1684", "america samoa")
                        horizontalAlignment: HorizontalAlignment.Fill
                        onClicked: {
                            chooseCountry("American Samoa", "1684")
                        }
                    }

                    Button {
                        text: "South Korea    +82"
                        visible: countryFilterMatches("South Korea", "82", "korea republic of korea korean")
                        horizontalAlignment: HorizontalAlignment.Fill
                        onClicked: {
                            chooseCountry("South Korea", "82")
                        }
                    }

                    Container {
                        visible: false
                        preferredHeight: 96
                        horizontalAlignment: HorizontalAlignment.Fill
                        focusPolicy: FocusPolicy.KeyAndTouch
                        background: focused ? Color.create("#263b48") : Color.create("#182632")
                        topMargin: 18
                        gestureHandlers: [
                            TapHandler {
                                onTapped: {
                                    chooseCountry("Afghanistan", "93")
                                }
                            }
                        ]
                        shortcuts: [
                            Shortcut {
                                key: "Enter"
                                onTriggered: {
                                    chooseCountry("Afghanistan", "93")
                                }
                            }
                        ]
                        layout: StackLayout {
                            orientation: LayoutOrientation.LeftToRight
                        }

                        Label {
                            text: "Afghanistan"
                            verticalAlignment: VerticalAlignment.Center
                            layoutProperties: StackLayoutProperties {
                                spaceQuota: 1
                            }
                            textStyle.color: Color.White
                            textStyle.fontSize: FontSize.Medium
                        }

                        Label {
                            text: "+93"
                            verticalAlignment: VerticalAlignment.Center
                            textStyle.color: Color.create("#8c9aa5")
                            textStyle.fontSize: FontSize.Medium
                        }
                    }

                    Container {
                        preferredHeight: 1
                        horizontalAlignment: HorizontalAlignment.Fill
                        background: Color.create("#0f2029")
                    }

                    Container {
                        visible: false
                        preferredHeight: 96
                        horizontalAlignment: HorizontalAlignment.Fill
                        focusPolicy: FocusPolicy.KeyAndTouch
                        background: focused ? Color.create("#263b48") : Color.create("#182632")
                        gestureHandlers: [
                            TapHandler {
                                onTapped: {
                                    chooseCountry("Albania", "355")
                                }
                            }
                        ]
                        shortcuts: [
                            Shortcut {
                                key: "Enter"
                                onTriggered: {
                                    chooseCountry("Albania", "355")
                                }
                            }
                        ]
                        layout: StackLayout {
                            orientation: LayoutOrientation.LeftToRight
                        }

                        Label {
                            text: "Albania"
                            verticalAlignment: VerticalAlignment.Center
                            layoutProperties: StackLayoutProperties {
                                spaceQuota: 1
                            }
                            textStyle.color: Color.White
                            textStyle.fontSize: FontSize.Medium
                        }

                        Label {
                            text: "+355"
                            verticalAlignment: VerticalAlignment.Center
                            textStyle.color: Color.create("#8c9aa5")
                            textStyle.fontSize: FontSize.Medium
                        }
                    }

                    Container {
                        preferredHeight: 1
                        horizontalAlignment: HorizontalAlignment.Fill
                        background: Color.create("#0f2029")
                    }

                    Container {
                        visible: false
                        preferredHeight: 96
                        horizontalAlignment: HorizontalAlignment.Fill
                        focusPolicy: FocusPolicy.KeyAndTouch
                        background: focused ? Color.create("#263b48") : Color.create("#182632")
                        gestureHandlers: [
                            TapHandler {
                                onTapped: {
                                    chooseCountry("Algeria", "21")
                                }
                            }
                        ]
                        shortcuts: [
                            Shortcut {
                                key: "Enter"
                                onTriggered: {
                                    chooseCountry("Algeria", "21")
                                }
                            }
                        ]
                        layout: StackLayout {
                            orientation: LayoutOrientation.LeftToRight
                        }

                        Label {
                            text: "Algeria"
                            verticalAlignment: VerticalAlignment.Center
                            layoutProperties: StackLayoutProperties {
                                spaceQuota: 1
                            }
                            textStyle.color: Color.White
                            textStyle.fontSize: FontSize.Medium
                        }

                        Label {
                            text: "+21"
                            verticalAlignment: VerticalAlignment.Center
                            textStyle.color: Color.create("#8c9aa5")
                            textStyle.fontSize: FontSize.Medium
                        }
                    }

                    Container {
                        preferredHeight: 1
                        horizontalAlignment: HorizontalAlignment.Fill
                        background: Color.create("#0f2029")
                    }

                    Container {
                        visible: false
                        preferredHeight: 96
                        horizontalAlignment: HorizontalAlignment.Fill
                        focusPolicy: FocusPolicy.KeyAndTouch
                        background: focused ? Color.create("#263b48") : Color.create("#182632")
                        gestureHandlers: [
                            TapHandler {
                                onTapped: {
                                    chooseCountry("Algeria", "213")
                                }
                            }
                        ]
                        shortcuts: [
                            Shortcut {
                                key: "Enter"
                                onTriggered: {
                                    chooseCountry("Algeria", "213")
                                }
                            }
                        ]
                        layout: StackLayout {
                            orientation: LayoutOrientation.LeftToRight
                        }

                        Label {
                            text: "Algeria"
                            verticalAlignment: VerticalAlignment.Center
                            layoutProperties: StackLayoutProperties {
                                spaceQuota: 1
                            }
                            textStyle.color: Color.White
                            textStyle.fontSize: FontSize.Medium
                        }

                        Label {
                            text: "+213"
                            verticalAlignment: VerticalAlignment.Center
                            textStyle.color: Color.create("#8c9aa5")
                            textStyle.fontSize: FontSize.Medium
                        }
                    }

                    Container {
                        preferredHeight: 1
                        horizontalAlignment: HorizontalAlignment.Fill
                        background: Color.create("#0f2029")
                    }

                    Container {
                        visible: false
                        preferredHeight: 96
                        horizontalAlignment: HorizontalAlignment.Fill
                        focusPolicy: FocusPolicy.KeyAndTouch
                        background: focused ? Color.create("#263b48") : Color.create("#182632")
                        gestureHandlers: [
                            TapHandler {
                                onTapped: {
                                    chooseCountry("American Samoa", "1684")
                                }
                            }
                        ]
                        shortcuts: [
                            Shortcut {
                                key: "Enter"
                                onTriggered: {
                                    chooseCountry("American Samoa", "1684")
                                }
                            }
                        ]
                        layout: StackLayout {
                            orientation: LayoutOrientation.LeftToRight
                        }

                        Label {
                            text: "American Samoa"
                            verticalAlignment: VerticalAlignment.Center
                            layoutProperties: StackLayoutProperties {
                                spaceQuota: 1
                            }
                            textStyle.color: Color.White
                            textStyle.fontSize: FontSize.Medium
                        }

                        Label {
                            text: "+1684"
                            verticalAlignment: VerticalAlignment.Center
                            textStyle.color: Color.create("#8c9aa5")
                            textStyle.fontSize: FontSize.Medium
                        }
                    }

                    Container {
                        preferredHeight: 1
                        horizontalAlignment: HorizontalAlignment.Fill
                        background: Color.create("#0f2029")
                    }

                    Container {
                        visible: false
                        preferredHeight: 96
                        horizontalAlignment: HorizontalAlignment.Fill
                        focusPolicy: FocusPolicy.KeyAndTouch
                        background: focused ? Color.create("#263b48") : Color.create("#182632")
                        gestureHandlers: [
                            TapHandler {
                                onTapped: {
                                    chooseCountry("South Korea", "82")
                                }
                            }
                        ]
                        shortcuts: [
                            Shortcut {
                                key: "Enter"
                                onTriggered: {
                                    chooseCountry("South Korea", "82")
                                }
                            }
                        ]
                        layout: StackLayout {
                            orientation: LayoutOrientation.LeftToRight
                        }

                        Label {
                            text: "South Korea"
                            verticalAlignment: VerticalAlignment.Center
                            layoutProperties: StackLayoutProperties {
                                spaceQuota: 1
                            }
                            textStyle.color: Color.White
                            textStyle.fontSize: FontSize.Medium
                        }

                        Label {
                            text: "+82"
                            verticalAlignment: VerticalAlignment.Center
                            textStyle.color: Color.create("#8c9aa5")
                            textStyle.fontSize: FontSize.Medium
                        }
                    }
                }
            }
        }

        Container {
            id: codePane
            visible: !authorized && app.authStateKnown && authScreen == "code"
            background: Color.create("#182632")
            horizontalAlignment: HorizontalAlignment.Fill
            verticalAlignment: VerticalAlignment.Fill
            layoutProperties: StackLayoutProperties {
                spaceQuota: 1
            }
            layout: StackLayout {
            }

            Container {
                background: Color.create("#202f3b")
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
                    textStyle.fontSize: FontSize.Large
                    textStyle.fontWeight: FontWeight.Bold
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
                    textStyle.color: Color.create("#9aa7b1")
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
                    background: Color.create("#63c8f2")
                }

                Label {
                    text: codeDeliveryText
                    topMargin: 28
                    multiline: true
                    textStyle.color: Color.create("#8b98a2")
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
            layout: StackLayout {
            }

            Container {
                id: mainTopBar
                background: Color.create("#1c2a37")
                leftPadding: 18
                rightPadding: 18
                topPadding: 10
                bottomPadding: 0
                horizontalAlignment: HorizontalAlignment.Fill
                preferredHeight: 102
                layout: StackLayout {
                    orientation: LayoutOrientation.LeftToRight
                }

                ImageButton {
                    preferredWidth: 54
                    preferredHeight: 54
                    defaultImageSource: "asset:///icons/menu.png"
                    pressedImageSource: "asset:///icons/menu.png"
                    verticalAlignment: VerticalAlignment.Center
                    onClicked: {
                        showMenu = !showMenu
                    }
                }

                Container {
                    verticalAlignment: VerticalAlignment.Fill
                    layoutProperties: StackLayoutProperties {
                        spaceQuota: 1
                    }
                    horizontalAlignment: HorizontalAlignment.Center
                    preferredWidth: 300
                    layout: StackLayout {
                        orientation: LayoutOrientation.LeftToRight
                    }

                    Container {
                        horizontalAlignment: HorizontalAlignment.Right
                        verticalAlignment: VerticalAlignment.Fill
                        preferredWidth: 150
                        focusPolicy: FocusPolicy.KeyAndTouch
                        navigation.focusPolicy: NavigationFocusPolicy.Focusable
                        background: (activeTab == 2 || focusedTopTab == 2) ? Color.create("#223543") : Color.Transparent
                        layout: StackLayout {
                        }
                        onFocusedChanged: {
                            if (focused) {
                                focusedTopTab = 2
                            }
                        }
                        onTouch: {
                            if (event.touchType == TouchType.Up) {
                                focusedTopTab = 2
                                activeTab = 2
                            }
                        }

                        Label {
                            text: "대화"
                            horizontalAlignment: HorizontalAlignment.Center
                            topMargin: 24
                            textStyle.color: (activeTab == 2 || focusedTopTab == 2) ? Color.White : Color.create("#a8b2bb")
                            textStyle.fontWeight: FontWeight.Bold
                            textStyle.fontSize: FontSize.Medium
                        }

                        Container {
                            visible: activeTab == 2 || focusedTopTab == 2
                            preferredHeight: 4
                            preferredWidth: activeTab == 2 ? 114 : 72
                            topMargin: 20
                            horizontalAlignment: HorizontalAlignment.Center
                            background: activeTab == 2 ? Color.White : Color.create("#75cae8")
                        }

                        keyListeners: [
                            KeyListener {
                                onKeyReleased: {
                                    if (event.key == 10 || event.key == 13) {
                                        focusedTopTab = 2
                                        activeTab = 2
                                    }
                                }
                            }
                        ]
                    }

                    Container {
                        horizontalAlignment: HorizontalAlignment.Left
                        verticalAlignment: VerticalAlignment.Fill
                        preferredWidth: 150
                        focusPolicy: FocusPolicy.KeyAndTouch
                        navigation.focusPolicy: NavigationFocusPolicy.Focusable
                        background: (activeTab == 1 || focusedTopTab == 1) ? Color.create("#223543") : Color.Transparent
                        layout: StackLayout {
                        }
                        onFocusedChanged: {
                            if (focused) {
                                focusedTopTab = 1
                            }
                        }
                        onTouch: {
                            if (event.touchType == TouchType.Up) {
                                focusedTopTab = 1
                                activeTab = 1
                            }
                        }

                        Label {
                            text: "전화"
                            horizontalAlignment: HorizontalAlignment.Center
                            topMargin: 24
                            textStyle.color: (activeTab == 1 || focusedTopTab == 1) ? Color.White : Color.create("#a8b2bb")
                            textStyle.fontWeight: FontWeight.Bold
                            textStyle.fontSize: FontSize.Medium
                        }

                        Container {
                            visible: activeTab == 1 || focusedTopTab == 1
                            preferredHeight: 4
                            preferredWidth: activeTab == 1 ? 114 : 72
                            topMargin: 20
                            horizontalAlignment: HorizontalAlignment.Center
                            background: activeTab == 1 ? Color.White : Color.create("#75cae8")
                        }

                        keyListeners: [
                            KeyListener {
                                onKeyReleased: {
                                    if (event.key == 10 || event.key == 13) {
                                        focusedTopTab = 1
                                        activeTab = 1
                                    }
                                }
                            }
                        ]
                    }
                }

                ImageButton {
                    preferredWidth: 54
                    preferredHeight: 54
                    defaultImageSource: "asset:///icons/search.png"
                    pressedImageSource: "asset:///icons/search.png"
                    verticalAlignment: VerticalAlignment.Center
                    onClicked: {
                        setScreen("search")
                    }
                }
            }

            Container {
                visible: activeTab == 2
                background: Color.create("#071014")
                horizontalAlignment: HorizontalAlignment.Fill
                verticalAlignment: VerticalAlignment.Fill
                layoutProperties: StackLayoutProperties {
                    spaceQuota: 1
                }
                layout: StackLayout {
                }

                Container {
                    visible: false
                    background: Color.create("#0b1d24")
                    leftPadding: 12
                    rightPadding: 12
                    topPadding: 8
                    bottomPadding: 8
                    horizontalAlignment: HorizontalAlignment.Fill
                    layout: StackLayout {
                        orientation: LayoutOrientation.LeftToRight
                    }

                    Button {
                        text: "All"
                        layoutProperties: StackLayoutProperties {
                            spaceQuota: 1
                        }
                        onClicked: {
                            chatFolder = 0
                        }
                    }

                    Button {
                        text: "Unread"
                        layoutProperties: StackLayoutProperties {
                            spaceQuota: 1
                        }
                        onClicked: {
                            chatFolder = 1
                        }
                    }

                    Button {
                        text: "Groups"
                        layoutProperties: StackLayoutProperties {
                            spaceQuota: 1
                        }
                        onClicked: {
                            chatFolder = 2
                        }
                    }

                    Button {
                        text: "Archive"
                        layoutProperties: StackLayoutProperties {
                            spaceQuota: 1
                        }
                        onClicked: {
                            chatFolder = 3
                        }
                    }
                }

                Button {
                    text: "tgbb_caller 테스트"
                    horizontalAlignment: HorizontalAlignment.Fill
                    onClicked: {
                        runTgbbCallerTest()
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
                                    background: itemRoot.rowFocused ? Color.create("#20303a") : Color.create("#17242f")
                                    horizontalAlignment: HorizontalAlignment.Fill
                                    topPadding: 0
                                    bottomPadding: 0
                                    layout: StackLayout {
                                    }

                                    Container {
                                        visible: itemRoot.rowFocused
                                        preferredHeight: 2
                                        background: Color.create("#6ec6e6")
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
                                            background: itemRoot.rowFocused ? Color.create("#6ec6e6") : Color.Transparent
                                            verticalAlignment: VerticalAlignment.Fill
                                        }

                                        Container {
                                            preferredWidth: 86
                                            preferredHeight: 86
                                            leftMargin: 12
                                            background: Color.create(ListItemData.avatarColor ? ListItemData.avatarColor : "#35a7df")
                                            verticalAlignment: VerticalAlignment.Center

                                            ImageView {
                                                visible: ListItemData.avatarSource && ListItemData.avatarSource.length > 0
                                                preferredWidth: 86
                                                preferredHeight: 86
                                                imageSource: ListItemData.avatarSource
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
                                                textStyle.fontWeight: FontWeight.Bold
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
                                                    textStyle.fontWeight: FontWeight.Bold
                                                    textStyle.fontSize: FontSize.Medium
                                                    multiline: false
                                                    layoutProperties: StackLayoutProperties {
                                                        spaceQuota: 1
                                                    }
                                                }

                                                ImageView {
                                                    visible: ListItemData.muted
                                                    imageSource: "asset:///icons/mute.png"
                                                    preferredWidth: 24
                                                    preferredHeight: 24
                                                    verticalAlignment: VerticalAlignment.Center
                                                }
                                            }

                                            Label {
                                                text: ListItemData.lastText
                                                textStyle.color: Color.create("#9aa7b1")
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
                                                textStyle.color: Color.create("#91a4af")
                                                textStyle.fontSize: FontSize.XSmall
                                            }

                                            Label {
                                                visible: ListItemData.lastOutgoing
                                                text: "✓✓"
                                                horizontalAlignment: HorizontalAlignment.Right
                                                topMargin: 8
                                                textStyle.color: Color.create("#62b7e8")
                                                textStyle.fontSize: FontSize.Small
                                            }

                                            Container {
                                                visible: ListItemData.unreadText && ListItemData.unreadText.length > 0
                                                background: Color.create("#1fa7dc")
                                                preferredWidth: 40
                                                preferredHeight: 28
                                                horizontalAlignment: HorizontalAlignment.Right
                                                topMargin: 4

                                                Label {
                                                    text: ListItemData.unreadText
                                                    horizontalAlignment: HorizontalAlignment.Center
                                                    verticalAlignment: VerticalAlignment.Center
                                                    textStyle.color: Color.White
                                                    textStyle.fontSize: FontSize.XXSmall
                                                    textStyle.fontWeight: FontWeight.Bold
                                                }
                                            }
                                        }
                                    }

                                    Container {
                                        visible: itemRoot.rowFocused
                                        preferredHeight: 2
                                        background: Color.create("#6ec6e6")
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
                    text: "Contacts"
                    textStyle.fontSize: FontSize.Large
                    textStyle.fontWeight: FontWeight.Bold
                    textStyle.color: Color.White
                }

                Button {
                    text: "Find People Nearby"
                    horizontalAlignment: HorizontalAlignment.Fill
                }

                Button {
                    text: "Invite Friends"
                    horizontalAlignment: HorizontalAlignment.Fill
                }

                Label {
                    text: "No contacts yet."
                    multiline: true
                    textStyle.fontSize: FontSize.XSmall
                    textStyle.color: Color.create("#86a6ae")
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
                    text: "Calls"
                    textStyle.fontSize: FontSize.Large
                    textStyle.fontWeight: FontWeight.Bold
                    textStyle.color: Color.White
                }

                Button {
                    text: "Start Voice Call"
                    horizontalAlignment: HorizontalAlignment.Fill
                    onClicked: {
                        localStatus = "Open a chat first, then use the call button."
                    }
                }

                Button {
                    text: "Call Settings"
                    horizontalAlignment: HorizontalAlignment.Fill
                    onClicked: {
                        setScreen("settings")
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
                background: Color.create("#081319")
                horizontalAlignment: HorizontalAlignment.Fill

                TextField {
                    id: searchField
                    hintText: "Search"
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
                                background: rowFocused ? Color.create("#20303a") : Color.create("#071014")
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
                                    background: rowFocused ? Color.create("#6ec6e6") : Color.create("#102027")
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
                                        textStyle.fontWeight: FontWeight.Bold
                                        textStyle.fontSize: FontSize.Small
                                        multiline: false
                                    }

                                    Label {
                                        text: ListItemData.lastText
                                        textStyle.color: Color.create("#8aa2aa")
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

                listItemComponents: [
                    ListItemComponent {
                        type: ""

                        CustomListItem {
                            id: messageRoot
                            dividerVisible: false
                            highlightAppearance: HighlightAppearance.None

                            Container {
                                background: Color.create("#071014")
                                leftPadding: 14
                                rightPadding: 14
                                topPadding: 6
                                bottomPadding: 6
                                horizontalAlignment: HorizontalAlignment.Fill

                                Container {
                                    background: ListItemData.outgoing ? Color.create("#16323a") : Color.create("#111d22")
                                    leftPadding: 12
                                    rightPadding: 12
                                    topPadding: 8
                                    bottomPadding: 8
                                    horizontalAlignment: ListItemData.outgoing ? HorizontalAlignment.Right : HorizontalAlignment.Left

                                    Label {
                                        visible: !ListItemData.outgoing
                                        text: ListItemData.sender
                                        textStyle.color: Color.create("#8ec7d8")
                                        textStyle.fontSize: FontSize.XXSmall
                                        textStyle.fontWeight: FontWeight.Bold
                                        multiline: false
                                    }

                                    Label {
                                        text: ListItemData.text
                                        multiline: true
                                        textStyle.color: Color.White
                                        textStyle.fontSize: FontSize.Small
                                    }

                                    Label {
                                        text: ListItemData.dateText
                                        horizontalAlignment: HorizontalAlignment.Right
                                        textStyle.color: Color.create("#8aa2aa")
                                        textStyle.fontSize: FontSize.XXSmall
                                    }
                                }
                            }
                        }
                    }
                ]
            }

            Container {
                background: Color.create("#0a171c")
                leftPadding: 8
                rightPadding: 8
                topPadding: 8
                bottomPadding: 8
                horizontalAlignment: HorizontalAlignment.Fill
                layout: StackLayout {
                }

                Container {
                    visible: messageField.focused
                    horizontalAlignment: HorizontalAlignment.Fill
                    bottomMargin: 6
                    layout: StackLayout {
                        orientation: LayoutOrientation.LeftToRight
                    }

                    Button {
                        text: "B"
                        preferredWidth: 62
                        onClicked: {
                            page.wrapMessageSelection("**", "**")
                        }
                    }

                    Button {
                        text: "I"
                        preferredWidth: 62
                        onClicked: {
                            page.wrapMessageSelection("_", "_")
                        }
                    }

                    Button {
                        text: "Code"
                        layoutProperties: StackLayoutProperties {
                            spaceQuota: 1
                        }
                        onClicked: {
                            page.wrapMessageSelection("`", "`")
                        }
                    }
                }

                Container {
                    layout: StackLayout {
                        orientation: LayoutOrientation.LeftToRight
                    }

                    ImageButton {
                        preferredWidth: 52
                        preferredHeight: 52
                        defaultImageSource: "asset:///icons/attach.png"
                        pressedImageSource: "asset:///icons/attach.png"
                        verticalAlignment: VerticalAlignment.Center
                        onClicked: {
                            localStatus = "Attachments unavailable."
                        }
                    }

                    TextArea {
                        id: messageField
                        hintText: "Message"
                        inputMode: TextAreaInputMode.Chat
                        textFormat: TextFormat.Auto
                        preferredHeight: 92
                        focusHighlightEnabled: true
                        verticalAlignment: VerticalAlignment.Center
                        horizontalAlignment: HorizontalAlignment.Fill
                        layoutProperties: StackLayoutProperties {
                            spaceQuota: 1
                        }
                        autoSize {
                            maxLineCount: 4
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
                }
            }
        }

        Container {
            visible: authorized && (screen == "settings" || screen == "profile" || screen == "newchat" || screen == "saved")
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
                            background: Color.create("#0088cc")

                            Label {
                                text: currentChatTitle.length > 0 ? currentChatTitle.charAt(0).toUpperCase() : "T"
                                horizontalAlignment: HorizontalAlignment.Center
                                verticalAlignment: VerticalAlignment.Center
                                textStyle.color: Color.White
                                textStyle.fontSize: FontSize.XLarge
                                textStyle.fontWeight: FontWeight.Bold
                            }
                        }

                        Label {
                            text: currentChatTitle.length > 0 ? currentChatTitle : "Telegram"
                            horizontalAlignment: HorizontalAlignment.Center
                            topMargin: 12
                            textStyle.color: Color.White
                            textStyle.fontWeight: FontWeight.Bold
                            textStyle.fontSize: FontSize.Large
                        }

                        Button {
                            text: "Search in Chat"
                            horizontalAlignment: HorizontalAlignment.Fill
                            topMargin: 18
                            onClicked: {
                                setScreen("search")
                            }
                        }

                        Button {
                            text: "Mute Notifications"
                            horizontalAlignment: HorizontalAlignment.Fill
                            onClicked: {
                                localStatus = app.runCurrentChatAction("mute")
                            }
                        }

                        Button {
                            text: "Shared Media"
                            horizontalAlignment: HorizontalAlignment.Fill
                            onClicked: {
                                localStatus = app.runCurrentChatAction("info")
                            }
                        }

                        Button {
                            text: "Clear History"
                            horizontalAlignment: HorizontalAlignment.Fill
                            onClicked: {
                                localStatus = app.runCurrentChatAction("clear")
                            }
                        }

                        Button {
                            text: "Leave Chat"
                            horizontalAlignment: HorizontalAlignment.Fill
                            onClicked: {
                                localStatus = app.runCurrentChatAction("leave")
                                closeChat()
                            }
                        }

                        Button {
                            text: "Delete Chat"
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
                            text: "Settings"
                            textStyle.color: Color.White
                            textStyle.fontSize: FontSize.Large
                            textStyle.fontWeight: FontWeight.Bold
                        }

                        Button {
                            text: "Edit Profile"
                            horizontalAlignment: HorizontalAlignment.Fill
                            onClicked: {
                                setScreen("profile")
                            }
                        }

                        Label {
                            text: "Notifications"
                            textStyle.color: Color.create("#7d8b96")
                            textStyle.fontSize: FontSize.Small
                            topMargin: 18
                        }

                        Label {
                            text: "Mode: " + notificationModeMirror
                            textStyle.color: Color.White
                            textStyle.fontSize: FontSize.Small
                        }

                        Button {
                            text: (notificationModeMirror == "private_vps_push" ? "[x] " : "[ ] ") + "Private VPS Push"
                            horizontalAlignment: HorizontalAlignment.Fill
                            onClicked: {
                                selectNotificationMode("private_vps_push")
                            }
                        }

                        Button {
                            text: (notificationModeMirror == "tbbx_local" ? "[x] " : "[ ] ") + "TBBX Local Notifications"
                            horizontalAlignment: HorizontalAlignment.Fill
                            onClicked: {
                                selectNotificationMode("tbbx_local")
                            }
                        }

                        Label {
                            text: "VPS URL"
                            textStyle.color: Color.create("#7d8b96")
                            textStyle.fontSize: FontSize.Small
                        }

                        TextField {
                            id: notificationVpsUrlField
                            text: privatePushVpsUrlMirror
                            hintText: "https://push.example.com/tgxbb10"
                            textFormat: TextFormat.Plain
                            clearButtonVisible: true
                            horizontalAlignment: HorizontalAlignment.Fill
                        }

                        Label {
                            text: "Device ID"
                            textStyle.color: Color.create("#7d8b96")
                            textStyle.fontSize: FontSize.Small
                        }

                        TextField {
                            id: notificationDeviceIdField
                            text: privatePushDeviceIdMirror
                            hintText: "unpaired"
                            textFormat: TextFormat.Plain
                            clearButtonVisible: true
                            horizontalAlignment: HorizontalAlignment.Fill
                        }

                        Label {
                            text: "Pairing: " + privatePushPairingStatusMirror
                            textStyle.color: Color.White
                            textStyle.fontSize: FontSize.Small
                            multiline: true
                        }

                        Label {
                            text: "Device secret: " + privatePushDeviceSecretMaskedMirror
                            textStyle.color: Color.White
                            textStyle.fontSize: FontSize.Small
                        }

                        Label {
                            text: "Simple Push endpoint: " + (privatePushSimplePushEndpointMirror.length > 0 ? privatePushSimplePushEndpointMirror : "not paired")
                            textStyle.color: Color.White
                            textStyle.fontSize: FontSize.Small
                            multiline: true
                        }

                        Label {
                            text: "Wake channel URL: " + (privatePushWakeWebSocketUrlMirror.length > 0 ? privatePushWakeWebSocketUrlMirror : "not paired")
                            textStyle.color: Color.White
                            textStyle.fontSize: FontSize.Small
                            multiline: true
                        }

                        Label {
                            text: "Pairing code"
                            textStyle.color: Color.create("#7d8b96")
                            textStyle.fontSize: FontSize.Small
                        }

                        TextField {
                            id: notificationPairingCodeField
                            hintText: "one-time pairing code"
                            textFormat: TextFormat.Plain
                            clearButtonVisible: true
                            horizontalAlignment: HorizontalAlignment.Fill
                        }

                        Label {
                            text: "Mock pairing response"
                            textStyle.color: Color.create("#7d8b96")
                            textStyle.fontSize: FontSize.Small
                        }

                        TextArea {
                            id: notificationMockPairingResponseField
                            hintText: "Paste local mock JSON from the VPS handoff"
                            textFormat: TextFormat.Plain
                            preferredHeight: 124
                            horizontalAlignment: HorizontalAlignment.Fill
                            autoSize {
                                maxLineCount: 5
                            }
                        }

                        Button {
                            text: "Pair/Re-pair with mock response"
                            horizontalAlignment: HorizontalAlignment.Fill
                            onClicked: {
                                pairPrivatePushMock()
                            }
                        }

                        Button {
                            text: "Clear Private VPS pairing"
                            horizontalAlignment: HorizontalAlignment.Fill
                            onClicked: {
                                clearPrivatePushPairing()
                            }
                        }

                        Label {
                            text: "Heartbeat interval"
                            textStyle.color: Color.create("#7d8b96")
                            textStyle.fontSize: FontSize.Small
                        }

                        TextField {
                            id: notificationHeartbeatField
                            text: privatePushHeartbeatMirror.toString()
                            hintText: "300"
                            textFormat: TextFormat.Plain
                            horizontalAlignment: HorizontalAlignment.Fill
                        }

                        Label {
                            text: "Dedup retention"
                            textStyle.color: Color.create("#7d8b96")
                            textStyle.fontSize: FontSize.Small
                        }

                        TextField {
                            id: notificationDedupDaysField
                            text: notificationDedupWindowDaysMirror.toString()
                            hintText: "14"
                            textFormat: TextFormat.Plain
                            horizontalAlignment: HorizontalAlignment.Fill
                        }

                        TextField {
                            id: notificationDedupMaxField
                            text: notificationDedupMaxEntriesMirror.toString()
                            hintText: "2000"
                            textFormat: TextFormat.Plain
                            horizontalAlignment: HorizontalAlignment.Fill
                        }

                        Button {
                            text: "Save Notification Settings"
                            horizontalAlignment: HorizontalAlignment.Fill
                            onClicked: {
                                saveNotificationSettings()
                            }
                        }

                        Button {
                            text: "Reload Saved Settings"
                            horizontalAlignment: HorizontalAlignment.Fill
                            onClicked: {
                                reloadNotificationSettings()
                                localStatus = "notification settings reloaded"
                            }
                        }

                        Button {
                            text: "Test local BB10 notification"
                            horizontalAlignment: HorizontalAlignment.Fill
                            onClicked: {
                                testLocalNotification()
                            }
                        }

                        Button {
                            text: "Send Simple Push registration command"
                            horizontalAlignment: HorizontalAlignment.Fill
                            onClicked: {
                                registerSimplePushEndpoint()
                            }
                        }

                        Button {
                            text: "Start VPS wake channel"
                            horizontalAlignment: HorizontalAlignment.Fill
                            onClicked: {
                                startWakeChannel()
                            }
                        }

                        Button {
                            text: "Stop VPS wake channel"
                            horizontalAlignment: HorizontalAlignment.Fill
                            onClicked: {
                                stopWakeChannel()
                            }
                        }

                        Label {
                            text: "Mock wake payload"
                            textStyle.color: Color.create("#7d8b96")
                            textStyle.fontSize: FontSize.Small
                        }

                        TextArea {
                            id: notificationMockWakeField
                            hintText: "{\"type\":\"telegram_wake\",\"id\":\"local-test\"}"
                            textFormat: TextFormat.Plain
                            preferredHeight: 92
                            horizontalAlignment: HorizontalAlignment.Fill
                            autoSize {
                                maxLineCount: 4
                            }
                        }

                        Button {
                            text: "Test VPS wake"
                            horizontalAlignment: HorizontalAlignment.Fill
                            onClicked: {
                                simulateTelegramWake()
                            }
                        }

                        Button {
                            text: "Backend TDLib version diagnostic"
                            horizontalAlignment: HorizontalAlignment.Fill
                            onClicked: {
                                runBackendVersionDiagnostic()
                            }
                        }

                        Label {
                            text: "Simple Push registration: " + simplePushRegistrationStatusMirror
                            textStyle.color: Color.White
                            textStyle.fontSize: FontSize.Small
                        }

                        Label {
                            text: "wake channel state: " + wakeConnectionStateMirror
                            textStyle.color: Color.White
                            textStyle.fontSize: FontSize.Small
                        }

                        Label {
                            text: "wake reconnect backoff: " + wakeReconnectBackoffMirror + "s"
                            textStyle.color: Color.White
                            textStyle.fontSize: FontSize.Small
                        }

                        Label {
                            text: "wake last ack: " + wakeLastAckMirror
                            textStyle.color: Color.White
                            textStyle.fontSize: FontSize.Small
                            multiline: true
                        }

                        Label {
                            text: "wake last error: " + wakeLastErrorMirror
                            textStyle.color: Color.White
                            textStyle.fontSize: FontSize.Small
                            multiline: true
                        }

                        Label {
                            text: "last wake time: " + lastWakeTimeMirror
                            textStyle.color: Color.White
                            textStyle.fontSize: FontSize.Small
                        }

                        Label {
                            text: "last sync time (Telegram): " + lastTelegramSyncTimeMirror
                            textStyle.color: Color.White
                            textStyle.fontSize: FontSize.Small
                        }

                        Label {
                            text: "last notification error: " + lastNotificationErrorMirror
                            textStyle.color: Color.White
                            textStyle.fontSize: FontSize.Small
                        }

                        Button {
                            text: "Privacy and Security"
                            horizontalAlignment: HorizontalAlignment.Fill
                        }

                        Button {
                            text: "Data and Storage"
                            horizontalAlignment: HorizontalAlignment.Fill
                        }

                        Button {
                            text: "Chat List Style"
                            horizontalAlignment: HorizontalAlignment.Fill
                        }

                        CheckBox {
                            text: "Compact chat rows"
                            checked: true
                        }

                        CheckBox {
                            text: "Send by Enter"
                            checked: true
                        }

                        Button {
                            text: "Log Out"
                            horizontalAlignment: HorizontalAlignment.Fill
                            onClicked: {
                                logoutSession()
                            }
                        }

                        Button {
                            text: "Reset Login Data"
                            horizontalAlignment: HorizontalAlignment.Fill
                            onClicked: {
                                logoutSession()
                            }
                        }
                    }

                    Container {
                        visible: screen == "newchat"
                        horizontalAlignment: HorizontalAlignment.Fill
                        layout: StackLayout {
                        }

                        Label {
                            text: "New Message"
                            textStyle.color: Color.White
                            textStyle.fontSize: FontSize.Large
                            textStyle.fontWeight: FontWeight.Bold
                        }

                        Button {
                            text: "New Group"
                            horizontalAlignment: HorizontalAlignment.Fill
                        }

                        Button {
                            text: "New Secret Chat"
                            horizontalAlignment: HorizontalAlignment.Fill
                        }

                        Button {
                            text: "New Channel"
                            horizontalAlignment: HorizontalAlignment.Fill
                        }
                    }

                    Container {
                        visible: screen == "saved"
                        horizontalAlignment: HorizontalAlignment.Fill
                        layout: StackLayout {
                        }

                        Label {
                            text: "Saved Messages"
                            textStyle.color: Color.White
                            textStyle.fontSize: FontSize.Large
                            textStyle.fontWeight: FontWeight.Bold
                        }

                        Label {
                            text: "No saved messages yet."
                            multiline: true
                            textStyle.color: Color.create("#86a6ae")
                            textStyle.fontSize: FontSize.Small
                        }
                    }
                }
            }
        }

        Container {
            visible: page.localStatus.length > 0
            background: Color.create("#061014")
            leftPadding: 16
            rightPadding: 16
            topPadding: 8
            bottomPadding: 8
            horizontalAlignment: HorizontalAlignment.Fill

            Label {
                id: statusLabel
                multiline: true
                text: page.localStatus.length > 0 ? page.localStatus : app.statusText
                textStyle.color: Color.create("#7fb6c6")
                textStyle.fontSize: FontSize.XXSmall
            }
        }
    }
}
