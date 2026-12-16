import QtQuick
import QtQuick.Window
import Terminaali

Window {
    id: window
    width: 960
    height: 620
    minimumWidth: 360
    minimumHeight: 220
    visible: true
    color: Theme.crust
    title: term.title.length > 0 ? term.title + " — Terminaali" : "Terminaali"

    property string startProgram: ""
    property var startArguments: []
    property string startDirectory: ""

    // Header: becomes the tab bar in stage 3
    Item {
        id: header
        anchors { left: parent.left; right: parent.right; top: parent.top }
        height: 44

        Row {
            anchors { left: parent.left; leftMargin: 14; verticalCenter: parent.verticalCenter }
            spacing: 10

            Item {
                width: 24; height: 24
                anchors.verticalCenter: parent.verticalCenter
                Cookie {
                    anchors.fill: parent
                    color: term.running ? Theme.blue : Theme.muted
                    RotationAnimation on rotation {
                        from: 0; to: 360; duration: 24000
                        loops: Animation.Infinite
                        running: bellFlash.running
                    }
                }
                Text {
                    anchors.centerIn: parent
                    anchors.verticalCenterOffset: -1
                    text: "›_"
                    color: Theme.base
                    font { family: Theme.monoFonts[1]; pixelSize: 11; weight: Font.Black }
                }
            }
        }

        // Title pill
        Rectangle {
            id: titlePill
            anchors.centerIn: parent
            height: 30
            width: Math.min(titleText.implicitWidth + 36, parent.width - 140)
            radius: Theme.radiusFull
            color: Theme.surface
            Behavior on width { NumberAnimation { duration: Theme.medium; easing.type: Easing.OutBack; easing.overshoot: 1.2 } }

            Text {
                id: titleText
                anchors.centerIn: parent
                width: Math.min(implicitWidth, parent.width - 36)
                elide: Text.ElideMiddle
                text: term.title.length > 0 ? term.title : "Terminaali"
                color: Theme.subtext
                font { family: Theme.uiFont; pixelSize: 13; weight: Font.Medium }
            }
        }

        Text {
            anchors { right: parent.right; rightMargin: 16; verticalCenter: parent.verticalCenter }
            text: term.columns + " × " + term.rows
            color: Theme.muted
            opacity: sizeBadge.running ? 1 : 0
            font { family: Theme.uiFont; pixelSize: 12 }
            Behavior on opacity { NumberAnimation { duration: Theme.medium } }
            Timer { id: sizeBadge; interval: 900 }
        }
    }

    // The terminal sits on a rounded surface, Material 3 Expressive style
    Rectangle {
        id: surface
        anchors { fill: parent; topMargin: header.height; leftMargin: 8; rightMargin: 8; bottomMargin: 8 }
        radius: Theme.radiusLarge
        color: Theme.base
        border.width: bellFlash.running ? 2 : 0
        border.color: Theme.yellow

        TerminalView {
            id: term
            anchors { fill: parent; margins: 16; topMargin: 14; bottomMargin: 12 }
            focus: true
            program: window.startProgram
            arguments: window.startArguments
            workingDirectory: window.startDirectory
            fontFamilies: Theme.monoFonts
            fontSize: Theme.monoSize
            foreground: Theme.text
            background: Theme.base
            cursorColor: Theme.text
            cursorTextColor: Theme.base
            ansiColors: Theme.ansi

            onFinished: Qt.quit()
            onBell: bellFlash.restart()
            onGridChanged: sizeBadge.restart()
        }

        Timer { id: bellFlash; interval: 180 }
    }

    Component.onCompleted: term.forceActiveFocus()
}
