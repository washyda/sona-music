import QtQuick

WheelHandler {
    id: wheelHandler

    // Allow declined wheel events (touchpad pixelDelta, non-scrollable/boundary Flickables) to propagate.
    blocking: false
    property Flickable target: parent
    property real stepPx: 195
    property int animDuration: 165
    property real pendingTargetY: 0
    readonly property bool scrolling: scrollAnim.running

    signal scrolledByUser()

    function stopScroll() {
        scrollAnim.stop()
    }

    acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
    orientation: Qt.Vertical

    property NumberAnimation scrollAnim: NumberAnimation {
        target: wheelHandler.target
        property: "contentY"
        duration: wheelHandler.animDuration
        easing.type: Easing.OutCubic
    }

    onWheel: function(event) {
        if (!target || !target.interactive) {
            event.accepted = false
            return
        }
        if (target.dragging) {
            scrollAnim.stop()
            event.accepted = false
            return
        }

        const minY = target.originY - target.topMargin
        const maxY = Math.max(minY, target.originY + target.contentHeight + target.bottomMargin - target.height)
        if (maxY <= minY) {
            event.accepted = false
            return
        }

        // Preserve native 1:1 pixel-delta scrolling on precision touchpads
        if (event.pixelDelta.y !== 0) {
            scrollAnim.stop()
            scrolledByUser()
            event.accepted = false
            return
        }

        if (event.angleDelta.y === 0) {
            event.accepted = false
            return
        }

        const base = scrollAnim.running ? pendingTargetY : target.contentY
        const notches = event.angleDelta.y / 120.0
        const nextY = Math.max(minY, Math.min(maxY, base - notches * stepPx))
        if (Math.abs(nextY - target.contentY) < 0.5 && !scrollAnim.running) {
            event.accepted = false
            return
        }

        event.accepted = true
        scrolledByUser()
        target.cancelFlick()

        pendingTargetY = nextY
        scrollAnim.stop()
        scrollAnim.from = target.contentY
        scrollAnim.to = nextY
        scrollAnim.start()
    }
}
