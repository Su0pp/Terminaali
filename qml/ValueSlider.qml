import QtQuick
import Terminaali

// M3 Expressive slider: thick track split by a tall handle bar
Item {
    id: root
    property real from: 0
    property real to: 1
    property real stepSize: 0.1
    property real value: 0
    signal moved(real value)
    implicitWidth: 220
    implicitHeight: 36

    readonly property real frac: (value - from) / (to - from)
    readonly property real handleX: frac * (width - 4)

    Rectangle {
        // filled part
        x: 0
        width: Math.max(0, root.handleX - 6)
        height: 16
        anchors.verticalCenter: parent.verticalCenter
        radius: 8
        color: Theme.blue
        visible: width > 0
    }
    Rectangle {
        // rest
        x: root.handleX + 10
        width: Math.max(0, root.width - x)
        height: 16
        anchors.verticalCenter: parent.verticalCenter
        radius: 8
        color: Theme.surfaceHigh
        visible: width > 0
    }
    Rectangle {
        x: root.handleX
        width: area.pressed ? 3 : 4
        height: 36
        radius: 2
        anchors.verticalCenter: parent.verticalCenter
        color: Theme.blue
        Behavior on width { NumberAnimation { duration: Theme.fast } }
    }
    MouseArea {
        id: area
        anchors.fill: parent
        anchors.margins: -6
        cursorShape: Qt.PointingHandCursor
        function set(mx) {
            const f = Math.max(0, Math.min(1, (mx - 6) / (root.width)))
            let v = root.from + f * (root.to - root.from)
            v = Math.round(v / root.stepSize) * root.stepSize
            v = Math.max(root.from, Math.min(root.to, v))
            if (Math.abs(v - root.value) > 1e-9) root.moved(Number(v.toFixed(4)))
        }
        onPressed: (m) => set(m.x)
        onPositionChanged: (m) => { if (pressed) set(m.x) }
    }
}
