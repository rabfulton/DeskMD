import QtQuick
import QtQuick.Controls

Item {
    id: root
    signal renameRequested(string path, string currentName)
    signal deleteRequested(string path, string title)

    property var currentItem: ({})

    function popupOpenMenu(parentItem, itemData, x, y) {
        currentItem = itemData
        openItemMenu.popup(parentItem, x, y)
    }

    function popupNoteMenu(parentItem, itemData, x, y) {
        currentItem = itemData
        noteItemMenu.popup(parentItem, x, y)
    }

    Menu {
        id: openItemMenu
        MenuItem {
            text: "Close File"
            onTriggered: Notes.closeOpenFile(root.currentItem.path, root.currentItem.missing)
        }
        MenuSeparator {}
        MenuItem {
            text: "Copy Full Path"
            onTriggered: Notes.copyPathToClipboard(root.currentItem.path)
        }
        MenuItem {
            text: "Open Containing Folder"
            onTriggered: Notes.revealInFileManager(root.currentItem.path)
        }
    }

    Menu {
        id: noteItemMenu
        MenuItem {
            text: "Rename…"
            onTriggered: root.renameRequested(root.currentItem.path, root.currentItem.name)
        }
        MenuItem {
            text: "Copy Full Path"
            onTriggered: Notes.copyPathToClipboard(root.currentItem.path)
        }
        MenuItem {
            text: "Open Containing Folder"
            onTriggered: Notes.revealInFileManager(root.currentItem.path)
        }
        MenuSeparator {}
        MenuItem {
            text: "Move to Trash"
            onTriggered: root.deleteRequested(root.currentItem.path, root.currentItem.title)
        }
    }
}
