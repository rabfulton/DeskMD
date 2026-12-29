import QtQuick
import QtQuick.Dialogs

Item {
    id: root
    signal openFileAccepted(string url)
    signal saveAsAccepted(string url)
    signal insertImageAccepted(string url)
    signal notesFolderAccepted(string url)

    function openFile() { openFileDialog.open() }
    function saveAs() { saveAsDialog.open() }
    function insertImage() { insertImageDialog.open() }
    function browseNotesFolder() { notesFolderDialog.open() }

    FileDialog {
        id: openFileDialog
        title: "Open Markdown File"
        nameFilters: ["Markdown files (*.md *.markdown)", "Text files (*.txt)", "All files (*)"]
        onAccepted: root.openFileAccepted(selectedFile.toString())
    }

    FileDialog {
        id: saveAsDialog
        title: "Save Copy As"
        fileMode: FileDialog.SaveFile
        nameFilters: ["Markdown files (*.md)", "All files (*)"]
        onAccepted: root.saveAsAccepted(selectedFile.toString())
    }

    FileDialog {
        id: insertImageDialog
        title: "Insert Image"
        nameFilters: ["Images (*.png *.jpg *.jpeg *.webp *.gif *.svg *.bmp)", "All files (*)"]
        onAccepted: root.insertImageAccepted(selectedFile.toString())
    }

    FolderDialog {
        id: notesFolderDialog
        title: "Choose Notes Folder"
        onAccepted: root.notesFolderAccepted(selectedFolder.toString())
    }
}
