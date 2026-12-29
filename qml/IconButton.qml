import QtQuick
import QtQuick.Controls

AbstractButton {
    id: root
    required property var theme
    property string labelText: ""
    property string tooltipText: ""
    property bool active: false
    property bool boldLabel: false
    property bool italicLabel: false
    property bool monoLabel: false
    property bool danger: false
    property int buttonHeight: 28
    property int minWidth: 28

    implicitWidth: Math.max(minWidth, labelItem.implicitWidth + 14)
    implicitHeight: buttonHeight
    hoverEnabled: true
    focusPolicy: Qt.NoFocus

    ToolTip.visible: hovered && tooltipText !== ""
    ToolTip.delay: 450
    ToolTip.text: tooltipText

    background: Rectangle {
        radius: root.theme.radius
        color: !root.enabled ? "transparent"
            : root.down ? Qt.rgba(root.theme.accent.r, root.theme.accent.g, root.theme.accent.b, 0.26)
            : root.active ? root.theme.activeBg
            : root.hovered ? (root.danger ? root.theme.urgentBg : root.theme.hoverBg)
            : "transparent"
    }

    contentItem: Text {
        id: labelItem
        text: root.labelText
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        color: !root.enabled ? root.theme.subtle
            : root.danger && root.hovered ? root.theme.urgent
            : root.active ? root.theme.accent
            : root.theme.text
        font.family: root.monoLabel ? "monospace" : root.theme.fontFamily
        font.pixelSize: 13
        font.bold: root.boldLabel
        font.italic: root.italicLabel
    }
}
