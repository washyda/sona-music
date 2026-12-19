pragma Singleton
import QtQuick

QtObject {
    id: theme

    readonly property bool isDark: {
        if (typeof settingsStore === "undefined" || !settingsStore)
            return true
        if (settingsStore.themeMode === "dark")
            return true
        if (settingsStore.themeMode === "light")
            return false
        return Qt.styleHints.colorScheme === Qt.ColorScheme.Dark
    }

    // 6 YesPlayMusic-inspired accent swatches
    readonly property var accentPresets: ({
        lilac: { name: "丁香紫", color: "#9B7CFF", soft: "#B9A4FF", dark: "#7D5BE6" },
        sky:   { name: "晴空蓝", color: "#335EEA", soft: "#6C8DFF", dark: "#2447C4" },
        mint:  { name: "薄荷青", color: "#19B886", soft: "#4CD4A8", dark: "#129168" },
        sun:   { name: "琥珀金", color: "#EAA126", soft: "#F6BE5C", dark: "#C98212" },
        rose:  { name: "绯樱粉", color: "#EA4C89", soft: "#F47BA9", dark: "#C7326B" },
        flame: { name: "珊瑚橘", color: "#FF5E3A", soft: "#FF896E", dark: "#D84220" }
    })

    readonly property string currentAccentKey: (typeof settingsStore !== "undefined" && settingsStore)
        ? settingsStore.accentPreset
        : "sky"

    readonly property color accent: {
        const entry = accentPresets[currentAccentKey] || accentPresets.sky
        return entry.color
    }
    readonly property color accentSoft: {
        const entry = accentPresets[currentAccentKey] || accentPresets.sky
        return entry.soft
    }
    readonly property color accentBg: Qt.rgba(accent.r, accent.g, accent.b, isDark ? 0.16 : 0.12)
    readonly property color accentBorder: Qt.rgba(accent.r, accent.g, accent.b, isDark ? 0.42 : 0.32)

    // Core YesPlayMusic neutral surfaces (clean matte dark / bright paper light)
    readonly property color bgBase: isDark ? "#141519" : "#FFFFFF"
    readonly property color bgSidebar: isDark ? "#191A20" : "#F5F6FA"
    readonly property color bgElevated: isDark ? "#1F2128" : "#F8F9FC"
    readonly property color bgCard: isDark ? "#23262F" : "#FFFFFF"
    readonly property color bgCardHover: isDark ? "#2B2F3B" : "#F1F3F9"
    readonly property color bgInput: isDark ? "#262933" : "#EFF1F6"
    readonly property color bgDock: isDark ? "#1B1D24" : "#FAFBFD"

    readonly property color borderSubtle: isDark ? Qt.rgba(1, 1, 1, 0.08) : Qt.rgba(0, 0, 0, 0.07)
    readonly property color borderStrong: isDark ? Qt.rgba(1, 1, 1, 0.16) : Qt.rgba(0, 0, 0, 0.14)

    readonly property color textPrimary: isDark ? "#F5F6FA" : "#111318"
    readonly property color textSecondary: isDark ? "#A4AAB8" : "#5F6676"
    readonly property color textMuted: isDark ? "#707787" : "#939AA9"

    readonly property color heartColor: "#EA4C89"
    readonly property color successColor: "#19B886"
    readonly property color warningColor: "#EAA126"
    readonly property color dangerColor: "#F04E5E"

    // Ambient album tint (used subtly on hero banners & Now Playing backdrop)
    readonly property bool useDynamicCover: typeof settingsStore !== "undefined" && !!settingsStore
        && settingsStore.dynamicBackground
        && typeof coverColors !== "undefined" && !!coverColors
    readonly property color dynamicPrimary: useDynamicCover ? coverColors.primaryColor : accent
    readonly property color dynamicSecondary: useDynamicCover ? coverColors.secondaryColor : accentSoft
    readonly property color dynamicAccent: useDynamicCover ? coverColors.ambientTint : accent

    function coverUrl(coverId, size) {
        if (!coverId || coverId.length === 0)
            return ""
        const gen = (typeof coverCache !== "undefined" && coverCache) ? coverCache.cacheGeneration : 0
        const suffix = gen > 0 ? ("&v=" + gen) : ""
        return "image://cover/" + encodeURIComponent(coverId) + "?size=" + (size || 320) + suffix
    }

    function formatDurationMs(ms) {
        const totalSec = Math.max(0, Math.floor(ms / 1000))
        const h = Math.floor(totalSec / 3600)
        const m = Math.floor((totalSec % 3600) / 60)
        const s = totalSec % 60
        const ss = (s < 10 ? "0" : "") + s
        if (h > 0)
            return h + ":" + (m < 10 ? "0" : "") + m + ":" + ss
        return m + ":" + ss
    }

    // Shape & spacing tokens
    readonly property int radiusSm: 8
    readonly property int radiusMd: 12
    readonly property int radiusLg: 16
    readonly property int radiusXl: 22

    readonly property int sidebarWidth: 224
    readonly property int topBarHeight: 62
    readonly property int dockHeight: 78

    // Typography helpers
    readonly property string fontFamily: Qt.platform.os === "osx"
        ? "SF Pro Display"
        : "Inter, Noto Sans CJK SC, Sans Serif"
}
