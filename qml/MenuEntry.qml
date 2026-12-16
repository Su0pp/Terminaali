import QtQuick
import Terminaali

// One row in a menu
Rectangle {
    id: entry
    property string label
    property string shortcut
    property bool enabled: true
    signal triggered
    width: parent ? parent.width : 0
    height: visible ? 38 : 0
    radius: Theme.radiusSmall
    color: area.containsMouse && entry.enabled ? Theme.surfaceHigh : "transparent"
    opacity: entry.enabled ? 1 : 0.4
    Behavior on color { ColorAnimation { duration: Theme.fast } }

    Text {
        anchors { left: parent.left; leftMargin: 14; verticalCenter: parent.verticalCenter }
        text: entry.label
        color: Theme.text
        font { family: Theme.uiFont; pixelSize: 14 }
    }
    Text {
        anchors { right: parent.right; rightMargin: 14; verticalCenter: parent.verticalCenter }
        text: entry.shortcut
        color: Theme.muted
        font { family: Theme.uiFont; pixelSize: 12 }
    }
    MouseArea {
        id: area
        anchors.fill: parent
        hoverEnabled: true
        enabled: entry.enabled
        cursorShape: Qt.PointingHandCursor
        onClicked: entry.triggered()
    }
}
