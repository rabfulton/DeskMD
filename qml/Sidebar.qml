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

    function ensureMenus() {
        if (!menusLoader.item) {
            menusLoader.setSource(Qt.resolvedUrl("SidebarMenus.qml"))
        }
        return menusLoader.item
    }

    Loader {
        id: menusLoader
    }

    Connections {
        target: menusLoader.item
        function onRenameRequested(path, currentName) { root.renameRequested(path, currentName) }
        function onDeleteRequested(path, title) { root.deleteRequested(path, title) }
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

            Column {
                id: listColumn
                objectName: "sidebarRows"
                width: listFlick.width
                spacing: 2

                // --- OPEN FILES SECTION (External project markdowns) ---
                Item {
                    width: listColumn.width
                    height: 30
                    visible: openRows.count > 0

                    Text {
                        anchors.left: parent.left
                        anchors.leftMargin: 12
                        anchors.right: openAddBtn.left
                        anchors.rightMargin: 6
                        anchors.verticalCenter: parent.verticalCenter
                        text: "OPEN FILES"
                        color: root.theme.secondary
                        font.pixelSize: 11
                        font.bold: true
                        font.letterSpacing: 0.7
                    }

                    IconButton {
                        id: openAddBtn
                        anchors.right: parent.right
                        anchors.rightMargin: 8
                        anchors.verticalCenter: parent.verticalCenter
                        theme: root.theme
                        labelText: "+"
                        minWidth: 22
                        buttonHeight: 22
                        tooltipText: "Open Markdown file (Ctrl+O)"
                        onClicked: root.openFileRequested()
                    }
                }

                Repeater {
                    id: openRows
                    model: root.visible ? Notes.openFiles : []
                    delegate: Loader {
                        id: openRow
                        required property var modelData
                        x: 6
                        width: Math.max(0, listColumn.width - 12)
                        height: 50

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
                                anchors.fill: parent
                                acceptedButtons: Qt.LeftButton | Qt.RightButton
                                onClicked: function(mouse) {
                                    if (mouse.button === Qt.RightButton) {
                                        root.ensureMenus().popupOpenMenu(openCard, openRow.modelData, mouse.x, mouse.y)
                                    } else {
                                        Notes.selectPath(openRow.modelData.path)
                                        root.noteSelected()
                                    }
                                }
                            }

                            Text {
                                id: openTitle
                                anchors.left: parent.left
                                anchors.leftMargin: 10
                                anchors.right: openDirtyDot.visible ? openDirtyDot.left
                                    : (closeOpenBtn.visible ? closeOpenBtn.left : parent.right)
                                anchors.rightMargin: 6
                                anchors.top: parent.top
                                anchors.topMargin: 8
                                text: openRow.modelData.title
                                color: openRow.modelData.missing ? root.theme.urgent : root.theme.text
                                font.pixelSize: 13
                                font.bold: openRow.modelData.active
                                elide: Text.ElideRight
                            }

                            Rectangle {
                                id: openDirtyDot
                                visible: openRow.modelData.dirty
                                anchors.right: closeOpenBtn.visible ? closeOpenBtn.left : parent.right
                                anchors.rightMargin: 6
                                anchors.verticalCenter: openTitle.verticalCenter
                                width: 7
                                height: 7
                                radius: 3.5
                                color: root.theme.accent
                            }

                            Text {
                                anchors.left: parent.left
                                anchors.leftMargin: 10
                                anchors.right: closeOpenBtn.visible ? closeOpenBtn.left : parent.right
                                anchors.rightMargin: 6
                                anchors.bottom: parent.bottom
                                anchors.bottomMargin: 8
                                text: openRow.modelData.missing
                                    ? "Missing · " + openRow.modelData.folder
                                    : openRow.modelData.name + " · " + openRow.modelData.folder
                                color: openRow.modelData.missing ? root.theme.urgent : root.theme.secondary
                                font.pixelSize: 11
                                elide: Text.ElideMiddle
                            }

                            IconButton {
                                id: closeOpenBtn
                                anchors.right: parent.right
                                anchors.rightMargin: 6
                                anchors.verticalCenter: parent.verticalCenter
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
                    }
                }

                Item {
                    visible: openRows.count > 0
                    width: listColumn.width
                    height: 9

                    Rectangle {
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.leftMargin: 12
                        anchors.rightMargin: 12
                        y: 6
                        height: 1
                        color: root.theme.border
                    }
                }

                // --- NOTES SECTION ---
                Item {
                    width: listColumn.width
                    height: 30

                    Text {
                        anchors.left: parent.left
                        anchors.leftMargin: 12
                        anchors.right: newNoteBtn.left
                        anchors.rightMargin: 6
                        anchors.verticalCenter: parent.verticalCenter
                        text: "NOTES"
                        color: root.theme.secondary
                        font.pixelSize: 11
                        font.bold: true
                        font.letterSpacing: 0.7
                    }

                    IconButton {
                        id: newNoteBtn
                        anchors.right: parent.right
                        anchors.rightMargin: 8
                        anchors.verticalCenter: parent.verticalCenter
                        theme: root.theme
                        labelText: "+"
                        minWidth: 22
                        buttonHeight: 22
                        tooltipText: "New note (Ctrl+N)"
                        onClicked: root.newNoteRequested()
                    }
                }

                Repeater {
                    id: noteRows
                    model: root.visible ? Notes.notes : []
                    delegate: Loader {
                        id: noteRow
                        required property var modelData
                        x: 6
                        width: Math.max(0, listColumn.width - 12)
                        height: noteRow.modelData.preview !== "" ? 56 : 44

                        // Keep only visible cards and a small scrolling buffer alive.
                        active: y > 0 && y < listFlick.contentY + listFlick.height + 100
                            && y + height > listFlick.contentY - 100
                        sourceComponent: Rectangle {
                            id: noteCard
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
                                        root.ensureMenus().popupNoteMenu(noteCard, noteRow.modelData, mouse.x, mouse.y)
                                    } else {
                                        Notes.selectPath(noteRow.modelData.path)
                                        root.noteSelected()
                                    }
                                }
                            }

                            Text {
                                id: noteTitle
                                anchors.left: parent.left
                                anchors.leftMargin: 10
                                anchors.right: noteDirtyDot.visible ? noteDirtyDot.left : parent.right
                                anchors.rightMargin: noteDirtyDot.visible ? 5 : 10
                                anchors.top: parent.top
                                anchors.topMargin: 6
                                text: noteRow.modelData.title
                                color: root.theme.text
                                font.pixelSize: 13
                                font.bold: noteRow.modelData.active
                                elide: Text.ElideRight
                            }

                            Rectangle {
                                id: noteDirtyDot
                                visible: noteRow.modelData.dirty
                                anchors.right: parent.right
                                anchors.rightMargin: 10
                                anchors.verticalCenter: noteTitle.verticalCenter
                                width: 7
                                height: 7
                                radius: 3.5
                                color: root.theme.accent
                            }

                            Text {
                                visible: noteRow.modelData.preview !== ""
                                anchors.left: parent.left
                                anchors.leftMargin: 10
                                anchors.right: noteModTime.left
                                anchors.rightMargin: 6
                                anchors.bottom: parent.bottom
                                anchors.bottomMargin: 6
                                text: noteRow.modelData.preview
                                color: root.theme.secondary
                                font.pixelSize: 11
                                elide: Text.ElideRight
                            }

                            Text {
                                id: noteModTime
                                anchors.right: parent.right
                                anchors.rightMargin: 10
                                anchors.bottom: parent.bottom
                                anchors.bottomMargin: 6
                                text: noteRow.modelData.modified
                                color: root.theme.subtle
                                font.pixelSize: 10
                            }
                        }
                    }
                }

                Item {
                    visible: noteRows.count === 0 && openRows.count === 0
                    width: listColumn.width
                    height: 48

                    Text {
                        anchors.horizontalCenter: parent.horizontalCenter
                        y: 24
                        text: Notes.filterText !== "" ? "No matching notes or files" : "No notes yet"
                        color: root.theme.secondary
                        font.pixelSize: 12
                    }
                }
            }
        }
    }
}
