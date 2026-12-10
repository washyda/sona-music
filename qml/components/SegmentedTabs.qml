import QtQuick
import YesPlayMusic

Rectangle {
    id: root

    // Array of { label: string, icon?: string }
    property var items: []
    property int currentIndex: 0
    property int tabHeight: 36
    property int horizontalPadding: 16
    property int fontSize: 13
    property color bgColor: Theme.bgElevated
    property color borderColor: Theme.borderSubtle
    property color pillColor: Theme.accent
    property color activeTextColor: "#FFFFFF"
    property color inactiveTextColor: Theme.textSecondary

    signal activated(int index)

    height: tabHeight
    width: Math.max(80, itemsRow.implicitWidth + 8)
    radius: tabHeight / 2
    color: bgColor
    border.width: borderColor.a > 0.001 ? 1 : 0
    border.color: borderColor
    antialiasing: true

    Row {
        id: itemsRow
        anchors.centerIn: parent
        spacing: 2

        Repeater {
            id: tabRepeater
            model: root.items

            delegate: Item {
                id: tabBtn
                required property int index
                required property var modelData

                readonly property bool selected: root.currentIndex === index
                readonly property string iconName: (modelData && modelData.icon) ? modelData.icon : ""
                readonly property string labelText: (modelData && modelData.label) ? modelData.label : ""

                height: root.tabHeight - 8
                width: Math.max(
                    height + 10,
                    innerRow.implicitWidth + (labelText.length > 0 ? root.horizontalPadding * 2 : 14))
                scale: tabMouse.pressed ? 0.94 : 1.0
                Behavior on scale { NumberAnimation { duration: 85; easing.type: Easing.OutQuad } }

                // Subtle hover tint for inactive tabs
                Rectangle {
                    anchors.fill: parent
                    radius: height / 2
                    color: (!tabBtn.selected && tabMouse.containsMouse)
                        ? Qt.rgba(Theme.textPrimary.r, Theme.textPrimary.g, Theme.textPrimary.b, 0.06)
                        : "transparent"
                    Behavior on color { ColorAnimation { duration: 110 } }
                }

                // In-place spring bounce + brief glow illumination when selected
                Rectangle {
                    id: activeBg
                    anchors.fill: parent
                    radius: height / 2
                    color: root.pillColor
                    antialiasing: true
                    opacity: 0.0
                    scale: 0.84
                    visible: opacity > 0.005
                    state: tabBtn.selected ? "active" : "inactive"

                    Behavior on color { ColorAnimation { duration: 150 } }

                    Rectangle {
                        id: activeFlash
                        anchors.fill: parent
                        radius: parent.radius
                        color: "#FFFFFF"
                        opacity: 0.0
                        visible: opacity > 0.005
                        antialiasing: true
                    }

                    states: [
                        State {
                            name: "active"
                            PropertyChanges { target: activeBg; opacity: 1.0; scale: 1.0 }
                            PropertyChanges { target: innerRow; scale: 1.0 }
                        },
                        State {
                            name: "inactive"
                            PropertyChanges { target: activeBg; opacity: 0.0; scale: 0.84 }
                            PropertyChanges { target: innerRow; scale: 1.0 }
                        }
                    ]

                    transitions: [
                        Transition {
                            from: "inactive"
                            to: "active"
                            ParallelAnimation {
                                NumberAnimation {
                                    target: activeBg
                                    property: "opacity"
                                    duration: 170
                                    easing.type: Easing.OutCubic
                                }
                                NumberAnimation {
                                    target: activeBg
                                    property: "scale"
                                    from: 0.84
                                    to: 1.0
                                    duration: 340
                                    easing.type: Easing.OutBack
                                    easing.overshoot: 1.85
                                }
                                NumberAnimation {
                                    target: innerRow
                                    property: "scale"
                                    from: 0.92
                                    to: 1.0
                                    duration: 300
                                    easing.type: Easing.OutBack
                                    easing.overshoot: 1.5
                                }
                                SequentialAnimation {
                                    NumberAnimation {
                                        target: activeFlash
                                        property: "opacity"
                                        to: 0.24
                                        duration: 85
                                        easing.type: Easing.OutQuad
                                    }
                                    NumberAnimation {
                                        target: activeFlash
                                        property: "opacity"
                                        to: 0.0
                                        duration: 245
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
                                    target: activeBg
                                    property: "opacity"
                                    duration: 155
                                    easing.type: Easing.OutQuad
                                }
                                NumberAnimation {
                                    target: activeBg
                                    property: "scale"
                                    duration: 175
                                    easing.type: Easing.OutCubic
                                }
                                NumberAnimation {
                                    target: activeFlash
                                    property: "opacity"
                                    to: 0.0
                                    duration: 80
                                }
                            }
                        }
                    ]
                }

                Row {
                    id: innerRow
                    anchors.centerIn: parent
                    spacing: (tabBtn.iconName.length > 0 && tabBtn.labelText.length > 0) ? 6 : 0

                    Icon {
                        visible: tabBtn.iconName.length > 0
                        anchors.verticalCenter: parent.verticalCenter
                        name: tabBtn.iconName
                        size: 14
                        color: tabBtn.selected ? root.activeTextColor : root.inactiveTextColor
                    }

                    Text {
                        visible: tabBtn.labelText.length > 0
                        anchors.verticalCenter: parent.verticalCenter
                        text: tabBtn.labelText
                        color: tabBtn.selected
                            ? root.activeTextColor
                            : (tabMouse.containsMouse ? Theme.textPrimary : root.inactiveTextColor)
                        font.pixelSize: root.fontSize
                        font.weight: tabBtn.selected ? Font.DemiBold : Font.Medium

                        Behavior on color { ColorAnimation { duration: 120 } }
                    }
                }

                MouseArea {
                    id: tabMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: {
                        if (root.currentIndex !== tabBtn.index) {
                            root.activated(tabBtn.index)
                        }
                    }
                }
            }
        }
    }
}
