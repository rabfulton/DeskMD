import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ApplicationWindow {
    id: window
    width: Settings.initialWindowWidth
    height: Settings.initialWindowHeight
    minimumWidth: 560
    minimumHeight: 400
    title: (Notes.dirty ? "• " : "") + (Notes.ready ? Notes.currentTitle + " — DeskMD" : "DeskMD")
    color: appTheme.windowBg
    palette.window: appTheme.windowBg
    palette.windowText: appTheme.text
    palette.base: appTheme.editorBg
    palette.alternateBase: appTheme.surfaceBg
    palette.text: appTheme.text
    palette.button: appTheme.surfaceBg
    palette.buttonText: appTheme.text
    palette.highlight: appTheme.accent
    palette.highlightedText: appTheme.accentText
    palette.link: appTheme.accent
    palette.toolTipBase: appTheme.surfaceBg
    palette.toolTipText: appTheme.text
    palette.placeholderText: appTheme.subtle
    palette.mid: appTheme.border
    palette.dark: appTheme.isDark ? Qt.darker(appTheme.surfaceBg, 1.45) : Qt.darker(appTheme.surfaceBg, 1.25)
    palette.light: appTheme.isDark ? Qt.lighter(appTheme.surfaceBg, 1.35) : "#ffffff"

    Theme {
        id: appTheme
    }

    onClosing: function(close) {
        Settings.saveWindow(window)
        if (sidebar.visible) Settings.sidebarWidth = Math.round(sidebar.width)
        Notes.saveAll()
    }

    function ensureFileDialogs() {
        if (!fileDialogsLoader.item) {
            fileDialogsLoader.setSource(Qt.resolvedUrl("FileDialogs.qml"))
        }
        return fileDialogsLoader.item
    }

    function openSettingsDialog() {
        if (!settingsDialogLoader.item) {
            settingsDialogLoader.setSource(Qt.resolvedUrl("SettingsDialog.qml"), { theme: appTheme })
        }
        if (settingsDialogLoader.item) settingsDialogLoader.item.open()
    }

    function openRenameDialog(path, currentName) {
        if (!renameDialogLoader.item) {
            renameDialogLoader.setSource(Qt.resolvedUrl("RenameDialog.qml"), { theme: appTheme })
        }
        if (renameDialogLoader.item) renameDialogLoader.item.openFor(path, currentName)
    }

    function requestDelete(path, title) {
        if (!Settings.confirmDelete) {
            Notes.deleteNote(path)
            editorPane.focusEditor()
            return
        }
        if (!confirmDialogLoader.item) {
            confirmDialogLoader.setSource(Qt.resolvedUrl("ConfirmDialog.qml"), { theme: appTheme })
        }
        if (confirmDialogLoader.item) confirmDialogLoader.item.openFor(path, title)
    }

    function handleGlobalKey(event) {
        if ((settingsDialogLoader.item && settingsDialogLoader.item.opened)
            || (renameDialogLoader.item && renameDialogLoader.item.opened)
            || (confirmDialogLoader.item && confirmDialogLoader.item.opened)) return false

        if (event.key === Qt.Key_Escape) {
            if (editorPane.findBarVisible) {
                editorPane.closeFindBar()
                return true
            }
            return false
        }
        if (Keybindings.matches("new_note", event.key, event.modifiers)) {
            Notes.newNote()
            editorPane.focusEditor()
            return true
        }
        if (Keybindings.matches("open_file", event.key, event.modifiers)) {
            ensureFileDialogs().openFile()
            return true
        }
        if (Keybindings.matches("close_file", event.key, event.modifiers)) {
            if (Notes.currentIsExternal) {
                Notes.closeCurrent(false)
                editorPane.focusEditor()
                return true
            }
            return false
        }
        if (Keybindings.matches("save", event.key, event.modifiers)) {
            Notes.save()
            return true
        }
        if (Keybindings.matches("find", event.key, event.modifiers)) {
            editorPane.openFind(false)
            return true
        }
        if (Keybindings.matches("replace", event.key, event.modifiers)) {
            editorPane.openFind(true)
            return true
        }
        if (Keybindings.matches("toggle_sidebar", event.key, event.modifiers) || event.key === Qt.Key_F9) {
            Settings.sidebarVisible = !Settings.sidebarVisible
            return true
        }
        if (Keybindings.matches("toggle_raw", event.key, event.modifiers)) {
            Notes.toggleCurrentRawMode()
            editorPane.focusEditor()
            return true
        }
        if (Keybindings.matches("older_note", event.key, event.modifiers)) {
            Notes.navigate(-1)
            editorPane.focusEditor()
            return true
        }
        if (Keybindings.matches("newer_note", event.key, event.modifiers)) {
            Notes.navigate(1)
            editorPane.focusEditor()
            return true
        }
        if (Keybindings.matches("settings", event.key, event.modifiers)) {
            openSettingsDialog()
            return true
        }
        if (Keybindings.matches("delete_note", event.key, event.modifiers)) {
            if (Notes.ready && !Notes.currentIsExternal) {
                requestDelete(Notes.currentPath, Notes.currentTitle)
                return true
            }
            return false
        }
        if (Keybindings.matches("bold", event.key, event.modifiers)) {
            editorPane.formatBold()
            return true
        }
        if (Keybindings.matches("italic", event.key, event.modifiers)) {
            editorPane.formatItalic()
            return true
        }
        if (Keybindings.matches("link", event.key, event.modifiers)) {
            editorPane.formatLink()
            return true
        }
        if (Keybindings.matches("inline_code", event.key, event.modifiers)) {
            editorPane.formatInlineCode()
            return true
        }
        if (Keybindings.matches("strikethrough", event.key, event.modifiers)) {
            editorPane.formatStrike()
            return true
        }
        if (Keybindings.matches("renumber_list", event.key, event.modifiers)) {
            editorPane.renumberList()
            return true
        }
        if (Keybindings.matches("toggle_task", event.key, event.modifiers)) {
            editorPane.formatTask()
            return true
        }
        if (Keybindings.matches("zoom_in", event.key, event.modifiers)
            || ((event.modifiers & Qt.ControlModifier) && event.key === Qt.Key_Plus)) {
            Settings.zoomIn()
            return true
        }
        if (Keybindings.matches("zoom_out", event.key, event.modifiers)) {
            Settings.zoomOut()
            return true
        }
        if (Keybindings.matches("zoom_reset", event.key, event.modifiers)) {
            Settings.resetZoom()
            return true
        }
        if (event.key === Qt.Key_F3) {
            if (editorPane.findBarVisible) {
                if (event.modifiers & Qt.ShiftModifier) editorPane.jumpToMatch(editorPane.markdown.findPrevious(-1))
                else editorPane.jumpToMatch(editorPane.markdown.findNext(-1))
                return true
            }
        }
        return false
    }

    Item {
        id: rootScope
        anchors.fill: parent
        Keys.priority: Keys.BeforeItem
        Keys.onPressed: function(event) {
            if (window.handleGlobalKey(event)) event.accepted = true
        }

        ColumnLayout {
            anchors.fill: parent
            spacing: 0

            // Top desktop toolbar
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 40
                color: appTheme.toolbarBg

                Rectangle {
                    anchors.bottom: parent.bottom
                    width: parent.width
                    height: 1
                    color: appTheme.border
                }

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 8
                    anchors.rightMargin: 8
                    spacing: 4

                    IconButton {
                        theme: appTheme
                        labelText: "☰"
                        active: Settings.sidebarVisible
                        tooltipText: "Toggle sidebar (Ctrl+\\ or F9)"
                        onClicked: Settings.sidebarVisible = !Settings.sidebarVisible
                    }

                    IconButton {
                        theme: appTheme
                        labelText: "+ Note"
                        tooltipText: "New note in notes folder (Ctrl+N)"
                        onClicked: {
                            Notes.newNote()
                            editorPane.focusEditor()
                        }
                    }

                    IconButton {
                        theme: appTheme
                        labelText: "Open…"
                        tooltipText: "Open external Markdown file (Ctrl+O)"
                        onClicked: window.ensureFileDialogs().openFile()
                    }

                    Rectangle {
                        visible: Settings.showToolbar
                        width: 1
                        height: 18
                        color: appTheme.border
                        Layout.leftMargin: 4
                        Layout.rightMargin: 4
                    }

                    // Formatting actions
                    RowLayout {
                        visible: Settings.showToolbar
                        spacing: 2

                        IconButton {
                            theme: appTheme
                            labelText: "H"
                            boldLabel: true
                            tooltipText: "Cycle heading (H1 / H2 / H3)"
                            onClicked: editorPane.formatHeading()
                        }
                        IconButton {
                            theme: appTheme
                            labelText: "B"
                            boldLabel: true
                            tooltipText: "Bold (Ctrl+B)"
                            onClicked: editorPane.formatBold()
                        }
                        IconButton {
                            theme: appTheme
                            labelText: "I"
                            italicLabel: true
                            tooltipText: "Italic (Ctrl+I)"
                            onClicked: editorPane.formatItalic()
                        }
                        IconButton {
                            theme: appTheme
                            labelText: "S"
                            tooltipText: "Strikethrough (Ctrl+Shift+X)"
                            onClicked: editorPane.formatStrike()
                        }
                        IconButton {
                            theme: appTheme
                            labelText: "</>"
                            monoLabel: true
                            tooltipText: "Inline code (Ctrl+E)"
                            onClicked: editorPane.formatInlineCode()
                        }
                        IconButton {
                            theme: appTheme
                            labelText: "```"
                            monoLabel: true
                            tooltipText: "Code block"
                            onClicked: editorPane.formatCodeBlock()
                        }
                        IconButton {
                            theme: appTheme
                            labelText: "❝"
                            tooltipText: "Blockquote"
                            onClicked: editorPane.formatQuote()
                        }
                        IconButton {
                            theme: appTheme
                            labelText: "•"
                            tooltipText: "Bullet list"
                            onClicked: editorPane.formatBullet()
                        }
                        IconButton {
                            theme: appTheme
                            labelText: "☑"
                            tooltipText: "Task checkbox (Ctrl+Shift+T)"
                            onClicked: editorPane.formatTask()
                        }
                        IconButton {
                            theme: appTheme
                            labelText: "Link"
                            tooltipText: "Insert link (Ctrl+K)"
                            onClicked: editorPane.formatLink()
                        }
                        IconButton {
                            theme: appTheme
                            labelText: "Image"
                            tooltipText: "Insert image from disk"
                            onClicked: window.ensureFileDialogs().insertImage()
                        }
                    }

                    Item { Layout.fillWidth: true }

                    IconButton {
                        theme: appTheme
                        labelText: "Find"
                        active: editorPane.findBarVisible
                        tooltipText: "Find & Replace (Ctrl+F / Ctrl+H)"
                        onClicked: editorPane.openFind(false)
                    }

                    IconButton {
                        theme: appTheme
                        labelText: "Save As…"
                        enabled: Notes.ready
                        tooltipText: "Save a copy to another file"
                        onClicked: window.ensureFileDialogs().saveAs()
                    }

                    IconButton {
                        theme: appTheme
                        labelText: "⚙"
                        tooltipText: "Settings (Ctrl+,)"
                        onClicked: window.openSettingsDialog()
                    }
                }
            }

            // Main SplitView: Collapsible Sidebar + Editor
            SplitView {
                id: splitView
                Layout.fillWidth: true
                Layout.fillHeight: true
                orientation: Qt.Horizontal

                handle: Rectangle {
                    implicitWidth: 4
                    color: SplitHandle.pressed || SplitHandle.hovered ? appTheme.accent : "transparent"
                    opacity: SplitHandle.pressed || SplitHandle.hovered ? 0.45 : 1.0
                }

                Sidebar {
                    id: sidebar
                    theme: appTheme
                    visible: Settings.sidebarVisible
                    SplitView.preferredWidth: Settings.sidebarWidth
                    SplitView.minimumWidth: 180
                    SplitView.maximumWidth: 520
                    onOpenFileRequested: window.ensureFileDialogs().openFile()
                    onNewNoteRequested: {
                        Notes.newNote()
                        editorPane.focusEditor()
                    }
                    onRenameRequested: function(path, currentName) {
                        window.openRenameDialog(path, currentName)
                    }
                    onDeleteRequested: function(path, title) {
                        window.requestDelete(path, title)
                    }
                    onNoteSelected: editorPane.focusEditor()
                }

                EditorPane {
                    id: editorPane
                    theme: appTheme
                    SplitView.fillWidth: true
                    SplitView.minimumWidth: 320
                    onOpenSettingsRequested: window.openSettingsDialog()
                    onInsertImageRequested: window.ensureFileDialogs().insertImage()
                    onExternalFilesDropped: function(urls) {
                        for (let i = 0; i < urls.length; ++i) {
                            Notes.openFile(urls[i])
                        }
                        editorPane.focusEditor()
                    }
                }
            }
        }
    }

    // Lazily loaded Native File / Folder Dialogs (avoids loading QtQuick.Dialogs on startup)
    Loader {
        id: fileDialogsLoader
    }

    Connections {
        target: fileDialogsLoader.item
        function onOpenFileAccepted(url) {
            Notes.openFile(url)
            editorPane.focusEditor()
        }
        function onSaveAsAccepted(url) {
            Notes.saveAs(url)
            editorPane.focusEditor()
        }
        function onInsertImageAccepted(url) {
            editorPane.insertImageFromPath(url)
        }
        function onNotesFolderAccepted(url) {
            Settings.notesDirectory = url
        }
    }

    // Lazily loaded QML Dialogs (only instantiated on first open)
    Loader {
        id: settingsDialogLoader
        anchors.fill: parent
    }

    Connections {
        target: settingsDialogLoader.item
        function onBrowseNotesFolderRequested() {
            window.ensureFileDialogs().browseNotesFolder()
        }
        function onClosed() {
            editorPane.focusEditor()
        }
    }

    Loader {
        id: renameDialogLoader
        anchors.fill: parent
    }

    Connections {
        target: renameDialogLoader.item
        function onRenameConfirmed(path, newName) {
            Notes.renameNote(path, newName)
            editorPane.focusEditor()
        }
    }

    Loader {
        id: confirmDialogLoader
        anchors.fill: parent
    }

    Connections {
        target: confirmDialogLoader.item
        function onConfirmed(path) {
            Notes.deleteNote(path)
            editorPane.focusEditor()
        }
    }

    Component.onCompleted: {
        Settings.restoreWindow(window)
        window.visible = true
        editorPane.focusEditor()
    }
}
