pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Harbor.Mobile

ApplicationWindow {
    id: window
    required property AppController controller
    property var chat: controller.chat
    property real textScale: 1.2
    property int keyboardClearance: 80
    // A resized Wayland window already ends above the keyboard.
    readonly property rect keyboard: InputMethod.keyboardRectangle
    readonly property real keyboardOverlap: InputMethod.visible && keyboard.height > 0
        && keyboard.y + keyboard.height >= height && keyboard.y > 0 ? Math.max(0, height - keyboard.y) : 0

    QtObject {
        id: theme
        readonly property int gap: 8
        readonly property int touch: 48
        readonly property int action: window.compact ? 40 : touch
        readonly property int title: px(20)
        readonly property int name: px(18)
        readonly property int body: px(17)
        readonly property int button: px(16)
        readonly property int detail: px(15)
        readonly property int presence: px(14)
        readonly property int stamp: px(13)
        readonly property color ink: "#e3e8ed"
        readonly property color muted: "#bcc8d4"
        readonly property color surface: "#20262d"
        readonly property color field: "#2a3540"
        readonly property color outline: "#8294a6"
        readonly property color accent: "#94d4ff"
        readonly property color online: "#9cdda8"
        readonly property color warning: "#ffc8a8"
        function px(size: int): int { return Math.round(size * window.textScale) }
    }
    width: 400
    height: 680
    minimumWidth: 300
    minimumHeight: 72
    // The landscape keyboard and extra keys can leave less than 100 logical pixels.
    readonly property bool shortLandscape: width >= 900 && height - keyboardOverlap < 210
    readonly property bool sideBySide: compact && shortLandscape
    readonly property bool compact: width > height && tabs.currentIndex === 0
        && controller.selectedName.length > 0 && (InputMethod.visible || height < 320 || editor.activeFocus)
    visible: true
    title: qsTr("Harbor Mobile")
    color: palette.window

    palette.window: "#15191e"
    palette.windowText: theme.ink
    palette.base: theme.surface
    palette.alternateBase: "#282f37"
    palette.text: theme.ink
    palette.button: theme.surface
    palette.buttonText: theme.ink
    palette.highlight: "#35546a"
    palette.highlightedText: "#ffffff"

    onActiveChanged: if (!active && secret) secret.clear()
    onClosing: close => {
        secret.clear()
        if (!controller.canClose) {
            close.accepted = false
            controller.requestClose()
        }
    }
    Connections {
        target: window.controller
        function onNicknameConfirmed() { nickname.text = window.controller.nickname }
        function onCloseReady() { Qt.callLater(window.close) }
    }

    component Action: Button {
        font.pixelSize: theme.button
        implicitHeight: theme.action
        horizontalPadding: 12
        implicitWidth: implicitContentWidth + leftPadding + rightPadding
    }

    component NavigationTab: TabButton {
        id: tab
        implicitHeight: theme.touch
        font.pixelSize: theme.button
        horizontalPadding: 4
        contentItem: Label {
            text: tab.text
            font: tab.font
            fontSizeMode: Text.HorizontalFit
            minimumPixelSize: 14
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
        }
        Rectangle {
            anchors.bottom: parent.bottom
            width: parent.width
            height: 3
            visible: tab.checked
            color: theme.accent
        }
    }

    // The launcher can leave its keyboard open when returning to Contacts.
    TabBar {
        id: tabs
        objectName: "tabs"
        visible: window.ready && !window.compact
        width: window.shortLandscape ? 320 : parent.width
        y: window.shortLandscape ? Math.max(0, (parent.height - window.keyboardOverlap - height) / 2) : 0
        NavigationTab { text: qsTr("Contacts") }
        NavigationTab { objectName: "diagnosticsTab"; text: qsTr("Diagnostics") }
        NavigationTab { text: qsTr("Profile") }
    }

    component MessageBubble: Rectangle {
        required property int index
        required property var entry
        required property Label messageText
    }

    component StatusLabel: Label {
        textFormat: Text.PlainText
        font.pixelSize: theme.detail
        wrapMode: Text.Wrap
    }

    readonly property bool ready: controller.state === AppController.Ready

    ScrollView {
        id: profile
        objectName: "profile"
        visible: !window.ready || tabs.currentIndex === 2
        anchors.fill: parent
        anchors.margins: window.shortLandscape ? 2 : theme.gap
        anchors.topMargin: tabs.visible && !window.shortLandscape ? tabs.height + theme.gap : anchors.margins
        anchors.leftMargin: tabs.visible && window.shortLandscape ? tabs.width + theme.gap : anchors.margins
        anchors.rightMargin: window.shortLandscape ? window.keyboardClearance : anchors.margins
        anchors.bottomMargin: Math.max(anchors.margins, window.keyboardOverlap)
        clip: true
        contentWidth: availableWidth
        readonly property bool fresh: window.controller.state === AppController.Fresh
        readonly property bool locked: window.controller.state === AppController.Locked
        readonly property bool checking: window.controller.state === AppController.Checking
        readonly property bool uncertain: window.controller.state === AppController.Uncertain

        function submit() {
            if (locked) {
                window.controller.unlock(secret.text)
                secret.clear()
            } else if (window.ready) {
                window.controller.saveNickname(nickname.text)
            } else if (fresh) {
                window.controller.createIdentity()
            } else if (!checking) {
                window.controller.connectHelper()
            }
        }

        ColumnLayout {
            width: profile.availableWidth
            spacing: window.shortLandscape ? 2 : theme.gap

            StatusLabel {
                Layout.fillWidth: true
                font.pixelSize: window.shortLandscape ? theme.detail : theme.title
                text: window.shortLandscape && window.controller.feedback.length ? window.controller.feedback
                      : window.ready ? qsTr("Your profile")
                      : profile.fresh ? qsTr("Create an independent identity")
                      : profile.locked ? qsTr("Unlock Harbor")
                      : profile.checking ? qsTr("Checking profile…")
                      : profile.uncertain ? qsTr("Profile needs attention") : qsTr("Helper unavailable")
            }
            GridLayout {
                Layout.fillWidth: true
                columns: window.shortLandscape ? 3 : 1
                rowSpacing: theme.gap
                columnSpacing: theme.gap
                StatusLabel {
                    visible: !window.ready && !profile.locked && !profile.checking
                    Layout.fillWidth: true
                    text: profile.fresh ? qsTr("Start with separate contacts and conversation history on this device. Linking an existing device is coming later.")
                          : profile.uncertain ? qsTr("Harbor could not verify this identity. Check the profile before retrying.")
                          : window.controller.error || qsTr("Check the selected helper and try again.")
                }
                TextField {
                    id: secret
                    objectName: "passphrase"
                    clip: true
                    visible: profile.locked
                    Layout.fillWidth: true
                    Layout.minimumHeight: theme.touch
                    font.pixelSize: theme.body
                    echoMode: TextInput.Password
                    passwordMaskDelay: 0
                    inputMethodHints: Qt.ImhHiddenText | Qt.ImhSensitiveData | Qt.ImhNoPredictiveText
                    placeholderText: qsTr("Passphrase")
                    Accessible.name: placeholderText
                    enabled: !window.controller.pending
                    onVisibleChanged: if (!visible) clear()
                    onTextEdited: window.controller.clearFeedback()
                    onAccepted: if (text.length) profile.submit()
                }
                TextField {
                    id: nickname
                    objectName: "nickname"
                    clip: true
                    visible: window.ready
                    Layout.fillWidth: true
                    Layout.minimumHeight: theme.touch
                    font.pixelSize: theme.body
                    onVisibleChanged: if (visible) text = window.controller.nickname
                    onTextEdited: window.controller.clearFeedback()
                    placeholderText: qsTr("Nickname")
                    Accessible.name: placeholderText
                    enabled: !window.controller.pending
                    onAccepted: profile.submit()
                }
                Action {
                    objectName: "profileAction"
                    visible: !profile.checking
                    enabled: !window.controller.pending && (!profile.locked || secret.length > 0)
                    text: window.ready ? qsTr("Save nickname") : profile.fresh ? qsTr("Create")
                          : profile.locked ? qsTr("Unlock") : qsTr("Retry")
                    onClicked: profile.submit()
                }
                Action {
                    visible: !window.ready
                    text: profile.locked || profile.fresh ? qsTr("Cancel") : qsTr("Close Harbor")
                    onClicked: {
                        secret.clear()
                        window.close()
                    }
                }
            }
            StatusLabel {
                Layout.fillWidth: true
                text: window.controller.feedback
                visible: !window.shortLandscape && text.length > 0
                color: theme.accent
            }
            Item {
                visible: !window.shortLandscape
                Layout.preferredHeight: window.keyboardClearance
            }
        }
    }

    StackLayout {
        visible: window.ready && tabs.currentIndex !== 2
        anchors.fill: parent
        anchors.margins: window.compact || window.shortLandscape ? 2 : theme.gap
        anchors.topMargin: tabs.visible && !window.shortLandscape ? tabs.height + theme.gap : anchors.margins
        anchors.leftMargin: tabs.visible && window.shortLandscape ? tabs.width + theme.gap : anchors.margins
        anchors.rightMargin: tabs.visible && window.shortLandscape ? window.keyboardClearance : anchors.margins
        anchors.bottomMargin: Math.max(anchors.margins, window.keyboardOverlap)
        currentIndex: Math.min(1, tabs.currentIndex)

        ColumnLayout {

            ListView {
                id: contacts
                objectName: "contacts"
                visible: window.controller.selectedName.length === 0
                Layout.fillHeight: true
                Layout.fillWidth: true
                bottomMargin: window.keyboardClearance
                clip: true
                model: window.controller.contacts
                ScrollBar.vertical: ScrollBar {}
                delegate: ItemDelegate {
                    id: contact
                    required property int index
                    required property string contactName
                    required property string presence
                    required property int unread
                    width: ListView.view.width
                    height: Math.max(theme.touch, contentItem.implicitHeight + 16)
                    text: contactName
                    Accessible.description: presence
                    onClicked: window.controller.selectContact(index)
                    contentItem: RowLayout {
                        spacing: theme.gap
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2
                            StatusLabel {
                                Layout.fillWidth: true
                                text: contact.contactName
                                font.pixelSize: theme.name
                                maximumLineCount: 1
                                elide: Text.ElideRight
                            }
                            StatusLabel {
                                text: contact.presence
                                font.pixelSize: theme.presence
                                color: contact.presence === "online" ? theme.online : theme.muted
                            }
                        }
                        StatusLabel {
                            visible: contact.unread > 0
                            text: qsTr("%1 unread").arg(contact.unread)
                            color: theme.accent
                        }
                    }
                }

                StatusLabel {
                    anchors.centerIn: parent
                    width: Math.max(0, parent.width - 24)
                    horizontalAlignment: Text.AlignHCenter
                    visible: window.controller.contactCount === 0
                    text: window.controller.contactsCurrent ? qsTr("No contacts")
                          : window.controller.connected && window.controller.network === "Connecting"
                            ? qsTr("Waiting for contacts")
                            : qsTr("Contacts unavailable")
                }
            }

            GridLayout {
                id: chatPage
                Layout.fillWidth: true
                Layout.fillHeight: true
                visible: window.controller.selectedName.length > 0
                columns: window.sideBySide ? 3 : 1
                rowSpacing: window.compact ? 0 : 4
                columnSpacing: theme.gap

                GridLayout {
                    columns: window.sideBySide ? 2 : 5
                    Layout.fillWidth: true
                    Layout.preferredWidth: window.sideBySide ? chatPage.width * 0.23 : -1
                    rowSpacing: 0
                    Action {
                        Layout.rowSpan: window.sideBySide ? 2 : 1
                        text: qsTr("Back")
                        objectName: "back"
                        onClicked: {
                            InputMethod.hide()
                            window.controller.selectContact(-1)
                        }
                    }
                    StatusLabel {
                        Layout.fillWidth: true
                        text: window.controller.selectedName
                        font.pixelSize: theme.title
                        maximumLineCount: 1
                        elide: Text.ElideRight
                    }
                    StatusLabel {
                        visible: !(window.sideBySide && window.chat.failed)
                                 && !compactJump.visible && !(window.chat.failed && window.width < 360)
                        text: window.controller.selectedPresence
                        font.pixelSize: theme.presence
                        color: text === "online" ? theme.online : theme.muted
                    }
                    Action {
                        id: compactJump
                        objectName: "compactJump"
                        visible: window.compact && timeline.visible && timeline.incoming
                        text: qsTr("New messages")
                        onClicked: timeline.latest()
                    }
                    Action {
                        visible: window.chat.failed
                        text: qsTr("Retry")
                        onClicked: window.chat.reload()
                    }
                }

                StatusLabel {
                    Layout.fillWidth: true
                    visible: !window.compact && text.length > 0
                    text: window.chat.readHint
                }
                Flickable {
                    id: timeline
                    objectName: "timeline"
                    visible: !(window.sideBySide && warning.visible)
                    Layout.preferredWidth: window.sideBySide ? chatPage.width * 0.35 : -1
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    contentWidth: width
                    contentHeight: messages.height
                    boundsBehavior: Flickable.StopAtBounds
                    ScrollBar.vertical: ScrollBar {}
                    property bool following: true
                    property bool incoming: false
                    property Item readingRow
                    property real readingOffset: 0
                    function rememberRow(): void {
                        readingRow = null
                        for (let i = 0; i < bubbles.count; ++i) {
                            const row = bubbles.itemAt(i)
                            if (row && row.y + row.height > contentY) {
                                readingRow = row
                                readingOffset = contentY - row.y
                                break
                            }
                        }
                    }
                    function latest(): void {
                        readingRow = null
                        following = true
                        incoming = false
                        contentY = Math.max(0, contentHeight - height)
                    }
                    function follow(): void {
                        if (moving)
                            return
                        if (following)
                            latest()
                        else if (readingRow)
                            contentY = Math.max(0, Math.min(contentHeight - height,
                                readingRow.y + Math.min(readingOffset, readingRow.height - 1)))
                    }
                    onFollowingChanged: window.chat.follow(following)
                    onMovementStarted: following = false
                    onMovementEnded: {
                        following = atYEnd
                        if (following)
                            incoming = false
                        else
                            rememberRow()
                    }
                    onHeightChanged: Qt.callLater(follow)
                    onContentHeightChanged: Qt.callLater(follow)
                    Connections {
                        target: window.chat
                        function onArrived() { timeline.incoming = !timeline.following }
                        function onOpened() {
                            timeline.cancelFlick()
                            timeline.latest()
                            InputMethod.reset()
                            editor.focus = false
                        }
                        function onDraftChanged() {
                            if (editor.text !== window.chat.draft)
                                editor.text = window.chat.draft
                        }
                    }
                    Timer {
                        interval: 400
                        repeat: true
                        running: window.active && window.visible && tabs.currentIndex === 0
                                 && chatPage.visible && timeline.visible && timeline.height > 0
                        onTriggered: {
                            if (!running || timeline.moving || !window.chat.loaded)
                                return
                            const ids = []
                            const top = timeline.contentY
                            for (let i = 0; i < bubbles.count; ++i) {
                                const item = bubbles.itemAt(i) as MessageBubble
                                if (!item || !item.visible || item.height <= 0)
                                    continue
                                // A short viewport can show only padding and a timestamp.
                                const body = item.messageText
                                const start = body.mapToItem(messages, 0, 0).y
                                const overlap = Math.min(top + timeline.height, start + body.height)
                                              - Math.max(top, start)
                                const line = body.height / Math.max(1, body.lineCount)
                                if (line > 0 && overlap >= Math.max(line, Math.min(body.height, timeline.height) / 2))
                                    ids.push(item.entry.id)
                            }
                            window.chat.read(true, timeline.atYEnd && !timeline.incoming, ids)
                        }
                    }
                    Column {
                        id: messages
                        width: timeline.width
                        spacing: theme.gap
                        StatusLabel {
                            width: parent.width
                            horizontalAlignment: Text.AlignHCenter
                            text: [window.chat.status, window.compact ? window.chat.readHint : ""].filter(Boolean).join("\n")
                        }
                        Action {
                            anchors.horizontalCenter: parent.horizontalCenter
                            visible: window.chat.earlier
                            text: qsTr("Show earlier messages")
                            onClicked: {
                                const distance = timeline.contentHeight - timeline.contentY
                                timeline.following = false
                                timeline.readingRow = null
                                window.chat.more()
                                Qt.callLater(() => {
                                    if (!timeline.following) {
                                        timeline.contentY = timeline.contentHeight - distance
                                        timeline.rememberRow()
                                    }
                                })
                            }
                        }
                        Repeater {
                            id: bubbles
                            model: window.chat
                            delegate: MessageBubble {
                                id: bubble
                                messageText: body
                                width: Math.min(messages.width * 0.9, Math.max(body.implicitWidth,
                                                metadata.implicitWidth, restore.visible ? restore.implicitWidth : 0) + 24)
                                x: entry.outgoing ? messages.width - width : 0
                                height: details.height + 2 * details.y
                                color: entry.outgoing ? window.palette.highlight : window.palette.base
                                radius: 8
                                Column {
                                    id: details
                                    x: 12
                                    y: window.compact ? 5 : 10
                                    width: parent.width - 24
                                    spacing: 4
                                    StatusLabel {
                                        id: body
                                        width: parent.width
                                        text: bubble.entry.body
                                        font.pixelSize: theme.body
                                    }
                                    StatusLabel {
                                        id: metadata
                                        width: parent.width
                                        text: (bubble.entry.stamp + "  " + bubble.entry.state).trim()
                                        font.pixelSize: theme.stamp
                                        color: theme.muted
                                    }
                                    Action {
                                        id: restore
                                        visible: bubble.entry.recover
                                        enabled: !window.chat.draft.length
                                        text: bubble.entry.failed ? qsTr("Move to draft") : qsTr("Copy to draft")
                                        onClicked: {
                                            if (bubble.entry.failed)
                                                window.chat.moveFailed(bubble.index, bubble.entry.body)
                                            else
                                                window.chat.edit(bubble.entry.body)
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
                Action {
                    Layout.alignment: Qt.AlignHCenter
                    visible: !window.compact && timeline.incoming
                    text: qsTr("New messages")
                    onClicked: timeline.latest()
                }
                StatusLabel {
                    id: warning
                    Layout.fillWidth: true
                    Layout.preferredWidth: window.sideBySide ? chatPage.width * 0.35 : -1
                    visible: text.length > 0
                    Layout.rightMargin: window.sideBySide ? 0 : window.keyboardClearance
                    font.pixelSize: window.compact ? theme.stamp : theme.detail
                    color: theme.warning
                    text: window.chat.warning.length ? qsTr("Send disabled. %1").arg(window.chat.warning) : ""
                }
                RowLayout {
                    Layout.fillWidth: true
                    Layout.preferredWidth: window.sideBySide ? chatPage.width * 0.42 - window.keyboardClearance : -1
                    Layout.fillHeight: window.sideBySide
                    // The launcher's bottom-end toggle stays up even when the IME is hidden.
                    Layout.rightMargin: window.keyboardClearance
                    spacing: theme.gap
                    ScrollView {
                        objectName: "composer"
                        Layout.fillHeight: window.sideBySide
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        Layout.preferredHeight: Math.min(Math.max(theme.touch, editor.implicitHeight),
                                                         Math.max(theme.touch, chatPage.height / 4))
                        clip: true
                        contentWidth: availableWidth
                        background: Rectangle {
                            color: theme.field
                            radius: theme.gap
                            border.width: editor.activeFocus ? 2 : 1
                            border.color: editor.activeFocus ? theme.accent : theme.outline
                        }
                        TextArea {
                            id: editor
                            objectName: "editor"
                            background: null
                            padding: 10
                            topPadding: window.sideBySide ? 4 : 10
                            bottomPadding: topPadding
                            font.pixelSize: theme.body
                            Accessible.name: qsTr("Message")
                            textFormat: TextEdit.PlainText
                            wrapMode: TextEdit.Wrap
                            selectByMouse: true
                            onTextChanged: window.chat.edit(text)
                        }
                    }
                    Action {
                        text: qsTr("Send")
                        id: send
                        objectName: "send"
                        Accessible.description: window.chat.warning
                        implicitHeight: theme.touch
                        background: Rectangle {
                            radius: theme.gap
                            color: send.enabled ? theme.accent : theme.field
                            opacity: send.down ? 0.75 : 1
                            border.color: send.activeFocus ? theme.ink : "transparent"
                        }
                        contentItem: Label {
                            text: send.text
                            font: send.font
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                            color: send.enabled ? window.palette.window : theme.muted
                        }
                        enabled: window.chat.loaded && !window.chat.warning.length
                                 && editor.text.trim().length > 0 && !editor.inputMethodComposing
                        onClicked: {
                            window.chat.sendDraft()
                            Qt.callLater(timeline.latest)
                        }
                    }
                }
            }
        }

        ScrollView {
            id: diagnostics
            objectName: "diagnostics"
            clip: true
            contentWidth: availableWidth
            ColumnLayout {
                width: diagnostics.availableWidth
                spacing: 12

                StatusLabel { Layout.fillWidth: true; text: qsTr("Development profile") }
                StatusLabel { Layout.fillWidth: true; text: qsTr("Helper: %1").arg(window.controller.helper) }
                StatusLabel { Layout.fillWidth: true; text: qsTr("Local IPC: %1").arg(window.controller.ipc) }
                StatusLabel { Layout.fillWidth: true; text: qsTr("Network: %1").arg(window.controller.network) }
                StatusLabel { Layout.fillWidth: true; text: qsTr("Protocol: %1").arg(window.controller.protocolVersion) }
                StatusLabel { Layout.fillWidth: true; text: qsTr("Architecture: %1").arg(window.controller.architecture) }
                StatusLabel { Layout.fillWidth: true; text: qsTr("Revision: %1").arg(window.controller.revision) }
                StatusLabel {
                    Layout.fillWidth: true
                    text: qsTr("Contacts: %1").arg(window.controller.contactsCurrent
                        ? window.controller.contactCount : qsTr("Unavailable"))
                }
                StatusLabel {
                    Layout.fillWidth: true
                    visible: text.length > 0
                    color: theme.warning
                    text: window.controller.error
                }
                Action {
                    text: qsTr("Retry connection")
                    enabled: !window.controller.contactsCurrent
                    onClicked: window.controller.connectHelper()
                }
                Action {
                    text: qsTr("Close Harbor")
                    Layout.bottomMargin: window.keyboardClearance
                    onClicked: window.close()
                }
            }
        }
    }
}
