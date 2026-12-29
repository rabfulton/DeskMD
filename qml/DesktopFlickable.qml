import QtQuick
import QtQuick.Controls

// Desktop-tuned Flickable: 1:1 precision touchpad scrolling and crisp,
// responsive mouse-wheel scrolling (replacing Qt Quick's sluggish mobile flick physics).
Flickable {
    id: root
    property real wheelStep: 115
    property bool enableCtrlZoom: false
    signal zoomInRequested()
    signal zoomOutRequested()

    clip: true
    boundsBehavior: Flickable.StopAtBounds
    pixelAligned: true
    flickableDirection: Flickable.VerticalFlick
    ScrollBar.vertical: ScrollBar {
        id: vbar
        policy: ScrollBar.AsNeeded
        interactive: true
        onPressedChanged: if (pressed) wheelAnim.stop()
    }

    property real _wheelTargetY: 0

    NumberAnimation {
        id: wheelAnim
        target: root
        property: "contentY"
        duration: 85
        easing.type: Easing.OutCubic
    }

    function scrollToY(y) {
        wheelAnim.stop()
        const maxY = Math.max(0, contentHeight - height)
        contentY = Math.max(0, Math.min(maxY, y))
        _wheelTargetY = contentY
    }

    onDraggingChanged: if (dragging) wheelAnim.stop()

    WheelHandler {
        acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
        onWheel: function(event) {
            if (root.enableCtrlZoom && (event.modifiers & Qt.ControlModifier)) {
                if (event.angleDelta.y > 0) root.zoomInRequested()
                else if (event.angleDelta.y < 0) root.zoomOutRequested()
                event.accepted = true
                return
            }

            const maxY = Math.max(0, root.contentHeight - root.height)
            if (maxY <= 0) {
                event.accepted = false
                return
            }

            // High-resolution touchpad: direct 1:1 pixel scrolling without lag.
            if (event.pixelDelta.y !== 0) {
                wheelAnim.stop()
                const nextY = Math.max(0, Math.min(maxY, root.contentY - event.pixelDelta.y))
                root.contentY = nextY
                root._wheelTargetY = nextY
                event.accepted = true
                return
            }

            if (event.angleDelta.y !== 0) {
                const notches = event.angleDelta.y / 120.0
                const base = wheelAnim.running ? root._wheelTargetY : root.contentY
                const delta = -notches * root.wheelStep
                // Slight boost when rapidly spinning in the same direction.
                const boost = (wheelAnim.running && ((delta > 0 && root._wheelTargetY > root.contentY) || (delta < 0 && root._wheelTargetY < root.contentY))) ? 1.25 : 1.0
                const nextY = Math.max(0, Math.min(maxY, base + delta * boost))
                root._wheelTargetY = nextY
                wheelAnim.stop()
                wheelAnim.from = root.contentY
                wheelAnim.to = nextY
                wheelAnim.start()
                event.accepted = true
            }
        }
    }
}
