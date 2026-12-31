import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import DeskMD 1.0

Rectangle {
    id: root
    required property var theme
    signal openSettingsRequested()
    signal insertImageRequested()
    signal externalFilesDropped(var urls)

    readonly property alias textArea: editor
    readonly property alias markdown: renderer
    readonly property bool findBarVisible: findBarLoader.item ? findBarLoader.item.visible : false

    color: theme.editorBg

    function focusEditor() {
        editor.forceActiveFocus()
    }

    function applySelectionResult(result) {
        if (!result) return
        if (result.start !== undefined && result.end !== undefined) {
            editor.select(result.start, result.end)
        }
        editor.forceActiveFocus()
    }

    function formatBold() { applySelectionResult(renderer.toggleWrap(editor.selectionStart, editor.selectionEnd, "**")) }
    function formatItalic() { applySelectionResult(renderer.toggleWrap(editor.selectionStart, editor.selectionEnd, "*")) }
    function formatStrike() { applySelectionResult(renderer.toggleWrap(editor.selectionStart, editor.selectionEnd, "~~")) }
    function formatInlineCode() { applySelectionResult(renderer.toggleWrap(editor.selectionStart, editor.selectionEnd, "`")) }
    function formatHeading() {
        editor.cursorPosition = renderer.cycleHeading(editor.cursorPosition)
        editor.forceActiveFocus()
    }
    function formatQuote() { applySelectionResult(renderer.toggleLinePrefix(editor.selectionStart, editor.selectionEnd, "> ")) }
    function formatBullet() { applySelectionResult(renderer.toggleLinePrefix(editor.selectionStart, editor.selectionEnd, "- ")) }
    function renumberList() {
        const position = renderer.renumberList(editor.cursorPosition)
        if (position >= 0) editor.cursorPosition = position
        editor.forceActiveFocus()
    }
    function formatTask() { applySelectionResult(renderer.toggleLinePrefix(editor.selectionStart, editor.selectionEnd, "- [ ] ")) }
    function formatLink() { applySelectionResult(renderer.insertLink(editor.selectionStart, editor.selectionEnd)) }
    function formatCodeBlock() { applySelectionResult(renderer.insertCodeBlock(editor.selectionStart, editor.selectionEnd)) }

    function insertImageFromPath(pathOrUrl) {
        const md = Notes.importImage(pathOrUrl)
        if (md !== "") {
            editor.cursorPosition = renderer.insertBlockText(editor.cursorPosition, md)
            editor.forceActiveFocus()
        }
    }

    function smartPaste() {
        if (Notes.hasClipboardImage()) {
            const md = Notes.pasteClipboardImage()
            if (md !== "") {
                editor.cursorPosition = renderer.insertBlockText(editor.cursorPosition, md)
                editor.forceActiveFocus()
                return true
            }
        }
        editor.paste()
        return true
    }

    function openFind(showReplace) {
        if (!findBarLoader.item) {
            findBarLoader.setSource(Qt.resolvedUrl("FindBar.qml"), { theme: root.theme })
        }
        const bar = findBarLoader.item
        if (!bar) return
        bar.openFind(showReplace, editor.selectedText)
        renderer.searchQuery = bar.query
        if (bar.query !== "") jumpToMatch(renderer.findNext(editor.cursorPosition))
    }

    function closeFindBar() {
        if (findBarLoader.item) findBarLoader.item.closeBar()
    }

    property string pendingAnchor: ""
    property string displayedPath: ""
    property int restoreGeneration: 0
    property bool followCaret: false

    function rememberPosition() {
        if (displayedPath !== "" && displayedPath === Notes.currentPath)
            Notes.rememberPosition(editor.cursorPosition, Math.round(editorFlick.contentY))
    }

    function attachDocument() {
        displayedPath = ""
        followCaret = false
        const generation = ++restoreGeneration
        const saved = Notes.readingPosition()
        const fragment = pendingAnchor
        pendingAnchor = ""
        renderer.setDocumentDirectoryQuiet(Notes.currentDirectory)
        Notes.attachEditor(editor.textDocument)
        editor.cursorPosition = Math.min(saved.x, editor.length)
        editorFlick.scrollToY(saved.y)
        // The first layout determines the scroll range. Ignore stale callbacks on rapid switches.
        Qt.callLater(function() {
            if (generation !== restoreGeneration) return
            editorFlick.scrollToY(saved.y)
            displayedPath = Notes.currentPath
            if (fragment !== "") jumpToAnchor(fragment)
            rememberPosition()
        })
    }

    function jumpToAnchor(fragment) {
        const pos = renderer.anchorPosition(fragment)
        if (pos < 0) return false
        editor.cursorPosition = pos
        const rect = editor.positionToRectangle(pos)
        editorFlick.scrollToY(Math.max(0, editor.y + rect.y - 24))
        editor.forceActiveFocus()
        return true
    }

    function openLink(href) {
        const info = Notes.resolveLink(href)
        if (!info || info.kind === "none") return
        if (info.kind === "anchor") {
            jumpToAnchor(info.fragment || "")
            return
        }
        if (info.kind === "markdown") {
            pendingAnchor = info.fragment || ""
            if (Notes.currentPath === info.path) {
                const frag = pendingAnchor
                pendingAnchor = ""
                if (frag !== "") jumpToAnchor(frag)
                return
            }
            if (Notes.openFile(info.path)) {
                editor.forceActiveFocus()
            } else {
                pendingAnchor = ""
            }
            return
        }
        if (info.url && info.url !== "") {
            Qt.openUrlExternally(info.url)
        }
    }

    function jumpToMatch(result) {
        if (!result || !result.found) return
        editor.select(result.start, result.end)
        const rect = editor.positionToRectangle(result.start)
        editorFlick.scrollToY(rect.y - editorFlick.height * 0.35)
    }

    readonly property int cursorLine: renderer.cursorLine
    readonly property int cursorCol: renderer.cursorColumn

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // Error / external-conflict banner
        Rectangle {
            Layout.fillWidth: true
            visible: Notes.error !== "" || Keybindings.error !== ""
            color: root.theme.urgentBg
            implicitHeight: visible ? errorRow.implicitHeight + 16 : 0

            RowLayout {
                id: errorRow
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                anchors.leftMargin: 14
                anchors.rightMargin: 14
                spacing: 10

                Text {
                    Layout.fillWidth: true
                    text: [Notes.error, Keybindings.error].filter(function(m) { return m !== "" }).join("\n")
                    color: root.theme.urgent
                    font.pixelSize: 12
                    wrapMode: Text.Wrap
                }

                Button {
                    visible: Notes.hasConflict
                    text: "Reload from Disk"
                    font.pixelSize: 12
                    onClicked: Notes.reloadConflict()
                }

                Button {
                    visible: Notes.hasConflict
                    text: "Overwrite Disk Copy"
                    font.pixelSize: 12
                    onClicked: Notes.overwriteConflict()
                }
            }

            Rectangle {
                anchors.bottom: parent.bottom
                width: parent.width
                height: 1
                color: Qt.rgba(root.theme.urgent.r, root.theme.urgent.g, root.theme.urgent.b, 0.3)
            }
        }

        // Lazily loaded Inline Find / Replace Bar
        Loader {
            id: findBarLoader
            Layout.fillWidth: true
            Layout.preferredHeight: item ? item.implicitHeight : 0
        }

        Binding {
            target: findBarLoader.item
            property: "matchIndex"
            value: renderer.activeSearchIndex
            when: findBarLoader.item !== null
        }

        Binding {
            target: findBarLoader.item
            property: "matchCount"
            value: renderer.searchMatchCount
            when: findBarLoader.item !== null
        }

        Connections {
            target: findBarLoader.item
            function onQueryChanged() {
                const q = findBarLoader.item.query
                renderer.searchQuery = q
                if (q !== "") root.jumpToMatch(renderer.findNext(editor.cursorPosition))
            }
            function onCaseSensitiveChanged() {
                renderer.searchCaseSensitive = findBarLoader.item.caseSensitive
                if (findBarLoader.item.query !== "") root.jumpToMatch(renderer.findNext(editor.cursorPosition))
            }
            function onFindNextRequested() { root.jumpToMatch(renderer.findNext(-1)) }
            function onFindPreviousRequested() { root.jumpToMatch(renderer.findPrevious(-1)) }
            function onReplaceOneRequested() { root.jumpToMatch(renderer.replaceCurrent(findBarLoader.item.replacement)) }
            function onReplaceAllRequested() { renderer.replaceAll(findBarLoader.item.replacement) }
            function onClosed() {
                renderer.searchQuery = ""
                root.focusEditor()
            }
        }

        // Main editor surface + DropArea
        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true

            DesktopFlickable {
                id: editorFlick
                objectName: "editorFlick"
                onContentYChanged: root.rememberPosition()
                anchors.fill: parent
                contentWidth: width
                contentHeight: Math.max(height, editor.implicitHeight + 64)
                wheelStep: 120
                enableCtrlZoom: true
                onZoomInRequested: Settings.zoomIn()
                onZoomOutRequested: Settings.zoomOut()

                property bool initialLayoutPending: true
                onHeightChanged: if (height > 0 && initialLayoutPending) initialLayoutPending = false

                readonly property real effectiveWidth: (initialLayoutPending && width <= 320)
                    ? Math.max(320, Settings.initialWindowWidth - (Settings.sidebarVisible ? Settings.sidebarWidth + 4 : 0))
                    : width

                readonly property real columnWidth: Settings.readableWidth
                    ? Math.min(820, Math.max(300, effectiveWidth - 56))
                    : Math.max(300, effectiveWidth - 36)

                Item {
                    id: pageContainer
                    width: editorFlick.width
                    height: editorFlick.contentHeight

                    TextArea {
                        id: editor
                        objectName: "noteEditor"
                        width: editorFlick.columnWidth
                        anchors.horizontalCenter: parent.horizontalCenter
                        anchors.top: parent.top
                        anchors.topMargin: 20
                        height: Math.max(editorFlick.height - 40, implicitHeight)
                        enabled: Notes.ready
                        textFormat: TextEdit.PlainText
                        wrapMode: TextEdit.Wrap
                        selectByMouse: true
                        persistentSelection: true
                        color: root.theme.text
                        selectionColor: root.theme.selectionBg
                        selectedTextColor: root.theme.text
                        placeholderText: "Start writing Markdown…"
                        placeholderTextColor: root.theme.subtle
                        font.family: root.theme.fontFamily
                        font.pixelSize: Settings.fontSize
                        leftPadding: 4
                        rightPadding: 8
                        topPadding: 4
                        bottomPadding: 40
                        background: null

                        // Explicit cursor delegate avoids Qt 6's chunked QQuickTextNode bug where the
                        // built-in caret stops painting in long scrolled documents, and guarantees contrast.
                        cursorDelegate: Rectangle {
                            id: editorCursor
                            z: 4
                            width: 2
                            radius: 0.5
                            color: root.theme.text
                            visible: editor.cursorVisible && editor.activeFocus && editor.selectionStart === editor.selectionEnd

                            function resetBlink() {
                                opacity = 1
                                if (visible && Qt.styleHints.cursorFlashTime > 0) cursorBlink.restart()
                                else cursorBlink.stop()
                            }

                            onVisibleChanged: resetBlink()

                            SequentialAnimation {
                                id: cursorBlink
                                loops: Animation.Infinite
                                running: editorCursor.visible && Qt.styleHints.cursorFlashTime > 0
                                PauseAnimation { duration: Math.max(200, Math.round(Qt.styleHints.cursorFlashTime / 2)) }
                                PropertyAction { target: editorCursor; property: "opacity"; value: 0 }
                                PauseAnimation { duration: Math.max(200, Math.round(Qt.styleHints.cursorFlashTime / 2)) }
                                PropertyAction { target: editorCursor; property: "opacity"; value: 1 }
                            }

                            Connections {
                                target: editor
                                function onCursorPositionChanged() { editorCursor.resetBlink() }
                                function onCursorRectangleChanged() { editorCursor.resetBlink() }
                            }
                        }

                        TapHandler {
                            acceptedButtons: Qt.RightButton
                            onTapped: function(eventPoint) {
                                if (!editorMenuLoader.item) {
                                    editorMenuLoader.setSource(Qt.resolvedUrl("EditorMenu.qml"), { editor: editor, theme: root.theme })
                                }
                                if (editorMenuLoader.item) {
                                    editorMenuLoader.item.popup(editor, eventPoint.position.x, eventPoint.position.y)
                                }
                            }
                        }

                        Loader {
                            id: editorMenuLoader
                        }

                        Connections {
                            target: editorMenuLoader.item
                            function onPasteRequested() { root.smartPaste() }
                            function onRenumberRequested() { root.renumberList() }
                            function onInsertImageRequested() { root.insertImageRequested() }
                        }

                        Keys.priority: Keys.BeforeItem
                        Keys.onPressed: function(event) {
                            if ((event.modifiers & Qt.ControlModifier) && !(event.modifiers & Qt.ShiftModifier) && event.key === Qt.Key_V) {
                                if (Notes.hasClipboardImage()) {
                                    root.smartPaste()
                                    event.accepted = true
                                    return
                                }
                            }
                            if (event.key === Qt.Key_Tab || event.key === Qt.Key_Backtab) {
                                const tabPos = renderer.editKey(cursorPosition, selectionStart, selectionEnd, event.key, event.modifiers)
                                if (tabPos >= 0) {
                                    cursorPosition = tabPos
                                    event.accepted = true
                                    return
                                }
                            }
                            if (event.modifiers === Qt.NoModifier || (event.key === Qt.Key_Enter && event.modifiers === Qt.KeypadModifier)) {
                                const pos = renderer.editKey(cursorPosition, selectionStart, selectionEnd, event.key, event.modifiers)
                                if (pos >= 0) {
                                    cursorPosition = pos
                                    event.accepted = true
                                } else if (selectionStart === selectionEnd && (event.key === Qt.Key_Left || event.key === Qt.Key_Right)) {
                                    const direction = event.key === Qt.Key_Left ? -1 : 1
                                    cursorPosition = renderer.moveCursor(cursorPosition + direction, direction)
                                    event.accepted = true
                                } else if (event.key === Qt.Key_Home) {
                                    const start = cursorPosition > 0 ? text.lastIndexOf("\n", cursorPosition - 1) + 1 : 0
                                    cursorPosition = renderer.moveCursor(start, 0)
                                    event.accepted = true
                                }
                            }
                        }

                        Component.onCompleted: root.attachDocument()

                        onCursorRectangleChanged: {
                            // A delayed layout can change the caret rectangle without
                            // moving the caret. Keep the independent reading position.
                            if (!root.followCaret || editorFlick.height <= 0 || !activeFocus) return
                            const topY = y + cursorRectangle.y
                            const bottomY = topY + cursorRectangle.height
                            if (topY < editorFlick.contentY + 24) {
                                editorFlick.scrollToY(topY - 24)
                            } else if (bottomY > editorFlick.contentY + editorFlick.height - 24) {
                                editorFlick.scrollToY(bottomY - editorFlick.height + 24)
                            }
                        }

                        onCursorPositionChanged: {
                            root.followCaret = root.displayedPath !== ""
                            root.rememberPosition()
                            if (!renderer) return
                            if (selectionStart !== selectionEnd) return
                            const position = renderer.taskContentPosition(cursorPosition)
                            if (position !== cursorPosition) cursorPosition = position
                        }

                        Connections {
                            target: Notes
                            function onCurrentChanged() { root.attachDocument() }
                        }

                        MarkdownHighlighter {
                            id: renderer
                            textDocument: editor.textDocument
                            cursorPosition: editor.cursorPosition
                            editorWidth: Math.round(editor.width)
                            loadRemoteImages: Settings.loadRemoteImages
                            mermaidRenderer: Settings.mermaidRenderer
                            rawMode: Notes.currentRawMode
                            darkTheme: root.theme.isDark
                            accent: root.theme.accent
                            boldColor: root.theme.boldText
                            headingColors: root.theme.headingColors
                            muted: root.theme.secondary
                            codeBackground: root.theme.codeBg
                            inlineCodeColor: root.theme.inlineCodeText
                            textColor: root.theme.text
                            surfaceColor: root.theme.surfaceBg
                            editorBackground: root.theme.editorBg
                            windowBackground: root.theme.windowBg
                            codeBorderColor: root.theme.codeBorder
                            fontFamily: root.theme.fontFamily
                            searchHighlight: root.theme.searchBg
                            activeSearchHighlight: root.theme.activeSearchBg
                            fontSize: Settings.fontSize
                        }

                        // Ctrl+Click to open links (heading anchors, relative .md files, or external URLs)
                        TapHandler {
                            acceptedButtons: Qt.LeftButton
                            acceptedModifiers: Qt.ControlModifier
                            gesturePolicy: TapHandler.DragThreshold
                            onTapped: function(eventPoint) {
                                const url = renderer.linkAt(editor.positionAt(eventPoint.position.x, eventPoint.position.y))
                                if (url !== "") root.openLink(url)
                            }
                        }

                        // Typed lightweight Repeaters so bullets/rules/code blocks only allocate 1 item each!
                        Repeater {
                            model: renderer.quotes
                            delegate: Rectangle {
                                id: quoteBox
                                required property var modelData
                                readonly property rect loc: {
                                    editor.contentHeight; editor.width; Settings.fontSize
                                    return editor.positionToRectangle(Math.min(editor.length, modelData.position))
                                }
                                readonly property rect endLoc: {
                                    editor.contentHeight; editor.width; Settings.fontSize
                                    return editor.positionToRectangle(Math.min(editor.length, modelData.endPosition))
                                }
                                readonly property color barColor: {
                                    const k = modelData.alertKind || ""
                                    if (k === "tip") return root.theme.isDark ? "#3fb950" : "#1a7f37"
                                    if (k === "important") return root.theme.isDark ? "#a371f7" : "#8250df"
                                    if (k === "warning") return root.theme.isDark ? "#d29922" : "#9a6700"
                                    if (k === "caution") return root.theme.isDark ? "#f85149" : "#cf222e"
                                    if (k === "note") return root.theme.accent
                                    return Qt.rgba(root.theme.accent.r, root.theme.accent.g, root.theme.accent.b, 0.55)
                                }
                                z: -1
                                x: editor.leftPadding
                                y: loc.y - 2
                                width: Math.max(40, editor.width - x - editor.rightPadding)
                                height: Math.max(loc.height, endLoc.y + endLoc.height - loc.y) + 4
                                radius: root.theme.radius
                                color: modelData.frontMatter
                                    ? Qt.rgba(root.theme.surfaceBg.r, root.theme.surfaceBg.g, root.theme.surfaceBg.b, 0.55)
                                    : (modelData.alertKind || "") !== ""
                                    ? Qt.rgba(barColor.r, barColor.g, barColor.b, root.theme.isDark ? 0.12 : 0.08)
                                    : "transparent"
                                border.width: modelData.frontMatter ? 1 : 0
                                border.color: root.theme.border

                                Rectangle {
                                    visible: !quoteBox.modelData.frontMatter
                                    width: 3
                                    radius: 1.5
                                    anchors.left: parent.left
                                    anchors.top: parent.top
                                    anchors.bottom: parent.bottom
                                    anchors.topMargin: 2
                                    anchors.bottomMargin: 2
                                    color: quoteBox.barColor
                                }

                                Text {
                                    visible: quoteBox.modelData.frontMatter || false
                                    anchors.top: parent.top
                                    anchors.right: parent.right
                                    anchors.topMargin: 4
                                    anchors.rightMargin: 8
                                    text: "YAML"
                                    color: root.theme.subtle
                                    font.family: "monospace"
                                    font.pixelSize: 10
                                }
                            }
                        }

                        Repeater {
                            model: renderer.codeBlocks
                            delegate: Rectangle {
                                required property var modelData
                                readonly property rect loc: {
                                    editor.contentHeight; editor.width; Settings.fontSize
                                    return editor.positionToRectangle(Math.min(editor.length, modelData.position))
                                }
                                readonly property rect endLoc: {
                                    editor.contentHeight; editor.width; Settings.fontSize
                                    return editor.positionToRectangle(Math.min(editor.length, modelData.endPosition))
                                }
                                z: -1
                                x: editor.leftPadding
                                y: loc.y - 3
                                width: Math.max(40, editor.width - x - editor.rightPadding)
                                height: Math.max(loc.height, endLoc.y + endLoc.height - loc.y) + 6
                                color: root.theme.codeBg
                                radius: root.theme.radius
                                border.width: 1
                                border.color: root.theme.codeBorder
                            }
                        }

                        // Compact language badge + Copy button overlay in top-right of each code block
                        Repeater {
                            model: renderer.codeBlocks
                            delegate: Row {
                                id: codeBadgeRow
                                required property var modelData
                                property bool copied: false
                                readonly property rect loc: {
                                    editor.contentHeight; editor.width; Settings.fontSize
                                    return editor.positionToRectangle(Math.min(editor.length, modelData.position))
                                }
                                z: 3
                                spacing: 4
                                x: Math.max(editor.leftPadding + 4, editor.width - editor.rightPadding - width - 6)
                                y: loc.y

                                Timer {
                                    id: copiedReset
                                    interval: 1200
                                    onTriggered: codeBadgeRow.copied = false
                                }

                                Text {
                                    visible: (codeBadgeRow.modelData.language || "") !== ""
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: codeBadgeRow.modelData.language || ""
                                    color: root.theme.subtle
                                    font.family: "monospace"
                                    font.pixelSize: 10
                                }

                                Rectangle {
                                    width: copyLabel.implicitWidth + 10
                                    height: 18
                                    radius: 4
                                    color: copyMouse.containsMouse ? root.theme.hoverBg : "transparent"
                                    border.width: copyMouse.containsMouse || codeBadgeRow.copied ? 1 : 0
                                    border.color: codeBadgeRow.copied ? root.theme.accent : root.theme.codeBorder

                                    Text {
                                        id: copyLabel
                                        anchors.centerIn: parent
                                        text: codeBadgeRow.copied ? "Copied ✓" : "Copy"
                                        color: codeBadgeRow.copied ? root.theme.accent : root.theme.secondary
                                        font.pixelSize: 10
                                    }

                                    MouseArea {
                                        id: copyMouse
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: {
                                            renderer.copyCodeBlock(codeBadgeRow.modelData.position, codeBadgeRow.modelData.endPosition)
                                            codeBadgeRow.copied = true
                                            copiedReset.restart()
                                        }
                                    }
                                }
                            }
                        }

                        Repeater {
                            model: renderer.bullets
                            delegate: Text {
                                required property var modelData
                                readonly property rect loc: {
                                    editor.contentHeight; editor.width; Settings.fontSize
                                    return editor.positionToRectangle(Math.min(editor.length, modelData.position))
                                }
                                z: 2
                                x: editor.leftPadding + (modelData.indent || 0) + 4
                                y: loc.y
                                text: (modelData.level || 0) === 0 ? "•" : ((modelData.level || 0) === 1 ? "◦" : "▪")
                                color: root.theme.accent
                                font: editor.font
                            }
                        }

                        Repeater {
                            model: renderer.rules
                            delegate: Rectangle {
                                required property var modelData
                                readonly property rect loc: {
                                    editor.contentHeight; editor.width; Settings.fontSize
                                    return editor.positionToRectangle(Math.min(editor.length, modelData.position))
                                }
                                z: 2
                                x: loc.x
                                y: loc.y + loc.height / 2
                                width: Math.max(40, editor.width - x - editor.rightPadding)
                                height: 1
                                color: root.theme.border
                            }
                        }

                        Repeater {
                            model: renderer.tasks
                            delegate: Rectangle {
                                id: taskBox
                                required property var modelData
                                readonly property rect loc: {
                                    editor.contentHeight; editor.width; Settings.fontSize
                                    return editor.positionToRectangle(Math.min(editor.length, modelData.position))
                                }
                                z: 2
                                width: Math.max(13, Math.round(editor.font.pixelSize * 0.88))
                                height: width
                                x: editor.leftPadding + (modelData.indent || 0) + 2
                                y: loc.y + (loc.height - height) / 2
                                radius: 3
                                color: modelData.checked ? root.theme.accent : "transparent"
                                border.color: root.theme.accent
                                border.width: 1.5
                                Text {
                                    anchors.centerIn: parent
                                    text: "✓"
                                    visible: taskBox.modelData.checked || false
                                    color: root.theme.accentText
                                    font.family: editor.font.family
                                    font.pixelSize: Math.round(taskBox.height * 0.82)
                                    font.bold: true
                                }
                                MouseArea {
                                    anchors.fill: parent
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: {
                                        editor.forceActiveFocus()
                                        renderer.toggleTask(taskBox.modelData.position)
                                    }
                                }
                            }
                        }

                        Repeater {
                            model: renderer.images
                            delegate: Rectangle {
                                id: imageFrame
                                required property var modelData
                                readonly property rect loc: {
                                    editor.contentHeight; editor.width; Settings.fontSize
                                    return editor.positionToRectangle(Math.min(editor.length, modelData.position))
                                }
                                z: 2
                                x: editor.leftPadding
                                y: loc.y + 4
                                width: modelData.displayWidth
                                height: modelData.displayHeight
                                radius: root.theme.radius
                                color: (modelData.blocked || modelData.loading || modelData.missing)
                                    ? root.theme.surfaceBg : "transparent"
                                border.width: (modelData.blocked || modelData.loading || modelData.missing || modelData.isDiagram || imgMouse.containsMouse) ? 1 : 0
                                border.color: imgMouse.containsMouse ? root.theme.accent
                                    : (modelData.isDiagram ? root.theme.codeBorder : root.theme.border)
                                clip: true

                                Image {
                                    id: inlineImg
                                    anchors.fill: parent
                                    visible: !imageFrame.modelData.blocked
                                        && !imageFrame.modelData.loading
                                        && !imageFrame.modelData.missing
                                        && imageFrame.modelData.url !== ""
                                    source: visible ? imageFrame.modelData.url : ""
                                    cache: false
                                    fillMode: Image.PreserveAspectFit
                                    asynchronous: true
                                    autoTransform: true
                                    smooth: true
                                    mipmap: true
                                    sourceSize.width: visible ? Math.round(imageFrame.modelData.displayWidth * Screen.devicePixelRatio) : 0
                                    sourceSize.height: visible ? Math.round(imageFrame.modelData.displayHeight * Screen.devicePixelRatio) : 0
                                }

                                RowLayout {
                                    anchors.fill: parent
                                    anchors.leftMargin: 10
                                    anchors.rightMargin: 10
                                    visible: !inlineImg.visible
                                    spacing: 8

                                    Text {
                                        Layout.fillWidth: true
                                        elide: Text.ElideRight
                                        font.pixelSize: 12
                                        color: imageFrame.modelData.missing ? root.theme.urgent : root.theme.secondary
                                        text: imageFrame.modelData.blocked
                                            ? "Remote image hidden (" + (imageFrame.modelData.alt || imageFrame.modelData.url) + ") — click to enable in Settings"
                                            : imageFrame.modelData.loading
                                            ? "Loading remote image…"
                                            : "Image not found: " + (imageFrame.modelData.alt || "click to edit path")
                                    }
                                }

                                Rectangle {
                                    visible: inlineImg.visible && imgMouse.containsMouse
                                    anchors.right: parent.right
                                    anchors.bottom: parent.bottom
                                    anchors.margins: 6
                                    radius: 4
                                    color: Qt.rgba(0, 0, 0, 0.65)
                                    implicitWidth: hintText.implicitWidth + 12
                                    implicitHeight: hintText.implicitHeight + 6

                                    Text {
                                        id: hintText
                                        anchors.centerIn: parent
                                        color: "#ffffff"
                                        font.pixelSize: 11
                                        text: imageFrame.modelData.isDiagram
                                            ? "Click to edit diagram · Ctrl+Click to open"
                                            : imageFrame.modelData.href !== ""
                                            ? "Click to edit · Ctrl+Click to open link"
                                            : "Click to edit · Ctrl+Click to open image"
                                    }
                                }

                                MouseArea {
                                    id: imgMouse
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: function(mouse) {
                                        if (imageFrame.modelData.blocked) {
                                            root.openSettingsRequested()
                                            return
                                        }
                                        if (mouse.modifiers & Qt.ControlModifier) {
                                            const target = imageFrame.modelData.href !== ""
                                                ? imageFrame.modelData.href
                                                : imageFrame.modelData.url
                                            if (target !== "") Qt.openUrlExternally(target)
                                            return
                                        }
                                        editor.cursorPosition = imageFrame.modelData.editPosition !== undefined
                                            ? imageFrame.modelData.editPosition
                                            : imageFrame.modelData.position
                                        editor.forceActiveFocus()
                                    }
                                }
                            }
                        }

                        Component {
                            id: tableImageCellComponent
                            Item {
                                id: imgCellRoot
                                readonly property var cellData: parent ? parent.cellData : ({})
                                readonly property int rowPosition: parent ? parent.rowPosition : 0
                                anchors.fill: parent
                                anchors.margins: 6

                                Image {
                                    id: cellImg
                                    visible: !imgCellRoot.cellData.blocked
                                        && !imgCellRoot.cellData.loading
                                        && !imgCellRoot.cellData.missing
                                        && imgCellRoot.cellData.url !== ""
                                    width: Math.min(parent.width, imgCellRoot.cellData.displayWidth || parent.width)
                                    height: Math.min(parent.height, imgCellRoot.cellData.displayHeight || parent.height)
                                    anchors.verticalCenter: parent.verticalCenter
                                    anchors.horizontalCenter: imgCellRoot.cellData.align === "center" ? parent.horizontalCenter : undefined
                                    anchors.left: imgCellRoot.cellData.align === "left" ? parent.left : undefined
                                    anchors.right: imgCellRoot.cellData.align === "right" ? parent.right : undefined
                                    source: visible ? imgCellRoot.cellData.url : ""
                                    cache: false
                                    fillMode: Image.PreserveAspectFit
                                    asynchronous: true
                                    autoTransform: true
                                    smooth: true
                                    mipmap: true
                                    sourceSize.width: visible ? Math.round((imgCellRoot.cellData.displayWidth || 200) * Screen.devicePixelRatio) : 0
                                    sourceSize.height: visible ? Math.round((imgCellRoot.cellData.displayHeight || 150) * Screen.devicePixelRatio) : 0
                                }

                                Text {
                                    visible: !cellImg.visible
                                    anchors.fill: parent
                                    verticalAlignment: Text.AlignVCenter
                                    horizontalAlignment: imgCellRoot.cellData.align === "center" ? Text.AlignHCenter
                                        : imgCellRoot.cellData.align === "right" ? Text.AlignRight : Text.AlignLeft
                                    elide: Text.ElideRight
                                    font.pixelSize: 12
                                    color: imgCellRoot.cellData.missing ? root.theme.urgent : root.theme.secondary
                                    text: imgCellRoot.cellData.blocked ? "Remote image hidden"
                                        : imgCellRoot.cellData.loading ? "Loading…"
                                        : "Image not found: " + (imgCellRoot.cellData.alt || "")
                                }

                                Rectangle {
                                    visible: cellImg.visible && cellImgMouse.containsMouse
                                    anchors.right: parent.right
                                    anchors.bottom: parent.bottom
                                    anchors.margins: 4
                                    radius: 4
                                    color: Qt.rgba(0, 0, 0, 0.65)
                                    implicitWidth: cellHint.implicitWidth + 10
                                    implicitHeight: cellHint.implicitHeight + 4

                                    Text {
                                        id: cellHint
                                        anchors.centerIn: parent
                                        color: "#ffffff"
                                        font.pixelSize: 10
                                        text: imgCellRoot.cellData.href !== ""
                                            ? "Click to edit · Ctrl+Click link"
                                            : "Click to edit · Ctrl+Click image"
                                    }
                                }

                                MouseArea {
                                    id: cellImgMouse
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: function(mouse) {
                                        if (imgCellRoot.cellData.blocked) {
                                            root.openSettingsRequested()
                                            return
                                        }
                                        if (mouse.modifiers & Qt.ControlModifier) {
                                            const target = imgCellRoot.cellData.href !== ""
                                                ? imgCellRoot.cellData.href
                                                : imgCellRoot.cellData.url
                                            if (target !== "") Qt.openUrlExternally(target)
                                            return
                                        }
                                        editor.cursorPosition = imgCellRoot.rowPosition + imgCellRoot.cellData.offset
                                        editor.forceActiveFocus()
                                    }
                                }
                            }
                        }

                        Repeater {
                            model: renderer.tableRows
                            delegate: Loader {
                                id: tableRowLoader
                                required property var modelData
                                readonly property rect loc: {
                                    editor.contentHeight; editor.width; Settings.fontSize
                                    return editor.positionToRectangle(Math.min(editor.length, modelData.position))
                                }
                                z: 2
                                x: editor.leftPadding
                                y: loc.y
                                width: modelData.tableWidth
                                height: modelData.rowHeight
                                active: editorFlick.height > 0
                                    && (editor.y + y + height) >= editorFlick.contentY - 300
                                    && (editor.y + y) <= editorFlick.contentY + editorFlick.height + 300

                                sourceComponent: Rectangle {
                                    color: tableRowLoader.modelData.isHeader ? root.theme.surfaceBg : "transparent"
                                    border.width: 1
                                    border.color: root.theme.border

                                    Row {
                                        anchors.fill: parent

                                        Repeater {
                                            model: tableRowLoader.modelData.cells
                                            delegate: Item {
                                                id: cellItem
                                                required property var modelData
                                                required property int index
                                                width: tableRowLoader.width / Math.max(1, tableRowLoader.modelData.cells.length)
                                                height: tableRowLoader.height

                                                Rectangle {
                                                    visible: cellItem.index > 0
                                                    anchors.left: parent.left
                                                    anchors.top: parent.top
                                                    anchors.bottom: parent.bottom
                                                    width: 1
                                                    color: root.theme.border
                                                }

                                                Text {
                                                    visible: cellItem.modelData.kind !== "image"
                                                    anchors.fill: parent
                                                    anchors.leftMargin: 8
                                                    anchors.rightMargin: 8
                                                    anchors.topMargin: 4
                                                    anchors.bottomMargin: 4
                                                    verticalAlignment: Text.AlignVCenter
                                                    horizontalAlignment: cellItem.modelData.align === "center" ? Text.AlignHCenter
                                                        : cellItem.modelData.align === "right" ? Text.AlignRight : Text.AlignLeft
                                                    textFormat: Text.RichText
                                                    text: visible ? (cellItem.modelData.html || "") : ""
                                                    color: root.theme.text
                                                    font.family: editor.font.family
                                                    font.pixelSize: Math.max(12, editor.font.pixelSize - 1)
                                                    font.bold: tableRowLoader.modelData.isHeader || false
                                                    wrapMode: Text.Wrap
                                                    onLinkActivated: function(link) {
                                                        root.openLink(link)
                                                    }

                                                    MouseArea {
                                                        anchors.fill: parent
                                                        acceptedButtons: Qt.LeftButton
                                                        propagateComposedEvents: true
                                                        onClicked: function(mouse) {
                                                            if (parent.linkAt(mouse.x, mouse.y) !== "") {
                                                                mouse.accepted = false
                                                                return
                                                            }
                                                            editor.cursorPosition = tableRowLoader.modelData.position + cellItem.modelData.offset
                                                            editor.forceActiveFocus()
                                                        }
                                                    }
                                                }

                                                Loader {
                                                    anchors.fill: parent
                                                    active: cellItem.modelData.kind === "image"
                                                    readonly property var cellData: cellItem.modelData
                                                    readonly property int rowPosition: tableRowLoader.modelData.position
                                                    sourceComponent: tableImageCellComponent
                                                }
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }

            // Unobtrusive per-file Rendered/Raw switch (ON = rendered Markdown, OFF = raw plain text)
            Item {
                id: rawModeToggle
                visible: Notes.ready
                anchors.top: parent.top
                anchors.right: parent.right
                anchors.topMargin: 10
                anchors.rightMargin: 18
                width: 34
                height: 18
                z: 10
                opacity: rawToggleMouse.containsMouse ? 1.0 : 0.40

                Behavior on opacity {
                    NumberAnimation { duration: 140; easing.type: Easing.OutCubic }
                }

                readonly property bool renderedOn: !Notes.currentRawMode

                Rectangle {
                    anchors.fill: parent
                    radius: height / 2
                    color: rawModeToggle.renderedOn ? root.theme.accent : root.theme.surfaceBg
                    border.width: 1
                    border.color: rawModeToggle.renderedOn ? root.theme.accent : root.theme.border

                    Behavior on color { ColorAnimation { duration: 140 } }

                    Rectangle {
                        width: 12
                        height: 12
                        radius: 6
                        anchors.verticalCenter: parent.verticalCenter
                        x: rawModeToggle.renderedOn ? parent.width - width - 3 : 3
                        color: rawModeToggle.renderedOn ? root.theme.accentText : root.theme.secondary

                        Behavior on x {
                            NumberAnimation { duration: 140; easing.type: Easing.OutCubic }
                        }
                    }
                }

                MouseArea {
                    id: rawToggleMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: {
                        Notes.toggleCurrentRawMode()
                        editor.forceActiveFocus()
                    }
                }

                ToolTip.visible: rawToggleMouse.containsMouse
                ToolTip.delay: 350
                ToolTip.text: rawModeToggle.renderedOn
                    ? "Markdown rendering on (Ctrl+Shift+M for raw plain text)"
                    : "Raw plain text (Ctrl+Shift+M for Markdown rendering)"
            }

            // Drag & drop files (Markdown files open in sidebar; images import into assets/)
            DropArea {
                id: dropZone
                anchors.fill: parent
                onEntered: function(drag) {
                    if (drag.hasUrls) drag.accept(Qt.CopyAction)
                }
                onDropped: function(drop) {
                    if (!drop.hasUrls) return
                    const mdUrls = []
                    for (let i = 0; i < drop.urls.length; ++i) {
                        const s = drop.urls[i].toString()
                        if (/\.(png|jpe?g|gif|webp|svg|bmp)$/i.test(s)) {
                            root.insertImageFromPath(s)
                        } else {
                            mdUrls.push(s)
                        }
                    }
                    if (mdUrls.length > 0) root.externalFilesDropped(mdUrls)
                }
            }

            Rectangle {
                anchors.fill: parent
                visible: dropZone.containsDrag
                color: Qt.rgba(root.theme.accent.r, root.theme.accent.g, root.theme.accent.b, 0.12)
                border.color: root.theme.accent
                border.width: 2
                radius: root.theme.radius
                anchors.margins: 8

                Text {
                    anchors.centerIn: parent
                    text: "Drop Markdown files to open, or images to insert"
                    color: root.theme.accent
                    font.pixelSize: 15
                    font.bold: true
                }
            }
        }

        // Status footer
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 28
            color: root.theme.toolbarBg

            Rectangle {
                anchors.top: parent.top
                width: parent.width
                height: 1
                color: root.theme.border
            }

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 12
                anchors.rightMargin: 12
                spacing: 14

                Text {
                    id: pathLabel
                    Layout.fillWidth: true
                    elide: Text.ElideMiddle
                    color: root.theme.secondary
                    font.pixelSize: 11
                    text: Notes.ready ? Notes.currentPath : "No document open"

                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: if (Notes.currentPath !== "") Notes.copyPathToClipboard(Notes.currentPath)
                    }
                    ToolTip.visible: pathHover.hovered && Notes.currentPath !== ""
                    ToolTip.text: "Click to copy path"
                    HoverHandler { id: pathHover }
                }

                Text {
                    visible: Notes.ready
                    color: root.theme.secondary
                    font.pixelSize: 11
                    text: "Ln " + root.cursorLine + ", Col " + root.cursorCol
                }

                Text {
                    visible: Notes.ready
                    color: root.theme.secondary
                    font.pixelSize: 11
                    text: Notes.wordCount + " words · " + Notes.charCount + " chars"
                }

                Text {
                    color: Notes.error !== "" ? root.theme.urgent : root.theme.secondary
                    font.pixelSize: 11
                    font.bold: Notes.hasConflict
                    text: Notes.hasConflict ? "Conflict"
                        : Notes.error !== "" ? "Save error"
                        : Notes.dirty ? "Saving…"
                        : "Saved"
                }
            }
        }
    }
}
