import QtQuick
import QtQuick.Window
import Terminaali

// How far along a program says it is (see TerminalView's progressState)
Item {
    id: line
    property int mode: 0 // 1 going, 2 failed, 3 can't tell how far, 4 paused
    property int value: 0
    height: 3
    Rectangle { anchors.fill: parent; radius: 1.5; color: Theme.outline; opacity: 0.5 }
    Rectangle {
        height: parent.height
        radius: 1.5
        color: line.mode === 2 ? Theme.red : line.mode === 4 ? Theme.yellow : Theme.blue
        // Can't tell: a short piece steps along, in a few steps rather than smoothly, as each
        // one redraws the window
        x: line.mode === 3 ? (line.width - width) * [0, 0.25, 0.5, 0.75, 1, 0.75, 0.5, 0.25][step.at] : 0
        width: line.mode === 3 ? line.width * 0.3 : Math.max(height, line.width * line.value / 100)
        Behavior on width { enabled: line.mode !== 3; NumberAnimation { duration: Theme.fast } }
    }
    Timer {
        id: step
        property int at: 0
        interval: 350
        repeat: true
        running: line.visible && line.mode === 3 && line.Window.window !== null && line.Window.window.active
        onTriggered: at = (at + 1) % 8
    }
}
