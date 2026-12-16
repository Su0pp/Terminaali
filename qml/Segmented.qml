import QtQuick
import Terminaali

// M3 Expressive connected button group: the chosen one fills and rounds out
Row {
    id: root
    property var options: []     // [{ label, value }]
    property var value
    signal picked(var value)
    spacing: 2

    Repeater {
        model: root.options
        delegate: Rectangle {
            required property var modelData
            required property int index
            readonly property bool chosen: modelData.value === root.value
            readonly property bool first: index === 0
            readonly property bool last: index === root.options.length - 1
            width: Math.max(64, label.implicitWidth + 28)
            height: 36
            // The chosen one becomes a full pill; the others stay softer squares
            radius: chosen ? 18 : 10
            Behavior on radius { NumberAnimation { duration: Theme.medium; easing.type: Easing.OutBack; easing.overshoot: 1.5 } }
            color: chosen ? Theme.blue : area.containsMouse ? Theme.surfaceHigh : Theme.surface
            Behavior on color { ColorAnimation { duration: Theme.fast } }
            Text {
                id: label
                anchors.centerIn: parent
                text: modelData.label
                color: chosen ? Theme.crust : Theme.subtext
                font { family: Theme.uiFont; pixelSize: 13; weight: chosen ? Font.DemiBold : Font.Medium }
            }
            MouseArea {
                id: area
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: root.picked(modelData.value)
            }
        }
    }
}
