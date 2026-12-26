pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Harbor.Mobile

ApplicationWindow {
    id: window
    required property AppController controller
    readonly property var chat: controller.chat
    readonly property color foregroundColor: "#e3e8ed"
    readonly property color controlColor: "#20262d"
    width: 400
    height: 680
    minimumWidth: 300
    minimumHeight: 160
    readonly property bool compact: width > height && tabs.currentIndex === 0
        && controller.selectedName.length > 0 && (InputMethod.visible || height < 320 || editor.activeFocus)
    visible: true
    title: qsTr("Harbor Mobile")
    color: palette.window

    palette.window: "#15191e"
    palette.windowText: window.foregroundColor
    palette.base: window.controlColor
    palette.alternateBase: "#282f37"
    palette.text: window.foregroundColor
    palette.button: window.controlColor
    palette.buttonText: window.foregroundColor
    palette.highlight: "#35546a"
    palette.highlightedText: "#ffffff"

    onClosing: close => {
        if (!controller.canClose) {
            close.accepted = false
            controller.requestClose()
        }
    }
    Connections {
        target: window.controller
        function onCloseReady() { Qt.callLater(window.close) }
    }

    header: TabBar {
        id: tabs
        visible: !window.compact
        TabButton { text: qsTr("Contacts"); implicitHeight: 48 }
        TabButton { text: qsTr("Diagnostics"); implicitHeight: 48 }
    }

    component MessageBubble: Rectangle {
        required property int index
        required property var entry
    }

    component StatusLabel: Label {
        textFormat: Text.PlainText
        wrapMode: Text.Wrap
    }

    StackLayout {
        anchors.fill: parent
        anchors.margins: window.compact ? 2 : 8
        anchors.bottomMargin: InputMethod.visible && InputMethod.keyboardRectangle.height > 0
            ? Math.max(8, window.height - InputMethod.keyboardRectangle.y) : (window.compact ? 2 : 8)
        currentIndex: tabs.currentIndex

        ColumnLayout {

            ListView {
                id: contacts
                visible: window.controller.selectedName.length === 0
                Layout.fillHeight: true
                Layout.fillWidth: true
                Layout.minimumHeight: 100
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
                    height: 54
                    text: contactName
                    Accessible.description: presence
                    onClicked: window.controller.selectContact(index)
                    contentItem: RowLayout {
                        spacing: 12
                        Label {
                            Layout.fillWidth: true
                            text: contact.contactName
                            textFormat: Text.PlainText
                            elide: Text.ElideRight
                        }
                        StatusLabel {
                            visible: contact.unread > 0
                            text: qsTr("%1 unread").arg(contact.unread)
                        }
                        Label {
                            text: contact.presence
                            textFormat: Text.PlainText
                            color: contact.presence === "online" ? "#9cdda8" : "#b8c1ca"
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

            ColumnLayout {
                id: chatPage
                Layout.fillWidth: true
                Layout.fillHeight: true
                visible: window.controller.selectedName.length > 0
                spacing: window.compact ? 0 : 4

                RowLayout {
                    Button {
                        text: qsTr("Back")
                        implicitHeight: window.compact ? 34 : 44
                        onClicked: window.controller.selectContact(-1)
                    }
                    StatusLabel {
                        Layout.fillWidth: true
                        text: window.controller.selectedName + " · " + window.controller.selectedPresence
                        maximumLineCount: 1
                        elide: Text.ElideRight
                    }
                    Button {
                        visible: window.chat.failed
                        text: qsTr("Retry")
                        onClicked: window.chat.reload()
                    }
                }

                StatusLabel {
                    Layout.fillWidth: true
                    visible: text.length > 0
                    text: window.chat.readHint
                }
                Flickable {
                    id: timeline
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    contentWidth: width
                    contentHeight: messages.height
                    boundsBehavior: Flickable.StopAtBounds
                    ScrollBar.vertical: ScrollBar {}
                    property bool following: true
                    property bool incoming: false
                    function latest(): void {
                        following = true
                        incoming = false
                        contentY = Math.max(0, contentHeight - height)
                    }
                    function follow(): void {
                        if (following && !moving)
                            latest()
                    }
                    onFollowingChanged: window.chat.follow(following)
                    onMovementStarted: following = false
                    onMovementEnded: {
                        following = atYEnd
                        if (following)
                            incoming = false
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
                                 && chatPage.visible && timeline.height > 0
                        onTriggered: {
                            if (!running || timeline.moving || !window.chat.loaded)
                                return
                            const ids = []
                            const top = timeline.contentY
                            for (let i = 0; i < bubbles.count; ++i) {
                                const item = bubbles.itemAt(i) as MessageBubble
                                if (!item || !item.visible || item.height <= 0)
                                    continue
                                const overlap = Math.min(top + timeline.height, item.y + item.height)
                                              - Math.max(top, item.y)
                                if (overlap >= Math.min(item.height, timeline.height) / 2)
                                    ids.push(item.entry.id)
                            }
                            window.chat.read(true, timeline.atYEnd, ids)
                        }
                    }
                    Column {
                        id: messages
                        width: timeline.width
                        spacing: 6
                        StatusLabel {
                            width: parent.width
                            horizontalAlignment: Text.AlignHCenter
                            text: window.chat.status
                        }
                        Button {
                            anchors.horizontalCenter: parent.horizontalCenter
                            visible: window.chat.earlier
                            text: qsTr("Show earlier messages")
                            onClicked: {
                                const distance = timeline.contentHeight - timeline.contentY
                                timeline.following = false
                                window.chat.more()
                                Qt.callLater(() => timeline.contentY = timeline.contentHeight - distance)
                            }
                        }
                        Repeater {
                            id: bubbles
                            model: window.chat
                            delegate: MessageBubble {
                                id: bubble
                                width: Math.min(messages.width * 0.9, Math.max(body.implicitWidth,
                                                metadata.implicitWidth, restore.visible ? restore.implicitWidth : 0) + 24)
                                x: entry.outgoing ? messages.width - width : 0
                                height: details.height + 16
                                color: entry.outgoing ? window.palette.highlight : window.palette.base
                                radius: 8
                                Column {
                                    id: details
                                    x: 12
                                    y: 8
                                    width: parent.width - 24
                                    spacing: 4
                                    StatusLabel {
                                        id: body
                                        width: parent.width
                                        text: bubble.entry.body
                                    }
                                    StatusLabel {
                                        id: metadata
                                        width: parent.width
                                        text: (bubble.entry.stamp + "  " + bubble.entry.state).trim()
                                        font.pixelSize: 12
                                    }
                                    Button {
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
                Button {
                    Layout.alignment: Qt.AlignHCenter
                    visible: timeline.incoming
                    text: qsTr("New messages")
                    onClicked: timeline.latest()
                }
                StatusLabel {
                    Layout.fillWidth: true
                    visible: text.length > 0
                    color: "#ffc8a8"
                    text: window.chat.warning.length ? qsTr("Send disabled. %1").arg(window.chat.warning) : ""
                }
                RowLayout {
                    ScrollView {
                        Layout.fillWidth: true
                        Layout.preferredHeight: Math.min(Math.max(44, editor.implicitHeight), Math.max(44, chatPage.height / 4))
                        clip: true
                        TextArea {
                            id: editor
                            placeholderText: qsTr("Message")
                            textFormat: TextEdit.PlainText
                            wrapMode: TextEdit.Wrap
                            selectByMouse: true
                            onTextChanged: window.chat.edit(text)
                        }
                    }
                    Button {
                        text: qsTr("Send")
                        opacity: enabled ? 1 : 0.5
                        Accessible.description: window.chat.warning
                        implicitHeight: window.compact ? 44 : 48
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
            clip: true
            contentWidth: availableWidth
            ColumnLayout {
                width: diagnostics.availableWidth
                spacing: 12

                StatusLabel { text: qsTr("Development profile · Slice 0B") }
                StatusLabel { text: qsTr("Helper: %1").arg(window.controller.helper) }
                StatusLabel { text: qsTr("Local IPC: %1").arg(window.controller.ipc) }
                StatusLabel { text: qsTr("Network: %1").arg(window.controller.network) }
                StatusLabel { text: qsTr("Protocol: %1").arg(window.controller.protocolVersion) }
                StatusLabel { text: qsTr("Architecture: %1").arg(window.controller.architecture) }
                StatusLabel { text: qsTr("Revision: %1").arg(window.controller.revision) }
                StatusLabel {
                    text: qsTr("Contacts: %1").arg(window.controller.contactsCurrent
                        ? window.controller.contactCount : qsTr("Unavailable"))
                }
                StatusLabel {
                    Layout.fillWidth: true
                    visible: text.length > 0
                    color: "#ffc8a8"
                    text: window.controller.error
                }
                Button {
                    text: qsTr("Retry connection")
                    implicitHeight: 48
                    enabled: !window.controller.contactsCurrent
                    onClicked: window.controller.connectHelper()
                }
                Button {
                    text: qsTr("Close Harbor")
                    implicitHeight: 48
                    onClicked: window.close()
                }
            }
        }
    }
}
