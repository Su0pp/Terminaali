pragma Singleton
import QtQuick
import Terminaali
import TerminaaliCore

// Settings, read from and written straight back to Config (~/.config/terminaali/terminaali.conf)
QtObject {
    id: prefs

    // Colours
    property string colors: Config.value("colors", "wallpaper")          // "wallpaper" | "tokyonight"
    property bool ansiFollow: Config.value("ansiFollow", true)             // terminal colours follow too
    property real opacity: Config.value("opacity", 1.0)
    // Text
    property string fontFamily: Config.value("fontFamily", "")             // "" = JetBrains Mono, then monospace
    property real fontSize: Config.value("fontSize", 11.5)
    property real lineHeight: Config.value("lineHeight", 1.0)
    // Cursor
    property int cursorStyle: Config.value("cursorStyle", 0)               // 0 block, 1 underline, 2 bar
    property bool cursorBlink: Config.value("cursorBlink", true)
    // Scrolling
    property int scrollback: Config.value("scrollback", 10000)
    property real wheelLines: Config.value("wheelLines", 5)
    // Shell and tabs
    property string shell: Config.value("shell", "")                       // "" = your login shell
    property string newTabDir: Config.value("newTabDir", "current")        // "current" | "home"
    property bool hideTabBar: Config.value("hideTabBar", false)            // while there's one tab
    property bool shellIntegration: Config.value("shellIntegration", true) // set up fish automatically
    property bool stickyCommand: Config.value("stickyCommand", true) // shell integration: the command above long output
    property bool programsCopy: Config.value("programsCopy", true) // OSC 52: set the clipboard
    property bool programsPaste: Config.value("programsPaste", false) // OSC 52: read it
    property bool inlineImages: Config.value("inlineImages", true) // kitty graphics and sixel
    property string editorCommand: Config.value("editorCommand", "")       // "" = the first one installed
    property string pasteWarning: Config.value("pasteWarning", "run")      // "run" | "always" | "off"
    property var paletteRecent: Config.value("paletteRecent", "").split(",").filter(s => s.length > 0) // used last, first
    // Startup
    property bool restoreSession: Config.value("restoreSession", true)     // bring back last time's windows
    property bool restoreContent: Config.value("restoreContent", true)     // ...with what was in each pane
    // Quick terminal
    property real quickHeight: Config.value("quickHeight", 0.4)            // of the screen
    property bool quickHideOnBlur: Config.value("quickHideOnBlur", true)
    property bool quickEscapeHides: Config.value("quickEscapeHides", true)
    // Windows (read at start-up)
    property bool singleInstance: Config.value("singleInstance", true)
    // Alerts
    property bool confirmClose: Config.value("confirmClose", true)
    property bool notifyDone: Config.value("notifyDone", true)
    property int notifyAfter: Config.value("notifyAfter", 10)
    property bool bellFlash: Config.value("bellFlash", true)
    // Drawing (read at start-up)
    property string renderer: Config.value("renderer", "gpu")              // "gpu" | "software"
    property string startedWith: ""
    property bool startedSingle: true
    Component.onCompleted: { startedWith = renderer; startedSingle = singleInstance }

    onColorsChanged: Config.setValue("colors", colors)
    onAnsiFollowChanged: Config.setValue("ansiFollow", ansiFollow)
    onOpacityChanged: Config.setValue("opacity", opacity)
    onFontFamilyChanged: Config.setValue("fontFamily", fontFamily)
    onFontSizeChanged: Config.setValue("fontSize", fontSize)
    onLineHeightChanged: Config.setValue("lineHeight", lineHeight)
    onCursorStyleChanged: Config.setValue("cursorStyle", cursorStyle)
    onCursorBlinkChanged: Config.setValue("cursorBlink", cursorBlink)
    onScrollbackChanged: Config.setValue("scrollback", scrollback)
    onWheelLinesChanged: Config.setValue("wheelLines", wheelLines)
    onShellChanged: Config.setValue("shell", shell)
    onNewTabDirChanged: Config.setValue("newTabDir", newTabDir)
    onHideTabBarChanged: Config.setValue("hideTabBar", hideTabBar)
    onShellIntegrationChanged: Config.setValue("shellIntegration", shellIntegration)
    onStickyCommandChanged: Config.setValue("stickyCommand", stickyCommand)
    onProgramsCopyChanged: Config.setValue("programsCopy", programsCopy)
    onProgramsPasteChanged: Config.setValue("programsPaste", programsPaste)
    onInlineImagesChanged: Config.setValue("inlineImages", inlineImages)
    onEditorCommandChanged: Config.setValue("editorCommand", editorCommand)
    onPasteWarningChanged: Config.setValue("pasteWarning", pasteWarning)
    onPaletteRecentChanged: Config.setValue("paletteRecent", paletteRecent.join(","))
    onRestoreSessionChanged: Config.setValue("restoreSession", restoreSession)
    onRestoreContentChanged: Config.setValue("restoreContent", restoreContent)
    onQuickHeightChanged: Config.setValue("quickHeight", quickHeight)
    onQuickHideOnBlurChanged: Config.setValue("quickHideOnBlur", quickHideOnBlur)
    onQuickEscapeHidesChanged: Config.setValue("quickEscapeHides", quickEscapeHides)
    onSingleInstanceChanged: Config.setValue("singleInstance", singleInstance)
    onConfirmCloseChanged: Config.setValue("confirmClose", confirmClose)
    onNotifyDoneChanged: Config.setValue("notifyDone", notifyDone)
    onNotifyAfterChanged: Config.setValue("notifyAfter", notifyAfter)
    onBellFlashChanged: Config.setValue("bellFlash", bellFlash)
    onRendererChanged: Config.setValue("renderer", renderer)

    // Looks that depend on these settings
    readonly property color windowColor: Theme.withAlpha(Theme.crust, opacity)
    readonly property color cardColor: Theme.withAlpha(Theme.base, opacity)
    readonly property var termFonts: fontFamily.length > 0 ? [fontFamily].concat(Theme.monoFonts) : Theme.monoFonts
    // The first of those that's installed, for places that take one family name
    readonly property string termFontName: {
        const have = Qt.fontFamilies()
        for (const f of termFonts) if (have.indexOf(f) >= 0) return f
        return "monospace"
    }
    readonly property bool ansiFromWallpaper: ansiFollow && ColorScheme.fromWallpaper
    // Colours lean towards the wallpaper but stay apart; black and the greys come from the theme
    readonly property var ansi: {
        if (!ansiFromWallpaper) return Theme.tokyoAnsi
        const h = ColorScheme.harmonized(Theme.tokyoAnsi)
        h[0] = Theme.crust; h[7] = Theme.subtext; h[8] = Qt.lighter(Theme.outline, 1.15); h[15] = Theme.text
        return h
    }

    function resetAll() {
        Config.reset()
        colors = "wallpaper"; ansiFollow = true; opacity = 1.0
        fontFamily = ""; fontSize = 11.5; lineHeight = 1.0
        cursorStyle = 0; cursorBlink = true
        scrollback = 10000; wheelLines = 5
        shell = ""; newTabDir = "current"; hideTabBar = false; singleInstance = true; shellIntegration = true
        inlineImages = true; stickyCommand = true; programsCopy = true; programsPaste = false
        editorCommand = ""; pasteWarning = "run"; paletteRecent = []
        restoreSession = true; restoreContent = true
        quickHeight = 0.4; quickHideOnBlur = true; quickEscapeHides = true
        confirmClose = true; notifyDone = true; notifyAfter = 10; bellFlash = true
        renderer = "gpu"
    }

    // The shell setting as program + arguments ("" = the login shell)
    function shellCommand() {
        const parts = shell.trim().split(/\s+/).filter(p => p.length > 0)
        const program = parts.length > 0 ? Config.findShell(parts[0]) : ""
        return { program: program, args: program.length > 0 ? parts.slice(1) : [] } // "" = your login shell
    }
}
