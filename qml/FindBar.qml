import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: root
    required property var theme
    property bool replaceVisible: false
    property int matchIndex: -1
    property int matchCount: 0
    property alias query: findInput.text
    property alias replacement: replaceInput.text
    property bool caseSensitive: false

    signal findNextRequested()
    signal findPreviousRequested()
    signal replaceOneRequested()
    signal replaceAllRequested()
    signal closed()

    visible: false
    color: theme.surfaceBg
    implicitHeight: visible ? contentCol.implicitHeight + 14 : 0
    clip: true

    function openFind(showReplace, initialQuery) {
        replaceVisible = showReplace
        if (initialQuery && initialQuery.indexOf("\n") === -1) {
            findInput.text = initialQuery
        }
        visible = true
        findInput.forceActiveFocus()
        findInput.selectAll()
    }

    function closeBar() {
        visible = false
        closed()
    }

    Rectangle {
        anchors.bottom: parent.bottom
        width: parent.width
        height: 1
        color: root.theme.border
    }

    ColumnLayout {
        id: contentCol
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        anchors.leftMargin: 12
        anchors.rightMargin: 12
        spacing: 6

        RowLayout {
            Layout.fillWidth: true
            spacing: 6

            IconButton {
                theme: root.theme
                labelText: root.replaceVisible ? "▾" : "▸"
                tooltipText: "Toggle replace"
                onClicked: root.replaceVisible = !root.replaceVisible
            }

            TextField {
                id: findInput
                Layout.fillWidth: true
                Layout.maximumWidth: 320
                placeholderText: "Find in document…"
                font.pixelSize: 13
                selectByMouse: true
                Keys.onReturnPressed: function(event) {
                    if (event.modifiers & Qt.ShiftModifier) root.findPreviousRequested()
                    else root.findNextRequested()
                }
                Keys.onEscapePressed: root.closeBar()
            }

            Text {
                text: findInput.text === "" ? ""
                    : root.matchCount === 0 ? "No matches"
                    : (root.matchIndex + 1) + " / " + root.matchCount
                color: root.matchCount === 0 && findInput.text !== "" ? root.theme.urgent : root.theme.secondary
                font.pixelSize: 12
                Layout.preferredWidth: 74
                horizontalAlignment: Text.AlignHCenter
            }

            IconButton {
                theme: root.theme
                labelText: "Aa"
                tooltipText: "Match case"
                active: root.caseSensitive
                onClicked: root.caseSensitive = !root.caseSensitive
            }

            IconButton {
                theme: root.theme
                labelText: "↑"
                tooltipText: "Previous match (Shift+Enter)"
                enabled: root.matchCount > 0
                onClicked: root.findPreviousRequested()
            }

            IconButton {
                theme: root.theme
                labelText: "↓"
                tooltipText: "Next match (Enter)"
                enabled: root.matchCount > 0
                onClicked: root.findNextRequested()
            }

            Item { Layout.fillWidth: true }

            IconButton {
                theme: root.theme
                labelText: "✕"
                tooltipText: "Close find bar (Esc)"
                onClicked: root.closeBar()
            }
        }

        RowLayout {
            Layout.fillWidth: true
            visible: root.replaceVisible
            spacing: 6

            Item { Layout.preferredWidth: 28 }

            TextField {
                id: replaceInput
                Layout.fillWidth: true
                Layout.maximumWidth: 320
                placeholderText: "Replace with…"
                font.pixelSize: 13
                selectByMouse: true
                Keys.onReturnPressed: root.replaceOneRequested()
                Keys.onEscapePressed: root.closeBar()
            }

            Button {
                text: "Replace"
                enabled: root.matchCount > 0
                font.pixelSize: 12
                onClicked: root.replaceOneRequested()
            }

            Button {
                text: "Replace All"
                enabled: root.matchCount > 0
                font.pixelSize: 12
                onClicked: root.replaceAllRequested()
            }

            Item { Layout.fillWidth: true }
        }
    }
}
