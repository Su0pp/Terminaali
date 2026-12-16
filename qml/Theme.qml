pragma Singleton
import QtQuick
import TerminaaliCore

// Tokyo Night, or turned towards the wallpaper by ColorScheme (the engine Kansio, Kuva,
// Mittari and Muistio share). Names match what the rest of Terminaali already used.
QtObject {
    id: theme
    readonly property var c: ColorScheme.colors
    function pick(name, fallback) { const v = c ? c[name] : undefined; return v !== undefined ? v : fallback }
    function withAlpha(col, a) { return Qt.rgba(col.r, col.g, col.b, a) }

    readonly property color crust: pick("bgDark", "#16161e")
    readonly property color base: pick("bg", "#1a1b26")
    readonly property color surface: pick("surface", "#1f2335")
    readonly property color surfaceHigh: pick("surfaceHighest", "#292e42")
    readonly property color outline: pick("outline", "#3b4261")
    readonly property color muted: pick("textFaint", "#565f89")
    readonly property color textMuted: pick("textMuted", "#737aa2")
    readonly property color subtext: pick("textDim", "#a9b1d6")
    readonly property color text: pick("text", "#c0caf5")
    readonly property color blue: pick("blue", "#7aa2f7")
    readonly property color cyan: pick("cyan", "#7dcfff")
    readonly property color magenta: pick("purple", "#bb9af7")
    readonly property color green: pick("green", "#9ece6a")
    readonly property color yellow: pick("yellow", "#e0af68")
    readonly property color red: pick("red", "#f7768e")
    readonly property color orange: pick("orange", "#ff9e64")
    readonly property color primaryContainer: pick("primaryContainer", "#2f3f6b")
    readonly property color selection: Qt.tint(primaryContainer, withAlpha(blue, 0.16))


    // Terminal palette: black red green yellow blue magenta cyan white, then bright
    readonly property var tokyoAnsi: [
        "#15161e", "#f7768e", "#9ece6a", "#e0af68", "#7aa2f7", "#bb9af7", "#7dcfff", "#a9b1d6",
        "#414868", "#ff899d", "#9fe044", "#faba4a", "#8db0ff", "#c7a9ff", "#a4daff", "#c0caf5"
    ]

    // Material 3 Expressive shape scale
    readonly property real radiusSmall: 12
    readonly property real radiusMedium: 18
    readonly property real radiusLarge: 28
    readonly property real radiusFull: 999

    readonly property string uiFont: "Inter"
    readonly property var monoFonts: ["JetBrainsMono Nerd Font", "JetBrains Mono", "monospace"]

    readonly property int fast: 160
    readonly property int medium: 280
}
