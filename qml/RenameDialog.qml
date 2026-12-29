import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Dialog {
    id: root
    required property var theme
    property string targetPath: ""
    property string initialName: ""
    signal renameConfirmed(string path, string newName)

    title: "Rename Note"
    modal: true
    anchors.centerIn: parent
    width: Math.min(400, parent ? parent.width - 40 : 400)
    standardButtons: Dialog.Ok | Dialog.Cancel

    function openFor(path, fileName) {
        targetPath = path
        initialName = fileName.replace(/\.md$/i, "")
        nameField.text = initialName
        open()
        nameField.forceActiveFocus()
        nameField.selectAll()
    }

    onAccepted: {
        if (nameField.text.trim() !== "") {
            renameConfirmed(targetPath, nameField.text.trim())
        }
    }

    ColumnLayout {
        width: parent.width
        spacing: 8

        Text {
            text: "New file name (.md is added automatically):"
            color: root.theme.secondary
            font.pixelSize: 12
        }

        TextField {
            id: nameField
            Layout.fillWidth: true
            selectByMouse: true
            onAccepted: root.accept()
        }
    }
}
