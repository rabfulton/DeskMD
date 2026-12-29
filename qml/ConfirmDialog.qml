import QtQuick
import QtQuick.Controls

Dialog {
    id: root
    required property var theme
    property string targetPath: ""
    property string messageText: ""
    signal confirmed(string path)

    title: "Move Note to Trash"
    modal: true
    anchors.centerIn: parent
    width: Math.min(420, parent ? parent.width - 40 : 420)
    standardButtons: Dialog.Yes | Dialog.Cancel

    function openFor(path, noteTitle) {
        targetPath = path
        messageText = "Move \"" + noteTitle + "\" to the .trash folder?\n\nYou can recover it later from your notes folder."
        open()
    }

    onAccepted: confirmed(targetPath)

    Text {
        width: parent.width
        text: root.messageText
        color: root.theme.text
        font.pixelSize: 13
        wrapMode: Text.Wrap
    }
}
