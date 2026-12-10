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

    readonly property Item activeItem: (currentIndex >= 0 && currentIndex < tabRepeater.count)
        ? tabRepeater.itemAt(currentIndex)
        : null

    height: tabHeight
    width: Math.max(80, itemsRow.implicitWidth + 8)
    radius: tabHeight / 2
    color: bgColor
    border.width: borderColor.a > 0.001 ? 1 : 0
    border.color: borderColor
    antialiasing: true

    // Sliding active indicator pill
    Rectangle {
        id: activePill
        readonly property real targetX: root.activeItem ? (itemsRow.x + root.activeItem.x) : 4
        readonly property real targetW: root.activeItem ? root.activeItem.width : 0

        visible: targetW > 0
        x: targetX
        y: 4
        width: targetW
        height: root.tabHeight - 8
        radius: height / 2
        color: root.pillColor
        antialiasing: true

        Behavior on x {
            NumberAnimation { duration: 240; easing.type: Easing.OutQuint }
        }
        Behavior on width {
            NumberAnimation { duration: 240; easing.type: Easing.OutQuint }
        }
        Behavior on color {
            ColorAnimation { duration: 150 }
        }
    }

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
                scale: tabMouse.pressed ? 0.95 : 1.0
                Behavior on scale { NumberAnimation { duration: 90 } }

                // Subtle hover tint for inactive tabs
                Rectangle {
                    anchors.fill: parent
                    radius: height / 2
                    color: (!tabBtn.selected && tabMouse.containsMouse)
                        ? Qt.rgba(Theme.textPrimary.r, Theme.textPrimary.g, Theme.textPrimary.b, 0.06)
                        : "transparent"
                    Behavior on color { ColorAnimation { duration: 110 } }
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
