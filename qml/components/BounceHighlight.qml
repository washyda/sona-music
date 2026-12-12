import QtQuick
import YesPlayMusic

Rectangle {
    id: hlRoot

    property bool active: false
    property real barHeight: 18
    property real inactiveBarHeight: 6
    property real inactiveScale: 0.92
    property real pulseFromScale: 0.96
    property real flashOpacity: 0.16
    property real scaleOvershoot: 1.65

    function pulse() {
        pulseAnim.restart()
    }

    anchors.fill: parent
    radius: Theme.radiusSm
    color: Theme.accentBg
    antialiasing: true
    opacity: 0.0
    scale: inactiveScale
    visible: opacity > 0.005
    state: active ? "active" : "inactive"

    Rectangle {
        id: hlFlash
        anchors.fill: parent
        radius: parent.radius
        color: Theme.accent
        opacity: 0.0
        visible: opacity > 0.005
        antialiasing: true
    }

    Rectangle {
        id: hlBar
        anchors.left: parent.left
        anchors.verticalCenter: parent.verticalCenter
        width: 3
        height: hlRoot.inactiveBarHeight
        radius: 2
        color: Theme.accent
    }

    ParallelAnimation {
        id: pulseAnim
        NumberAnimation {
            target: hlRoot
            property: "scale"
            from: hlRoot.pulseFromScale
            to: 1.0
            duration: 280
            easing.type: Easing.OutBack
            easing.overshoot: hlRoot.scaleOvershoot
        }
        SequentialAnimation {
            NumberAnimation {
                target: hlFlash
                property: "opacity"
                to: hlRoot.flashOpacity
                duration: 80
                easing.type: Easing.OutQuad
            }
            NumberAnimation {
                target: hlFlash
                property: "opacity"
                to: 0.0
                duration: 230
                easing.type: Easing.OutCubic
            }
        }
    }

    states: [
        State {
            name: "active"
            PropertyChanges { target: hlRoot; opacity: 1.0; scale: 1.0 }
            PropertyChanges { target: hlBar; height: hlRoot.barHeight }
        },
        State {
            name: "inactive"
            PropertyChanges { target: hlRoot; opacity: 0.0; scale: hlRoot.inactiveScale }
            PropertyChanges { target: hlBar; height: hlRoot.inactiveBarHeight }
        }
    ]

    transitions: [
        Transition {
            from: "inactive"
            to: "active"
            ParallelAnimation {
                NumberAnimation {
                    target: hlRoot
                    property: "opacity"
                    duration: 170
                    easing.type: Easing.OutCubic
                }
                NumberAnimation {
                    target: hlRoot
                    property: "scale"
                    from: hlRoot.inactiveScale
                    to: 1.0
                    duration: 325
                    easing.type: Easing.OutBack
                    easing.overshoot: hlRoot.scaleOvershoot
                }
                NumberAnimation {
                    target: hlBar
                    property: "height"
                    from: hlRoot.inactiveBarHeight
                    to: hlRoot.barHeight
                    duration: 320
                    easing.type: Easing.OutBack
                    easing.overshoot: 1.8
                }
                SequentialAnimation {
                    NumberAnimation {
                        target: hlFlash
                        property: "opacity"
                        to: hlRoot.flashOpacity
                        duration: 85
                        easing.type: Easing.OutQuad
                    }
                    NumberAnimation {
                        target: hlFlash
                        property: "opacity"
                        to: 0.0
                        duration: 240
                        easing.type: Easing.OutCubic
                    }
                }
            }
        },
        Transition {
            from: "active"
            to: "inactive"
            ParallelAnimation {
                NumberAnimation {
                    target: hlRoot
                    property: "opacity"
                    duration: 150
                    easing.type: Easing.OutQuad
                }
                NumberAnimation {
                    target: hlRoot
                    property: "scale"
                    duration: 165
                    easing.type: Easing.OutCubic
                }
                NumberAnimation {
                    target: hlBar
                    property: "height"
                    duration: 150
                    easing.type: Easing.OutQuad
                }
                NumberAnimation {
                    target: hlFlash
                    property: "opacity"
                    to: 0.0
                    duration: 80
                }
            }
        }
    ]
}
