import QtQuick
import Terminaali

// M3 switch: the handle grows and shows a check when on, and squishes while pressed.
// (Kuva's, with the check drawn instead of an icon.)
Item {
    id: root
    property bool checked: false
    signal toggled()
    implicitWidth: 52
    implicitHeight: 32

    Rectangle {
        anchors.fill: parent
        radius: height / 2
        color: root.checked ? Theme.blue : Theme.surfaceHigh
        border.color: root.checked ? Theme.blue : Theme.outline
        border.width: 2
        Behavior on color { ColorAnimation { duration: Theme.fast } }

        Rectangle {
            id: handle
            property real d: mouse.pressed ? 28 : root.checked ? 24 : 16
            width: d; height: d; radius: d / 2
            anchors.verticalCenter: parent.verticalCenter
            x: root.checked ? parent.width - d - (32 - d) / 2 : (32 - d) / 2
            color: root.checked ? Theme.crust : Theme.textMuted
            Behavior on x { NumberAnimation { duration: Theme.medium; easing.type: Easing.OutBack; easing.overshoot: 1.6 } }
            Behavior on d { NumberAnimation { duration: Theme.medium; easing.type: Easing.OutBack; easing.overshoot: 1.6 } }
            Behavior on color { ColorAnimation { duration: Theme.fast } }
            // Check mark
            Item {
                anchors.centerIn: parent
                width: 12; height: 12
                opacity: root.checked ? 1 : 0
                Behavior on opacity { NumberAnimation { duration: Theme.fast } }
                Rectangle { x: 1; y: 6; width: 5; height: 2; radius: 1; rotation: 45; color: Theme.blue; transformOrigin: Item.Right }
                Rectangle { x: 4; y: 5; width: 9; height: 2; radius: 1; rotation: -50; color: Theme.blue; transformOrigin: Item.Left }
            }
        }
    }
    MouseArea {
        id: mouse
        anchors.fill: parent
        anchors.margins: -6
        cursorShape: Qt.PointingHandCursor
        onClicked: root.toggled()
    }
}
