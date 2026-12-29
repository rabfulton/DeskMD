import QtQuick
import QtQuick.Controls

Menu {
    id: root
    required property var editor
    required property var theme
    signal pasteRequested()
    signal renumberRequested()
    signal insertImageRequested()

    MenuItem {
        text: "Undo"
        enabled: root.editor.canUndo
        onTriggered: root.editor.undo()
    }
    MenuItem {
        text: "Redo"
        enabled: root.editor.canRedo
        onTriggered: root.editor.redo()
    }
    MenuSeparator {}
    MenuItem {
        text: "Cut"
        enabled: root.editor.selectedText !== ""
        onTriggered: root.editor.cut()
    }
    MenuItem {
        text: "Copy"
        enabled: root.editor.selectedText !== ""
        onTriggered: root.editor.copy()
    }
    MenuItem {
        text: Notes.hasClipboardImage() ? "Paste Image" : "Paste"
        enabled: root.editor.canPaste || Notes.hasClipboardImage()
        onTriggered: root.pasteRequested()
    }
    MenuItem {
        text: "Select All"
        enabled: root.editor.length > 0
        onTriggered: root.editor.selectAll()
    }
    MenuSeparator {}
    MenuItem {
        text: "Renumber List"
        enabled: !Notes.currentRawMode
        onTriggered: root.renumberRequested()
    }
    MenuItem {
        text: "Insert Image…"
        onTriggered: root.insertImageRequested()
    }
}
