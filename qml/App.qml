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

    // Ids for tabs and panes, unique across every window (notifications point at them)
    property int lastId: 0
    function allocId() { return ++lastId }

    property Component windowComponent: Component { Main { } }

    // Open windows. Holding them here also keeps JavaScript's garbage collector away:
    // a window made by createObject(null) with nothing referring to it can be collected.
    property var windows: []

    function openWindow(directory, program, args) {
        const w = windowComponent.createObject(null, {
            app: app,
            startDirectory: directory && directory.length > 0 ? directory : homeDirectory,
            startProgram: program || "",
            startArguments: args || [],
            homeDirectory: homeDirectory
        })
        windows.push(w)
        w.Component.destruction.connect(() => { windows = windows.filter(x => x !== w) })
        return w
    }

    // The colour engine follows the setting (each window tells it which screen it's on)
    property Binding modeBinding: Binding { target: ColorScheme; property: "mode"; value: Prefs.colors }

    property Connections instance: Connections {
        target: Instance
        function onWindowRequested(directory, program, args) { app.openWindow(directory, program, args) }
    }

    Component.onCompleted: openWindow(startDirectory, startProgram, startArguments)
}
