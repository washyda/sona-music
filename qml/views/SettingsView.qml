import QtQuick
import QtQuick.Controls
import YesPlayMusic

Flickable {
    id: root

    property string cacheFeedback: ""

    function notifyCacheAction(message) {
        cacheFeedback = message
        cacheFeedbackTimer.restart()
    }

    Component.onCompleted: coverCache.refresh()

    Timer {
        id: cacheFeedbackTimer
        interval: 3200
        onTriggered: root.cacheFeedback = ""
    }

    component CacheActionButton: Rectangle {
        id: btn
        property string label: ""
        property bool accentStyle: false
        property bool enabledAction: true
        signal triggered()

        height: 32
        width: Math.max(82, btnLabel.implicitWidth + 24)
        radius: 16
        opacity: enabledAction ? 1.0 : 0.45
        color: {
            if (accentStyle) {
                return (btnMouse.containsMouse && enabledAction)
                    ? Qt.rgba(Theme.accent.r, Theme.accent.g, Theme.accent.b, Theme.isDark ? 0.28 : 0.20)
                    : Theme.accentBg
            }
            return (btnMouse.containsMouse && enabledAction) ? Theme.bgCardHover : Theme.bgElevated
        }
        border.width: 1
        border.color: accentStyle ? Theme.accentBorder : Theme.borderSubtle

        Text {
            id: btnLabel
            anchors.centerIn: parent
            text: btn.label
            color: btn.accentStyle ? Theme.accent : Theme.textPrimary
            font.pixelSize: 12
            font.weight: btn.accentStyle ? Font.DemiBold : Font.Medium
        }

        MouseArea {
            id: btnMouse
            anchors.fill: parent
            enabled: btn.enabledAction
            hoverEnabled: true
            cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
            onClicked: btn.triggered()
        }
    }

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
                text: "外观主题、Navidrome 服务器、音质与本地缓存管理"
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

        // Card 4: Storage & Cache Management
        Rectangle {
            width: Math.min(780, parent.width)
            height: cacheCol.implicitHeight + 36
            radius: Theme.radiusLg
            color: Theme.bgCard
            border.width: 1
            border.color: Theme.borderSubtle

            Column {
                id: cacheCol
                anchors.fill: parent
                anchors.margins: 18
                spacing: 16

                // Header + Clear All
                Row {
                    width: parent.width
                    spacing: 12

                    Column {
                        width: parent.width - clearAllBtn.width - 12
                        spacing: 2
                        Text { text: "存储与缓存"; color: Theme.textPrimary; font.pixelSize: 16; font.weight: Font.Bold }
                        Text {
                            width: parent.width
                            text: "按项清理歌词、封面与曲库缓存，不影响登录凭据与播放设置"
                            color: Theme.textMuted
                            font.pixelSize: 12
                            wrapMode: Text.Wrap
                        }
                    }

                    CacheActionButton {
                        id: clearAllBtn
                        anchors.verticalCenter: parent.verticalCenter
                        label: "一键清理全部"
                        accentStyle: true
                        onTriggered: {
                            lyricsController.clearCacheAndReload()
                            coverCache.clearCache()
                            coverCache.trimMemory()
                            libraryController.clearCatalogCache()
                            root.notifyCacheAction("已清理全部歌词、封面与曲库缓存，并开始重新加载")
                        }
                    }
                }

                // Action feedback strip
                Rectangle {
                    visible: root.cacheFeedback.length > 0
                    width: parent.width
                    height: visible ? (feedbackRow.implicitHeight + 14) : 0
                    radius: Theme.radiusSm
                    color: Qt.rgba(Theme.successColor.r, Theme.successColor.g, Theme.successColor.b, Theme.isDark ? 0.16 : 0.12)
                    border.width: 1
                    border.color: Qt.rgba(Theme.successColor.r, Theme.successColor.g, Theme.successColor.b, 0.30)

                    Row {
                        id: feedbackRow
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.leftMargin: 12
                        anchors.rightMargin: 12
                        spacing: 8

                        Icon {
                            name: "check"
                            size: 13
                            color: Theme.successColor
                            anchors.verticalCenter: parent.verticalCenter
                        }

                        Text {
                            width: parent.width - 21
                            text: root.cacheFeedback
                            textFormat: Text.PlainText
                            color: Theme.successColor
                            font.pixelSize: 12
                            font.weight: Font.Medium
                            wrapMode: Text.Wrap
                        }
                    }
                }

                Rectangle { width: parent.width; height: 1; color: Theme.borderSubtle }

                // Row 1: Lyrics Cache
                Row {
                    width: parent.width
                    spacing: 12

                    Column {
                        width: parent.width - lyricsActionRow.width - 12
                        spacing: 3
                        Text { text: "歌词缓存"; color: Theme.textPrimary; font.pixelSize: 14; font.weight: Font.Medium }
                        Text {
                            width: parent.width
                            text: lyricsController.cacheSummaryText
                            textFormat: Text.PlainText
                            color: Theme.textSecondary
                            font.pixelSize: 12
                            elide: Text.ElideRight
                        }
                        Text {
                            width: parent.width
                            text: "歌词仅缓存于内存（无本地磁盘文件），服务端修改歌词后可清理并重新拉取"
                            color: Theme.textMuted
                            font.pixelSize: 11
                            wrapMode: Text.Wrap
                        }
                    }

                    Row {
                        id: lyricsActionRow
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 8

                        CacheActionButton {
                            label: lyricsController.loading ? "加载中…" : "重载当前"
                            enabledAction: playerController.hasTrack && !lyricsController.loading
                            onTriggered: {
                                lyricsController.reloadCurrentLyrics()
                                root.notifyCacheAction("正在重新加载当前歌曲歌词")
                            }
                        }

                        CacheActionButton {
                            label: "清理歌词"
                            onTriggered: {
                                lyricsController.clearCacheAndReload()
                                root.notifyCacheAction(playerController.hasTrack
                                    ? "已清理歌词缓存并重新加载当前歌词"
                                    : "已清理歌词内存缓存")
                            }
                        }
                    }
                }

                Rectangle { width: parent.width; height: 1; color: Theme.borderSubtle }

                // Row 2: Cover Cache
                Row {
                    width: parent.width
                    spacing: 12

                    Column {
                        width: parent.width - coverActionRow.width - 12
                        spacing: 3
                        Text { text: "封面缓存"; color: Theme.textPrimary; font.pixelSize: 14; font.weight: Font.Medium }
                        Text {
                            width: parent.width
                            text: coverCache.cacheSummaryText
                            textFormat: Text.PlainText
                            color: Theme.textSecondary
                            font.pixelSize: 12
                            elide: Text.ElideRight
                        }
                        Text {
                            width: parent.width
                            visible: coverCache.cacheDirPath.length > 0
                            text: "缓存目录: " + coverCache.cacheDirPath
                            textFormat: Text.PlainText
                            color: Theme.textMuted
                            font.pixelSize: 11
                            elide: Text.ElideMiddle
                        }
                    }

                    Row {
                        id: coverActionRow
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 8

                        CacheActionButton {
                            label: "释放内存"
                            onTriggered: {
                                coverCache.clearMemoryCache()
                                root.notifyCacheAction("已释放封面内存缓存（保留磁盘文件）")
                            }
                        }

                        CacheActionButton {
                            label: "清理封面"
                            onTriggered: {
                                coverCache.clearCache()
                                root.notifyCacheAction("已清理封面磁盘与内存缓存")
                            }
                        }
                    }
                }

                Rectangle { width: parent.width; height: 1; color: Theme.borderSubtle }

                // Row 3: Library Catalog Cache
                Row {
                    width: parent.width
                    spacing: 12

                    Column {
                        width: parent.width - libraryActionRow.width - 12
                        spacing: 3
                        Text { text: "曲库列表缓存"; color: Theme.textPrimary; font.pixelSize: 14; font.weight: Font.Medium }
                        Text {
                            width: parent.width
                            text: libraryController.cacheSummaryText
                            textFormat: Text.PlainText
                            color: Theme.textSecondary
                            font.pixelSize: 12
                            elide: Text.ElideRight
                        }
                        Text {
                            width: parent.width
                            text: "服务端新增专辑、歌单或修改标签后，可清空列表缓存重新同步"
                            color: Theme.textMuted
                            font.pixelSize: 11
                            wrapMode: Text.Wrap
                        }
                    }

                    Row {
                        id: libraryActionRow
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 8

                        CacheActionButton {
                            label: "刷新曲库"
                            enabledAction: libraryController.connected
                            onTriggered: {
                                libraryController.clearCatalogCache()
                                root.notifyCacheAction("已清空曲库列表缓存并重新同步")
                            }
                        }
                    }
                }
            }
        }
    }
}
