import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Dialog {
    id: root
    required property var theme
    property string mermaidPath: ""
    readonly property var mermaidRenderers: [
        { id: "off",  name: "Off (show as code)" },
        { id: "mmdr", name: "mmdr (Fast native Rust)" },
        { id: "mmdc", name: "mmdc (Mermaid CLI / Chromium)" }
    ]
    signal browseNotesFolderRequested()

    function refreshMermaidStatus() {
        mermaidPath = Settings.mermaidRendererPath(Settings.mermaidRenderer)
    }

    onOpened: refreshMermaidStatus()

    title: "DeskMD Settings"
    modal: true
    anchors.centerIn: parent
    width: Math.min(520, parent ? parent.width - 40 : 520)
    standardButtons: Dialog.Close

    ColumnLayout {
        width: parent.width
        spacing: 14

        // Notes Directory
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 6

            Text {
                text: "Notes Folder"
                color: root.theme.text
                font.pixelSize: 13
                font.bold: true
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 6

                TextField {
                    id: dirField
                    Layout.fillWidth: true
                    text: Settings.notesDirectory
                    readOnly: true
                    font.pixelSize: 12
                    selectByMouse: true
                }

                Button {
                    text: "Browse…"
                    onClicked: root.browseNotesFolderRequested()
                }

                Button {
                    text: "Default"
                    enabled: Settings.notesDirectory !== Settings.defaultNotesDirectory
                    onClicked: Settings.resetNotesDirectory()
                }
            }

            Text {
                text: "Default: " + Settings.defaultNotesDirectory
                color: root.theme.secondary
                font.pixelSize: 11
                elide: Text.ElideMiddle
                Layout.fillWidth: true
            }
        }

        Rectangle {
            Layout.fillWidth: true
            height: 1
            color: root.theme.border
        }

        // Appearance
        GridLayout {
            Layout.fillWidth: true
            columns: 2
            rowSpacing: 10
            columnSpacing: 12

            Text {
                text: "Color Scheme"
                color: root.theme.text
                font.pixelSize: 13
            }
            ComboBox {
                id: schemeBox
                Layout.fillWidth: true
                model: root.theme.schemes
                textRole: "name"
                currentIndex: {
                    for (let i = 0; i < root.theme.schemes.length; ++i) {
                        if (root.theme.schemes[i].id === Settings.themeMode) return i
                    }
                    return 0
                }
                onActivated: function(index) {
                    if (index >= 0 && index < root.theme.schemes.length) {
                        Settings.themeMode = root.theme.schemes[index].id
                    }
                }
            }

            // Live scheme swatch preview
            Item { Layout.preferredWidth: 1 }
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 36
                radius: root.theme.radius
                color: root.theme.editorBg
                border.width: 1
                border.color: root.theme.border

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 10
                    anchors.rightMargin: 10
                    spacing: 10

                    Text {
                        text: "Heading"
                        color: root.theme.headingColors[0]
                        font.pixelSize: 13
                        font.bold: true
                    }
                    Text {
                        text: "Bold"
                        color: root.theme.boldText
                        font.pixelSize: 12
                        font.bold: true
                    }
                    Text {
                        text: "Text"
                        color: root.theme.text
                        font.pixelSize: 12
                    }
                    Rectangle {
                        radius: 4
                        color: root.theme.codeBg
                        border.width: 1
                        border.color: root.theme.codeBorder
                        implicitWidth: codePreview.implicitWidth + 10
                        implicitHeight: 22
                        Text {
                            id: codePreview
                            anchors.centerIn: parent
                            text: "code()"
                            color: root.theme.inlineCodeText
                            font.family: "monospace"
                            font.pixelSize: 11
                        }
                    }
                    Item { Layout.fillWidth: true }
                    Row {
                        spacing: 4
                        Repeater {
                            model: root.theme.headingColors
                            delegate: Rectangle {
                                required property var modelData
                                width: 10
                                height: 10
                                radius: 5
                                color: modelData
                            }
                        }
                    }
                }
            }

            Text {
                text: "Editor Font Size"
                color: root.theme.text
                font.pixelSize: 13
            }
            SpinBox {
                from: 10
                to: 36
                value: Settings.fontSize
                editable: true
                onValueModified: Settings.fontSize = value
            }

            Text {
                text: "Mermaid Diagrams"
                color: root.theme.text
                font.pixelSize: 13
            }
            ComboBox {
                id: mermaidBox
                Layout.fillWidth: true
                model: root.mermaidRenderers
                textRole: "name"
                currentIndex: {
                    for (let i = 0; i < root.mermaidRenderers.length; ++i) {
                        if (root.mermaidRenderers[i].id === Settings.mermaidRenderer) return i
                    }
                    return 0
                }
                onActivated: function(index) {
                    if (index >= 0 && index < root.mermaidRenderers.length) {
                        Settings.mermaidRenderer = root.mermaidRenderers[index].id
                        root.refreshMermaidStatus()
                    }
                }
            }

            Item { visible: Settings.mermaidRenderer !== "off"; Layout.preferredWidth: 1 }
            Text {
                visible: Settings.mermaidRenderer !== "off"
                Layout.fillWidth: true
                elide: Text.ElideMiddle
                color: root.mermaidPath !== "" ? root.theme.secondary : root.theme.urgent
                font.pixelSize: 11
                text: root.mermaidPath !== ""
                    ? "Detected: " + root.mermaidPath
                    : Settings.mermaidRenderer === "mmdc"
                    ? "mmdc not found in PATH — install mermaid-cli"
                    : "mmdr not found in PATH — install mermaid-rs-renderer"
            }
        }

        // Toggles
        CheckBox {
            text: "Center editor at a comfortable reading width"
            checked: Settings.readableWidth
            onToggled: Settings.readableWidth = checked
        }

        CheckBox {
            text: "Show formatting toolbar"
            checked: Settings.showToolbar
            onToggled: Settings.showToolbar = checked
        }

        CheckBox {
            text: "Load remote images (http/https) inside notes"
            checked: Settings.loadRemoteImages
            onToggled: Settings.loadRemoteImages = checked
        }

        CheckBox {
            text: "Confirm before moving notes to .trash"
            checked: Settings.confirmDelete
            onToggled: Settings.confirmDelete = checked
        }

        Rectangle {
            Layout.fillWidth: true
            height: 1
            color: root.theme.border
        }

        Text {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            color: root.theme.secondary
            font.pixelSize: 11
            text: "Custom keyboard shortcuts can be edited in:\n" + Keybindings.path
        }
    }
}
