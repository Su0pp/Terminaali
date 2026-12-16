pragma Singleton
import QtQuick

// Tokyo Night, shared with Kansio, Kuva, Mittari and Muistio
QtObject {
    readonly property color crust: "#16161e"
    readonly property color base: "#1a1b26"
    readonly property color surface: "#1f2335"
    readonly property color surfaceHigh: "#292e42"
    readonly property color outline: "#3b4261"
    readonly property color muted: "#565f89"
    readonly property color subtext: "#a9b1d6"
    readonly property color text: "#c0caf5"
    readonly property color blue: "#7aa2f7"
    readonly property color cyan: "#7dcfff"
    readonly property color magenta: "#bb9af7"
    readonly property color green: "#9ece6a"
    readonly property color yellow: "#e0af68"
    readonly property color red: "#f7768e"
    readonly property color orange: "#ff9e64"
    readonly property color primaryContainer: "#2e3c64"
    readonly property color selection: "#33467c"

    // Terminal palette: black red green yellow blue magenta cyan white, then bright
    readonly property var ansi: [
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
    readonly property real monoSize: 11.5

    readonly property int fast: 160
    readonly property int medium: 280
}
