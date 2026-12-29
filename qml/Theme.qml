import QtQuick

QtObject {
    id: theme

    property string mode: Settings ? Settings.themeMode : "system"
    readonly property SystemPalette sys: SystemPalette { colorGroup: SystemPalette.Active }

    readonly property var schemes: [
        { id: "system",          name: "Follow System" },
        { id: "dark",            name: "Midnight Dark" },
        { id: "light",           name: "Clean Light" },
        { id: "cappuccino",      name: "Cappuccino" },
        { id: "forest",          name: "Deep Forest" },
        { id: "tokyo-night",     name: "Tokyo Night" },
        { id: "nord",            name: "Nord" },
        { id: "gruvbox-dark",    name: "Gruvbox Dark" },
        { id: "dracula",         name: "Dracula" },
        { id: "solarized-light", name: "Solarized Light" },
        { id: "latte-cream",     name: "Latte Cream" }
    ]

    readonly property var presetMap: ({
        "dark": {
            dark: true,
            windowBg: "#17191d", editorBg: "#121417", sidebarBg: "#0d0f12", surfaceBg: "#21252d",
            text: "#d4dae4", boldText: "#f2c572", accent: "#62a0ea", urgent: "#f66151",
            codeBg: "#202530", codeBorder: "#363f52", inlineCodeText: "#a9c8ff",
            headings: ["#78aef9", "#c49bf7", "#e8b96c"]
        },
        "light": {
            dark: false,
            windowBg: "#f2f4f7", editorBg: "#ffffff", sidebarBg: "#f6f7f9", surfaceBg: "#e9edf3",
            text: "#24292f", boldText: "#0b0e14", accent: "#1c71d8", urgent: "#c01c28",
            codeBg: "#edf1f7", codeBorder: "#cfd8e3", inlineCodeText: "#0b4ea2",
            headings: ["#1a5fb4", "#6b3896", "#a65d00"]
        },
        "cappuccino": {
            dark: true,
            windowBg: "#1c1511", editorBg: "#241b16", sidebarBg: "#18110d", surfaceBg: "#31251e",
            text: "#e9d7c3", boldText: "#f09b75", accent: "#e39d5c", urgent: "#e06c58",
            codeBg: "#352820", codeBorder: "#543f32", inlineCodeText: "#f2be85",
            headings: ["#ebb073", "#d9825b", "#c9ba82"]
        },
        "forest": {
            dark: true,
            windowBg: "#111a14", editorBg: "#16221b", sidebarBg: "#0e1611", surfaceBg: "#203026",
            text: "#d4e6d8", boldText: "#e2d275", accent: "#58c982", urgent: "#e06c75",
            codeBg: "#213328", codeBorder: "#375442", inlineCodeText: "#8ce0a8",
            headings: ["#6bd992", "#a2de86", "#ded073"]
        },
        "tokyo-night": {
            dark: true,
            windowBg: "#121422", editorBg: "#171a2d", sidebarBg: "#0f111d", surfaceBg: "#222742",
            text: "#c2ccf5", boldText: "#ff9e64", accent: "#7aa2f7", urgent: "#f7768e",
            codeBg: "#252b4a", codeBorder: "#3f4975", inlineCodeText: "#7dcfff",
            headings: ["#7aa2f7", "#c084fc", "#f0b35e"]
        },
        "nord": {
            dark: true,
            windowBg: "#242b36", editorBg: "#2b3340", sidebarBg: "#212832", surfaceBg: "#374152",
            text: "#d8e0eb", boldText: "#ebcb8b", accent: "#88c0d0", urgent: "#e5858c",
            codeBg: "#3a4557", codeBorder: "#4e5c73", inlineCodeText: "#9fd0cf",
            headings: ["#88c0d0", "#9db4d6", "#ebcb8b"]
        },
        "gruvbox-dark": {
            dark: true,
            windowBg: "#1e1c1a", editorBg: "#282623", sidebarBg: "#1a1816", surfaceBg: "#3a3631",
            text: "#e5d5ad", boldText: "#fe8019", accent: "#fe8019", urgent: "#fb4934",
            codeBg: "#3b3630", codeBorder: "#595047", inlineCodeText: "#b8bb26",
            headings: ["#fabd2f", "#fe8019", "#8ec07c"]
        },
        "dracula": {
            dark: true,
            windowBg: "#1d1828", editorBg: "#262034", sidebarBg: "#191423", surfaceBg: "#352d48",
            text: "#ede9f7", boldText: "#ffb86c", accent: "#bd93f9", urgent: "#ff5555",
            codeBg: "#382f4e", codeBorder: "#554875", inlineCodeText: "#8be9fd",
            headings: ["#bd93f9", "#ff79c6", "#50fa7b"]
        },
        "solarized-light": {
            dark: false,
            windowBg: "#eee8d5", editorBg: "#fdf6e3", sidebarBg: "#f3ecd8", surfaceBg: "#e6dfc9",
            text: "#3f535a", boldText: "#073642", accent: "#1e74b5", urgent: "#cb2e2b",
            codeBg: "#ebe4cf", codeBorder: "#cfc6ad", inlineCodeText: "#156e68",
            headings: ["#1e74b5", "#5c61b5", "#8c6600"]
        },
        "latte-cream": {
            dark: false,
            windowBg: "#ece2d4", editorBg: "#f8f2e8", sidebarBg: "#efe5d8", surfaceBg: "#e4d7c5",
            text: "#453328", boldText: "#1e130c", accent: "#b55d2c", urgent: "#c23b2b",
            codeBg: "#eadfce", codeBorder: "#cfbda7", inlineCodeText: "#8a421c",
            headings: ["#b55d2c", "#7c5a2b", "#3d734b"]
        }
    })

    readonly property var activePreset: presetMap[mode] || null
    readonly property real sysLuma: 0.299 * sys.window.r + 0.587 * sys.window.g + 0.114 * sys.window.b
    readonly property bool isDark: activePreset ? activePreset.dark : (sysLuma < 0.5)

    readonly property color windowBg: activePreset ? activePreset.windowBg : sys.window
    readonly property color editorBg: activePreset ? activePreset.editorBg : sys.base
    readonly property color sidebarBg: activePreset ? activePreset.sidebarBg : (isDark
        ? Qt.rgba(windowBg.r * 0.90, windowBg.g * 0.90, windowBg.b * 0.90, 1)
        : Qt.rgba(windowBg.r * 0.96, windowBg.g * 0.96, windowBg.b * 0.96, 1))
    readonly property color toolbarBg: windowBg
    readonly property color surfaceBg: activePreset ? activePreset.surfaceBg : (isDark ? "#262934" : "#e8ecf2")

    readonly property color text: activePreset ? activePreset.text : sys.text
    readonly property color boldText: activePreset ? activePreset.boldText : (isDark ? "#e8c07a" : "#0b0e14")
    readonly property color secondary: Qt.rgba(text.r, text.g, text.b, 0.62)
    readonly property color subtle: Qt.rgba(text.r, text.g, text.b, 0.40)
    readonly property color border: Qt.rgba(text.r, text.g, text.b, isDark ? 0.16 : 0.14)
    readonly property color hoverBg: Qt.rgba(text.r, text.g, text.b, isDark ? 0.09 : 0.06)
    readonly property color activeBg: Qt.rgba(accent.r, accent.g, accent.b, isDark ? 0.24 : 0.15)

    readonly property color accent: {
        if (activePreset) return activePreset.accent
        const h = sys.highlight
        const sat = Math.max(h.r, h.g, h.b) - Math.min(h.r, h.g, h.b)
        if (sat > 0.12) return h
        return isDark ? "#62a0ea" : "#2b73d9"
    }
    readonly property real accentLuma: 0.299 * accent.r + 0.587 * accent.g + 0.114 * accent.b
    readonly property color accentText: accentLuma > 0.52 ? sidebarBg : "#ffffff"
    readonly property color selectionBg: Qt.rgba(accent.r, accent.g, accent.b, isDark ? 0.34 : 0.24)
    readonly property color urgent: activePreset ? activePreset.urgent : (isDark ? "#f66151" : "#c01c28")
    readonly property color urgentBg: Qt.rgba(urgent.r, urgent.g, urgent.b, isDark ? 0.18 : 0.10)

    readonly property color codeBg: activePreset ? activePreset.codeBg : (isDark
        ? Qt.rgba(Math.min(1, editorBg.r + 0.08), Math.min(1, editorBg.g + 0.09), Math.min(1, editorBg.b + 0.12), 1)
        : Qt.rgba(Math.max(0, editorBg.r - 0.06), Math.max(0, editorBg.g - 0.05), Math.max(0, editorBg.b - 0.03), 1))
    readonly property color codeBorder: activePreset ? activePreset.codeBorder : Qt.rgba(text.r, text.g, text.b, isDark ? 0.24 : 0.18)
    readonly property color inlineCodeText: activePreset ? activePreset.inlineCodeText : (isDark ? Qt.lighter(accent, 1.25) : Qt.darker(accent, 1.2))

    readonly property color searchBg: isDark ? Qt.rgba(0.95, 0.78, 0.2, 0.24) : Qt.rgba(0.98, 0.84, 0.25, 0.45)
    readonly property color activeSearchBg: isDark ? Qt.rgba(0.95, 0.55, 0.10, 0.42) : Qt.rgba(0.98, 0.65, 0.18, 0.72)

    readonly property var headingColors: activePreset ? activePreset.headings : (isDark
        ? ["#7aa2f7", "#bb9af7", "#e0af68"]
        : ["#1a5fb4", "#613583", "#a55c00"])

    readonly property string fontFamily: Qt.application.font.family
    readonly property int uiFontSize: 13
    readonly property int smallFontSize: 11
    readonly property int radius: 6
}
