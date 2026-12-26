import QtQuick
import Terminaali
import TerminaaliCore

// The whole program: opens windows (the first one, Ctrl+Shift+N, and every later
// `terminaali` launch, which hands its request over instead of starting a process).
// Qt quits by itself when the last window closes.
QtObject {
    id: app

    property string startProgram: ""
    property var startArguments: []
    property string startDirectory: ""
    property string homeDirectory: ""
    property bool primary: true     // owns the saved session (a --new-process one doesn't)
    property bool plainStart: true  // no folder or command was asked for: may restore
    property string startLayout: ""  // terminaali --layout NAME
    property bool startQuick: false // started by terminaali --quick

    // Ids for tabs and panes, unique across every window (notifications point at them)
    property int lastId: 0
    function allocId() { return ++lastId }

    property Component windowComponent: Component { Main { } }

    // Open windows. Holding them here also keeps JavaScript's garbage collector away:
    // a window made by createObject(null) with nothing referring to it can be collected.
    property var windows: []

    function openWindow(directory, program, args, restoreData) {
        const w = windowComponent.createObject(null, {
            restoreData: restoreData || null,
            app: app,
            startDirectory: directory && directory.length > 0 ? directory : homeDirectory,
            startProgram: program || "",
            startArguments: args || [],
            homeDirectory: homeDirectory
        })
        windows.push(w)
        w.Component.destruction.connect(() => {
            windows = windows.filter(x => x !== w)
            // A window closed while others stay open isn't brought back
            if (windows.length > 0) saveSession()
            maybeQuit()
        })
        return w
    }

    function openLayout(name, directory) {
        Layouts.reload()
        const layout = Layouts.find(name)
        const w = openWindow(directory, "", [], layout)
        if (!layout) Qt.callLater(() => { if (w.focusedSession) w.focusedSession.say("There's no layout called “" + name + "”") })
    }

    // The colour engine follows the setting (each window tells it which screen it's on)
    property Binding modeBinding: Binding { target: ColorScheme; property: "mode"; value: Prefs.colors }

    property Connections instance: Connections {
        target: Instance
        function onLayoutRequested(name, directory) { app.openLayout(name, directory) }
        function onWindowRequested(directory, program, args) { app.openWindow(directory, program, args) }
    }

    // ---- the saved session: ~/.local/state/terminaali/session.json

    property bool dirty: false
    function markDirty() { dirty = true }

    // Once the program is on its way out, windows being torn down mustn't save over the
    // session that was just written
    property bool shuttingDown: false
    property Connections quitting: Connections {
        target: Qt.application
        function onAboutToQuit() { app.shuttingDown = true }
    }

    function saveSession() {
        if (!primary || shuttingDown) return
        const list = []
        for (const w of windows) {
            const snap = w.snapshot()
            if (snap && snap.tabs.length > 0) list.push(snap)
        }
        Config.saveSession(JSON.stringify({ version: 1, saved: new Date().toISOString(), windows: list }))
        dirty = false
    }

    // Save every so often while things change, so a crash loses little
    property Timer autosave: Timer {
        interval: 20000
        repeat: true
        running: app.primary
        onTriggered: if (app.dirty) app.saveSession()
    }
    // Logout or shutdown: save right now (C++ quits straight after)
    property Connections terminating: Connections {
        target: Config
        function onTerminating() { app.saveSession(); app.shuttingDown = true }
    }

    function restoreSession() {
        let data = null
        try { data = JSON.parse(Config.loadSession()) } catch (e) { return false }
        if (!data || !Array.isArray(data.windows) || data.windows.length === 0) return false
        let opened = 0
        for (const w of data.windows) {
            if (!w || !Array.isArray(w.tabs) || w.tabs.length === 0) continue
            openWindow(homeDirectory, "", [], w)
            opened++
        }
        return opened > 0
    }

    // ---- the drop-down quick terminal (terminaali --quick)

    property var quickWindow: null
    function toggleQuick(directory) {
        if (!quickWindow) {
            quickWindow = windowComponent.createObject(null, {
                app: app, quick: true, visible: false,
                startDirectory: directory && directory.length > 0 ? directory : homeDirectory,
                homeDirectory: homeDirectory
            })
            quickWindow.Component.destruction.connect(() => { quickWindow = null; maybeQuit() })
            quickWindow.reveal()
        } else if (!quickWindow.shownQuick) {
            quickWindow.reveal()
        } else if (!quickWindow.active) {
            quickWindow.requestActivate() // on screen but behind your focus: bring it forward
        } else {
            quickWindow.conceal()
        }
    }
    property Connections quickRequests: Connections {
        target: Instance
        function onQuickToggleRequested(directory) { app.toggleQuick(directory) }
    }

    // Terminaali runs while any window is open, the hidden quick terminal included
    function maybeQuit() {
        if (windows.length === 0 && !quickWindow) Qt.quit()
    }

    Component.onCompleted: {
        if (startQuick) {
            toggleQuick(startDirectory)
            return
        }
        if (startLayout.length > 0) {
            openLayout(startLayout, startDirectory)
            return
        }
        if (primary && plainStart && Prefs.restoreSession && restoreSession())
            return
        openWindow(startDirectory, startProgram, startArguments)
    }
}
