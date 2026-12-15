import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Window

ApplicationWindow {
    id: root
    width: 400; height: 740; visible: true; title: "Harbor platform probe"
    property int taps: 0
    Column {
        anchors.fill: parent; anchors.margins: 16; spacing: 10
        Label { width: parent.width; wrapMode: Text.Wrap; text: "Rotate the phone. Tap, type, copy and paste, select a harmless file, then switch away and return." }
        Label { text: "Window: " + root.width + " × " + root.height + " · scale: " + Screen.devicePixelRatio }
        Button { width: parent.width; height: 60; text: "Tap count: " + root.taps; onClicked: root.taps++ }
        TextField { id: entry; width: parent.width; placeholderText: "Type test text here" }
        Row {
            spacing: 8
            Button { text: "Copy text"; onClicked: { entry.selectAll(); entry.copy() } }
            Button { text: "Paste text"; onClicked: entry.paste() }
        }
        Button { text: "Choose a harmless file"; onClicked: picker.open() }
        Label { id: fileResult; width: parent.width; elide: Text.ElideMiddle; text: "No file selected" }
        Button { text: "Close probe"; onClicked: Qt.quit() }
    }
    FileDialog { id: picker; onAccepted: fileResult.text = "Selected a file"; onRejected: fileResult.text = "File chooser canceled" }
}
