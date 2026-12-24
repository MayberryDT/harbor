pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Harbor.Mobile

ApplicationWindow {
    id: window
    required property AppController controller
    readonly property color foregroundColor: "#e3e8ed"
    readonly property color controlColor: "#20262d"
    width: 400
    height: 680
    minimumWidth: 300
    minimumHeight: 300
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
        TabButton { text: qsTr("Contacts"); implicitHeight: 48 }
        TabButton { text: qsTr("Diagnostics"); implicitHeight: 48 }
    }

    component StatusLabel: Label {
        textFormat: Text.PlainText
        wrapMode: Text.Wrap
    }

    StackLayout {
        anchors.fill: parent
        anchors.margins: 12
        currentIndex: tabs.currentIndex

        GridLayout {
            columns: width >= 580 && window.controller.selectedName.length > 0 ? 2 : 1
            rowSpacing: 10
            columnSpacing: 12

            ListView {
                id: contacts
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

            Frame {
                Layout.fillWidth: true
                Layout.preferredWidth: 250
                visible: window.controller.selectedName.length > 0
                contentItem: RowLayout {
                    StatusLabel {
                        Layout.fillWidth: true
                        text: window.controller.selectedName + " · "
                              + window.controller.selectedPresence
                        maximumLineCount: 2
                        elide: Text.ElideRight
                    }
                    Button {
                        text: qsTr("Close")
                        implicitHeight: 48
                        onClicked: window.controller.selectContact(-1)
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
