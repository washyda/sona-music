import QtQuick
import QtQuick.Window

MouseArea {
    id: root

    signal pressedBackground()

    acceptedButtons: Qt.LeftButton
    property real pressX: 0
    property real pressY: 0
    property bool moveStarted: false

    onPressed: function(mouse) {
        root.pressedBackground()
        pressX = mouse.x
        pressY = mouse.y
        moveStarted = false
    }
    onPositionChanged: function(mouse) {
        if (!pressed || moveStarted || !Window.window)
            return
        if (Math.abs(mouse.x - pressX) >= 3 || Math.abs(mouse.y - pressY) >= 3) {
            moveStarted = true
            Window.window.startSystemMove()
        }
    }
    onReleased: moveStarted = false
    onCanceled: moveStarted = false
    onDoubleClicked: {
        const w = Window.window
        if (!w)
            return
        if (w.visibility === Window.Maximized || w.visibility === Window.FullScreen)
            w.showNormal()
        else
            w.showMaximized()
    }
}
