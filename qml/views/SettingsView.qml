import QtQuick
import QtQuick.Controls
import YesPlayMusic

Flickable {
    id: root

    contentWidth: width
    contentHeight: settingsCol.implicitHeight + 52
    clip: true
    boundsBehavior: Flickable.StopAtBounds
    maximumFlickVelocity: 6500
    flickDeceleration: 2400

    FastWheelScroll { target: root }

    ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded; width: 6 }

    Column {
        id: settingsCol
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: 28
        spacing: 22

        Column {
            spacing: 4

            Text {
                text: "偏好设置"
                color: Theme.textPrimary
                font.pixelSize: 26
                font.weight: Font.Bold
            }

            Text {
                text: "外观主题、Navidrome 服务器与流媒体音质偏好"
                color: Theme.textSecondary
                font.pixelSize: 13
            }
        }

        // Card 1: Server Status & Session
        Rectangle {
            width: Math.min(780, parent.width)
            height: srvCol.implicitHeight + 36
            radius: Theme.radiusLg
            color: Theme.bgCard
            border.width: 1
            border.color: Theme.borderSubtle

            Column {
                id: srvCol
                anchors.fill: parent
                anchors.margins: 18
                spacing: 14

                Row {
                    width: parent.width

                    Column {
                        width: parent.width - logoutBtn.width
                        spacing: 4

                        Row {
                            spacing: 8
                            Rectangle {
                                width: 9; height: 9; radius: 5
                                color: Theme.successColor
                                anchors.verticalCenter: parent.verticalCenter
                            }
                            Text {
                                text: (libraryController.serverType || "Navidrome")
                                    + (libraryController.serverVersion ? (" · v" + libraryController.serverVersion) : "")
                                textFormat: Text.PlainText
                                color: Theme.textPrimary
                                font.pixelSize: 16
                                font.weight: Font.Bold
                            }
                            Rectangle {
                                visible: libraryController.openSubsonic
                                height: 18; width: 92; radius: 9
                                color: Theme.accentBg
                                anchors.verticalCenter: parent.verticalCenter
                                Text {
                                    anchors.centerIn: parent
                                    text: "OpenSubsonic"
                                    color: Theme.accent
                                    font.pixelSize: 10
                                    font.weight: Font.DemiBold
                                }
                            }
                        }

                        Text {
                            width: parent.width
                            text: "服务器: " + settingsStore.serverUrl + "  ·  账号: " + settingsStore.username
                            textFormat: Text.PlainText
                            color: Theme.textSecondary
                            font.pixelSize: 13
                            elide: Text.ElideRight
                        }
                    }

                    Rectangle {
                        id: logoutBtn
                        anchors.verticalCenter: parent.verticalCenter
                        height: 36
                        width: 112
                        radius: 18
                        color: logoutHover.containsMouse
                            ? Qt.rgba(Theme.dangerColor.r, Theme.dangerColor.g, Theme.dangerColor.b, 0.22)
                            : Qt.rgba(Theme.dangerColor.r, Theme.dangerColor.g, Theme.dangerColor.b, 0.12)

                        Row {
                            anchors.centerIn: parent
                            spacing: 6
                            Icon { name: "log-out"; size: 14; color: Theme.dangerColor; anchors.verticalCenter: parent.verticalCenter }
                            Text { text: "断开连接"; color: Theme.dangerColor; font.pixelSize: 13; font.weight: Font.DemiBold }
                        }

                        MouseArea {
                            id: logoutHover
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: libraryController.disconnect()
                        }
                    }
                }
            }
        }

        // Card 2: Appearance & 6 YesPlayMusic Accent Swatches
        Rectangle {
            width: Math.min(780, parent.width)
            height: lookCol.implicitHeight + 36
            radius: Theme.radiusLg
            color: Theme.bgCard
            border.width: 1
            border.color: Theme.borderSubtle

            Column {
                id: lookCol
                anchors.fill: parent
                anchors.margins: 18
                spacing: 18

                Text {
                    text: "视觉外观"
                    color: Theme.textPrimary
                    font.pixelSize: 16
                    font.weight: Font.Bold
                }

                // Theme Mode
                Row {
                    width: parent.width

                    Column {
                        width: parent.width - modeGroup.width
                        spacing: 2
                        Text { text: "明暗主题"; color: Theme.textPrimary; font.pixelSize: 14; font.weight: Font.Medium }
                        Text { text: "切换亮白、夜色或跟随桌面系统配色"; color: Theme.textMuted; font.pixelSize: 12 }
                    }

                    SegmentedTabs {
                        id: modeGroup
                        tabHeight: 34
                        horizontalPadding: 14
                        fontSize: 12
                        currentIndex: {
                            if (settingsStore.themeMode === "dark") return 1
                            if (settingsStore.themeMode === "light") return 2
                            return 0
                        }
                        items: [
                            { label: "系统" },
                            { label: "深色" },
                            { label: "浅色" }
                        ]
                        onActivated: function(idx) {
                            const keys = ["system", "dark", "light"]
                            settingsStore.themeMode = keys[idx]
                        }
                    }
                }

                Rectangle { width: parent.width; height: 1; color: Theme.borderSubtle }

                // 6 Accent Swatches
                Row {
                    width: parent.width

                    Column {
                        width: parent.width - swatchRow.width
                        spacing: 2
                        Text { text: "主题强调色"; color: Theme.textPrimary; font.pixelSize: 14; font.weight: Font.Medium }
                        Text { text: "YesPlayMusic 六套精选视觉色板"; color: Theme.textMuted; font.pixelSize: 12 }
                    }

                    Row {
                        id: swatchRow
                        spacing: 10

                        Repeater {
                            model: ["lilac", "sky", "mint", "sun", "rose", "flame"]

                            delegate: Item {
                                required property string modelData
                                readonly property var entry: Theme.accentPresets[modelData]
                                readonly property bool selected: settingsStore.accentPreset === modelData

                                width: 32
                                height: 32

                                Rectangle {
                                    anchors.centerIn: parent
                                    width: selected ? 30 : 24
                                    height: selected ? 30 : 24
                                    radius: width / 2
                                    color: entry ? entry.color : Theme.accent
                                    border.width: selected ? 2.5 : 0
                                    border.color: Theme.textPrimary

                                    Behavior on width { NumberAnimation { duration: 140 } }
                                    Behavior on height { NumberAnimation { duration: 140 } }

                                    Icon {
                                        anchors.centerIn: parent
                                        visible: selected
                                        name: "check"
                                        size: 14
                                        color: "#FFFFFF"
                                    }
                                }

                                MouseArea {
                                    anchors.fill: parent
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: settingsStore.accentPreset = modelData
                                }
                            }
                        }
                    }
                }

                Rectangle { width: parent.width; height: 1; color: Theme.borderSubtle }

                // Dynamic Cover Ambient Toggle
                Row {
                    width: parent.width

                    Column {
                        width: parent.width - dynSwitch.width
                        spacing: 2
                        Text { text: "播放页动态封面取色背景"; color: Theme.textPrimary; font.pixelSize: 14; font.weight: Font.Medium }
                        Text { text: "根据当前专辑封面实时生成歌词页氛围渐变"; color: Theme.textMuted; font.pixelSize: 12 }
                    }

                    Switch {
                        id: dynSwitch
                        checked: settingsStore.dynamicBackground
                        onToggled: {
                            const next = checked
                            settingsStore.dynamicBackground = next
                            checked = Qt.binding(function() { return settingsStore.dynamicBackground })
                        }
                    }
                }
            }
        }

        // Card 3: Audio Quality & Streaming
        Rectangle {
            width: Math.min(780, parent.width)
            height: audioCol.implicitHeight + 36
            radius: Theme.radiusLg
            color: Theme.bgCard
            border.width: 1
            border.color: Theme.borderSubtle

            Column {
                id: audioCol
                anchors.fill: parent
                anchors.margins: 18
                spacing: 18

                Text {
                    text: "音频流与音质"
                    color: Theme.textPrimary
                    font.pixelSize: 16
                    font.weight: Font.Bold
                }

                // Format
                Row {
                    width: parent.width

                    Column {
                        width: parent.width - fmtRow.width
                        spacing: 2
                        Text { text: "流媒体传输格式"; color: Theme.textPrimary; font.pixelSize: 14; font.weight: Font.Medium }
                        Text { text: "推荐原生直出 (raw) 保留 FLAC/ALAC 无损音质"; color: Theme.textMuted; font.pixelSize: 12 }
                    }

                    SegmentedTabs {
                        id: fmtRow
                        tabHeight: 34
                        horizontalPadding: 16
                        fontSize: 12
                        currentIndex: settingsStore.audioFormat === "mp3" ? 1 : 0
                        items: [
                            { label: "原盘直出" },
                            { label: "MP3 转码" }
                        ]
                        onActivated: function(idx) {
                            settingsStore.audioFormat = (idx === 1) ? "mp3" : "raw"
                        }
                    }
                }

                Rectangle { width: parent.width; height: 1; color: Theme.borderSubtle }

                // Max Bitrate (applies only when MP3 transcoding is active)
                Row {
                    id: bitrateRow
                    readonly property bool isMp3: settingsStore.audioFormat === "mp3"
                    readonly property bool isCustomBitRate: settingsStore.maxBitRate > 0
                        && settingsStore.maxBitRate !== 320
                        && settingsStore.maxBitRate !== 192
                        && settingsStore.maxBitRate !== 128
                    width: parent.width
                    opacity: isMp3 ? 1.0 : 0.48

                    Column {
                        width: parent.width - brRow.width
                        spacing: 2
                        Text { text: "最大码率上限"; color: Theme.textPrimary; font.pixelSize: 14; font.weight: Font.Medium }
                        Text {
                            text: bitrateRow.isMp3
                                ? (bitrateRow.isCustomBitRate
                                    ? ("当前自定义码率上限: " + settingsStore.maxBitRate + "k")
                                    : "移动网络下可限制 MP3 转码码率节省流量")
                                : "仅在「MP3 转码」模式下生效（原盘直出忽略此项）"
                            color: Theme.textMuted
                            font.pixelSize: 12
                        }
                    }

                    SegmentedTabs {
                        id: brRow
                        enabled: bitrateRow.isMp3
                        tabHeight: 34
                        horizontalPadding: 14
                        fontSize: 12
                        currentIndex: {
                            if (settingsStore.maxBitRate === 320) return 1
                            if (settingsStore.maxBitRate === 192) return 2
                            if (settingsStore.maxBitRate === 128) return 3
                            if (settingsStore.maxBitRate > 0) return -1
                            return 0
                        }
                        items: [
                            { label: "不限" },
                            { label: "320k" },
                            { label: "192k" },
                            { label: "128k" }
                        ]
                        onActivated: function(idx) {
                            const vals = [0, 320, 192, 128]
                            settingsStore.maxBitRate = vals[idx]
                        }
                    }
                }
            }
        }

        // Card 4: Cover Cache
        Rectangle {
            width: Math.min(780, parent.width)
            height: cacheCol.implicitHeight + 36
            radius: Theme.radiusLg
            color: Theme.bgCard
            border.width: 1
            border.color: Theme.borderSubtle

            Row {
                id: cacheCol
                anchors.fill: parent
                anchors.margins: 18

                Column {
                    width: parent.width - clearCacheBtn.width
                    spacing: 2

                    Text { text: "封面磁盘缓存"; color: Theme.textPrimary; font.pixelSize: 15; font.weight: Font.Bold }
                    Text { text: "当前占用: " + coverCache.cacheSizeText; color: Theme.textSecondary; font.pixelSize: 13 }
                }

                Rectangle {
                    id: clearCacheBtn
                    anchors.verticalCenter: parent.verticalCenter
                    height: 34
                    width: 108
                    radius: 17
                    color: clearHover.containsMouse ? Theme.bgCardHover : Theme.bgElevated
                    border.width: 1
                    border.color: Theme.borderSubtle

                    Text {
                        anchors.centerIn: parent
                        text: "清理缓存"
                        color: Theme.textPrimary
                        font.pixelSize: 13
                        font.weight: Font.Medium
                    }

                    MouseArea {
                        id: clearHover
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: coverCache.clearCache()
                    }
                }
            }
        }
    }
}
