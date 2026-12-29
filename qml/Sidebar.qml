import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: root
    required property var theme
    signal openFileRequested()
    signal newNoteRequested()
    signal renameRequested(string path, string currentName)
    signal deleteRequested(string path, string title)
    signal noteSelected()

    color: theme.sidebarBg

    function focusFilter() {
        filterField.forceActiveFocus()
        filterField.selectAll()
    }

    Rectangle {
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        width: 1
        color: root.theme.border
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.rightMargin: 1
        spacing: 0

        // Filter bar
        Item {
            Layout.fillWidth: true
            Layout.preferredHeight: 44

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 10
                anchors.rightMargin: 10
                spacing: 6

                TextField {
                    id: filterField
                    Layout.fillWidth: true
                    placeholderText: "Filter notes & files…"
                    font.pixelSize: 13
                    selectByMouse: true
                    text: Notes.filterText
                    onTextChanged: Notes.filterText = text
                    Keys.onEscapePressed: {
                        text = ""
                        root.noteSelected()
                    }
                    rightPadding: clearBtn.visible ? 26 : 8

                    IconButton {
                        id: clearBtn
                        theme: root.theme
                        visible: filterField.text !== ""
                        anchors.right: parent.right
                        anchors.rightMargin: 2
                        anchors.verticalCenter: parent.verticalCenter
                        minWidth: 22
                        buttonHeight: 22
                        labelText: "✕"
                        tooltipText: "Clear filter"
                        onClicked: filterField.text = ""
                    }
                }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            height: 1
            color: root.theme.border
        }

        DesktopFlickable {
            id: listFlick
            objectName: "sidebarFlick"
            Layout.fillWidth: true
            Layout.fillHeight: true
            contentWidth: width
            contentHeight: listColumn.implicitHeight + 16
            wheelStep: 90

            ColumnLayout {
                id: listColumn
                objectName: "sidebarRows"
                width: listFlick.width
                spacing: 2

                // --- OPEN FILES SECTION (External project markdowns) ---
                Item {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 30
                    visible: openRows.count > 0

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 12
                        anchors.rightMargin: 8
                        spacing: 6

                        Text {
                            text: "OPEN FILES"
                            color: root.theme.secondary
                            font.pixelSize: 11
                            font.bold: true
                            font.letterSpacing: 0.7
                            Layout.fillWidth: true
                        }

                        IconButton {
                            theme: root.theme
                            labelText: "+"
                            minWidth: 22
                            buttonHeight: 22
                            tooltipText: "Open Markdown file (Ctrl+O)"
                            onClicked: root.openFileRequested()
                        }
                    }
                }

                Repeater {
                    id: openRows
                    model: root.visible ? Notes.openFiles : []
                    delegate: Loader {
                        id: openRow
                        required property var modelData
                        Layout.fillWidth: true
                        Layout.preferredHeight: 50
                        Layout.leftMargin: 6
                        Layout.rightMargin: 6

                        // Keep only visible cards and a small scrolling buffer alive.
                        active: y > 0 && y < listFlick.contentY + listFlick.height + 100
                            && y + height > listFlick.contentY - 100
                        sourceComponent: Rectangle {
                            id: openCard
                            radius: root.theme.radius
                            color: openRow.modelData.active ? root.theme.activeBg
                                : rowHover.hovered ? root.theme.hoverBg : "transparent"

                            HoverHandler {
                                id: rowHover
                            }

                            Rectangle {
                                visible: openRow.modelData.active
                                width: 3
                                height: parent.height - 14
                                anchors.left: parent.left
                                anchors.leftMargin: 2
                                anchors.verticalCenter: parent.verticalCenter
                                radius: 1.5
                                color: root.theme.accent
                            }

                            MouseArea {
                                id: openHover
                                anchors.fill: parent
                                acceptedButtons: Qt.LeftButton | Qt.RightButton
                                onClicked: function(mouse) {
                                    if (mouse.button === Qt.RightButton) {
                                        openItemMenu.popup()
                                    } else {
                                        Notes.selectPath(openRow.modelData.path)
                                        root.noteSelected()
                                    }
                                }
                            }

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 10
                                anchors.rightMargin: 6
                                spacing: 4

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 2

                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 5

                                        Text {
                                            text: openRow.modelData.title
                                            color: openRow.modelData.missing ? root.theme.urgent : root.theme.text
                                            font.pixelSize: 13
                                            font.bold: openRow.modelData.active
                                            elide: Text.ElideRight
                                            Layout.fillWidth: true
                                        }

                                        Rectangle {
                                            visible: openRow.modelData.dirty
                                            width: 7
                                            height: 7
                                            radius: 3.5
                                            color: root.theme.accent
                                        }
                                    }

                                    Text {
                                        text: openRow.modelData.missing
                                            ? "Missing · " + openRow.modelData.folder
                                            : openRow.modelData.name + " · " + openRow.modelData.folder
                                        color: openRow.modelData.missing ? root.theme.urgent : root.theme.secondary
                                        font.pixelSize: 11
                                        elide: Text.ElideMiddle
                                        Layout.fillWidth: true
                                    }
                                }

                                IconButton {
                                    id: closeOpenBtn
                                    theme: root.theme
                                    visible: rowHover.hovered || closeOpenBtn.hovered || openRow.modelData.active || openRow.modelData.missing
                                    danger: openRow.modelData.missing
                                    labelText: "✕"
                                    minWidth: 22
                                    buttonHeight: 22
                                    tooltipText: openRow.modelData.missing ? "Remove missing file from sidebar" : "Close file (keeps file on disk)"
                                    onClicked: Notes.closeOpenFile(openRow.modelData.path, openRow.modelData.missing)
                                }
                            }

                            Menu {
                                id: openItemMenu
                                MenuItem {
                                    text: "Close File"
                                    onTriggered: Notes.closeOpenFile(openRow.modelData.path, openRow.modelData.missing)
                                }
                                MenuSeparator {}
                                MenuItem {
                                    text: "Copy Full Path"
                                    onTriggered: Notes.copyPathToClipboard(openRow.modelData.path)
                                }
                                MenuItem {
                                    text: "Open Containing Folder"
                                    onTriggered: Notes.revealInFileManager(openRow.modelData.path)
                                }
                            }
                        }
                    }
                }

                Rectangle {
                    visible: openRows.count > 0
                    Layout.fillWidth: true
                    Layout.topMargin: 6
                    Layout.bottomMargin: 2
                    Layout.leftMargin: 12
                    Layout.rightMargin: 12
                    height: 1
                    color: root.theme.border
                }

                // --- NOTES SECTION ---
                Item {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 30

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 12
                        anchors.rightMargin: 8
                        spacing: 6

                        Text {
                            text: "NOTES"
                            color: root.theme.secondary
                            font.pixelSize: 11
                            font.bold: true
                            font.letterSpacing: 0.7
                            Layout.fillWidth: true
                        }

                        IconButton {
                            theme: root.theme
                            labelText: "+"
                            minWidth: 22
                            buttonHeight: 22
                            tooltipText: "New note (Ctrl+N)"
                            onClicked: root.newNoteRequested()
                        }
                    }
                }

                Repeater {
                    id: noteRows
                    model: root.visible ? Notes.notes : []
                    delegate: Loader {
                        id: noteRow
                        required property var modelData
                        Layout.fillWidth: true
                        Layout.preferredHeight: noteRow.modelData.preview !== "" ? 56 : 44
                        Layout.leftMargin: 6
                        Layout.rightMargin: 6

                        // Keep only visible cards and a small scrolling buffer alive.
                        active: y > 0 && y < listFlick.contentY + listFlick.height + 100
                            && y + height > listFlick.contentY - 100
                        sourceComponent: Rectangle {
                            radius: root.theme.radius
                            color: noteRow.modelData.active ? root.theme.activeBg
                                : noteHover.containsMouse ? root.theme.hoverBg : "transparent"

                            Rectangle {
                                visible: noteRow.modelData.active
                                width: 3
                                height: parent.height - 14
                                anchors.left: parent.left
                                anchors.leftMargin: 2
                                anchors.verticalCenter: parent.verticalCenter
                                radius: 1.5
                                color: root.theme.accent
                            }

                            MouseArea {
                                id: noteHover
                                anchors.fill: parent
                                hoverEnabled: true
                                acceptedButtons: Qt.LeftButton | Qt.RightButton
                                onClicked: function(mouse) {
                                    if (mouse.button === Qt.RightButton) {
                                        noteItemMenu.popup()
                                    } else {
                                        Notes.selectPath(noteRow.modelData.path)
                                        root.noteSelected()
                                    }
                                }
                            }

                            ColumnLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 10
                                anchors.rightMargin: 10
                                anchors.topMargin: 6
                                anchors.bottomMargin: 6
                                spacing: 2

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 5

                                    Text {
                                        text: noteRow.modelData.title
                                        color: root.theme.text
                                        font.pixelSize: 13
                                        font.bold: noteRow.modelData.active
                                        elide: Text.ElideRight
                                        Layout.fillWidth: true
                                    }

                                    Rectangle {
                                        visible: noteRow.modelData.dirty
                                        width: 7
                                        height: 7
                                        radius: 3.5
                                        color: root.theme.accent
                                    }
                                }

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 6

                                    Text {
                                        visible: noteRow.modelData.preview !== ""
                                        text: noteRow.modelData.preview
                                        color: root.theme.secondary
                                        font.pixelSize: 11
                                        elide: Text.ElideRight
                                        Layout.fillWidth: true
                                    }

                                    Text {
                                        text: noteRow.modelData.modified
                                        color: root.theme.subtle
                                        font.pixelSize: 10
                                        Layout.alignment: Qt.AlignRight
                                    }
                                }
                            }

                            Menu {
                                id: noteItemMenu
                                MenuItem {
                                    text: "Rename…"
                                    onTriggered: root.renameRequested(noteRow.modelData.path, noteRow.modelData.name)
                                }
                                MenuItem {
                                    text: "Copy Full Path"
                                    onTriggered: Notes.copyPathToClipboard(noteRow.modelData.path)
                                }
                                MenuItem {
                                    text: "Open Containing Folder"
                                    onTriggered: Notes.revealInFileManager(noteRow.modelData.path)
                                }
                                MenuSeparator {}
                                MenuItem {
                                    text: "Move to Trash"
                                    onTriggered: root.deleteRequested(noteRow.modelData.path, noteRow.modelData.title)
                                }
                            }
                        }
                    }
                }

                Text {
                    visible: noteRows.count === 0 && openRows.count === 0
                    text: Notes.filterText !== "" ? "No matching notes or files" : "No notes yet"
                    color: root.theme.secondary
                    font.pixelSize: 12
                    horizontalAlignment: Text.AlignHCenter
                    Layout.fillWidth: true
                    Layout.topMargin: 24
                }
            }
        }
    }
}
