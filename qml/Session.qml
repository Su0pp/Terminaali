import QtQuick
import Terminaali

// One tab's terminal, with its scrollbar, jump button and hints
Item {
    id: session
    property int uid: -1
    property string customTitle: ""
    property string homeDirectory: ""
    property alias term: term
    property alias program: term.program
    property alias arguments: term.arguments
    property alias workingDirectory: term.workingDirectory
    property bool current: false
    property bool hasActivity: false
    property bool hasBell: false

    signal closeRequested
    signal contextMenuRequested(real x, real y)

    // Tab title: one you gave it, else what the shell says, else what's running or where
    readonly property string shortDirectory: {
        const d = term.currentDirectory
        if (d.length === 0) return ""
        if (d === homeDirectory) return "~"
        if (d === "/") return "/"
        return d.substring(d.lastIndexOf("/") + 1)
    }
    readonly property string label: customTitle.length > 0 ? customTitle
                                   : term.title.length > 0 ? term.title
                                   : term.busy && term.foregroundProcess.length > 0 ? term.foregroundProcess
                                   : shortDirectory.length > 0 ? shortDirectory : "Terminaali"

    visible: current
    onCurrentChanged: if (current) { hasActivity = false; hasBell = false; term.forceActiveFocus() }

    TerminalView {
        id: term
        anchors { fill: parent; margins: 16; topMargin: 14; bottomMargin: 12 }
        focus: session.current
        fontFamilies: Theme.monoFonts
        fontSize: Theme.monoSize
        foreground: Theme.text
        background: Theme.base
        cursorColor: Theme.text
        cursorTextColor: Theme.base
        ansiColors: Theme.ansi
        selectionColor: Theme.selection
        linkColor: Theme.blue

        onFinished: session.closeRequested()
        onActivity: if (!session.current) session.hasActivity = true
        onBell: {
            if (session.current) bellFlash.restart()
            else session.hasBell = true
        }
        onGridChanged: if (!zoomBadge.running) sizeBadge.restart()
        onZoomed: { sizeBadge.stop(); zoomBadge.restart() }
        onScrollChanged: scrollbar.poke()
        onContextMenuRequested: (x, y) => session.contextMenuRequested(x + term.x, y + term.y)
    }

    // Bell: a brief yellow outline around the surface
    Rectangle {
        anchors.fill: parent
        radius: Theme.radiusLarge
        color: "transparent"
        border.width: 2
        border.color: Theme.yellow
        opacity: bellFlash.running ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: Theme.fast } }
        Timer { id: bellFlash; interval: 180 }
    }

    // Size or font size, shown briefly in the corner when it changes
    Rectangle {
        anchors { right: parent.right; top: parent.top; rightMargin: 14; topMargin: 12 }
        height: 28
        width: badgeText.implicitWidth + 24
        radius: Theme.radiusFull
        color: Theme.surfaceHigh
        opacity: sizeBadge.running || zoomBadge.running ? 0.97 : 0
        visible: opacity > 0
        Behavior on opacity { NumberAnimation { duration: Theme.medium } }
        Text {
            id: badgeText
            anchors.centerIn: parent
            text: zoomBadge.running ? term.fontSize.toFixed(1) + " pt" : term.columns + " × " + term.rows
            color: Theme.subtext
            font { family: Theme.uiFont; pixelSize: 12; weight: Font.Medium }
        }
        Timer { id: sizeBadge; interval: 900 }
        Timer { id: zoomBadge; interval: 1200 }
    }

    // Scrollbar: a slim pill that appears while scrolling or when hovered
    Item {
        id: scrollbar
        anchors { right: parent.right; top: parent.top; bottom: parent.bottom; rightMargin: 4; topMargin: 14; bottomMargin: 14 }
        width: 12
        visible: !term.altScreen && term.scrollbackSize > 0
        readonly property real total: term.scrollbackSize + term.rows
        readonly property real thumbH: Math.max(36, height * term.rows / total)
        readonly property real fromTop: term.scrollbackSize - term.scrollPosition
        property bool shown: hideTimer.running || barArea.containsMouse || barArea.pressed

        function poke() { if (term.scrollPosition > 0 || hideTimer.running) hideTimer.restart() }
        Timer { id: hideTimer; interval: 1100 }

        Rectangle {
            anchors.right: parent.right
            width: barArea.containsMouse || barArea.pressed ? 8 : 5
            radius: width / 2
            height: scrollbar.thumbH
            y: scrollbar.total > term.rows
               ? (scrollbar.height - height) * scrollbar.fromTop / (scrollbar.total - term.rows) : 0
            color: barArea.pressed ? Theme.blue : Theme.outline
            opacity: scrollbar.shown ? 1 : 0
            Behavior on opacity { NumberAnimation { duration: Theme.medium } }
            Behavior on width { NumberAnimation { duration: Theme.fast } }
        }
        MouseArea {
            id: barArea
            anchors.fill: parent
            hoverEnabled: true
            function jump(my) {
                const frac = Math.max(0, Math.min(1, (my - scrollbar.thumbH / 2) / (scrollbar.height - scrollbar.thumbH)))
                term.scrollTo(term.scrollbackSize * (1 - frac), false)
            }
            onPressed: (mouse) => jump(mouse.y)
            onPositionChanged: (mouse) => { if (pressed) jump(mouse.y) }
        }
    }

    // Back to the bottom: a cookie button while reading the scrollback
    Item {
        width: 44; height: 44
        anchors { right: parent.right; bottom: parent.bottom; rightMargin: 22; bottomMargin: 18 }
        property bool shown: term.scrollPosition > 0.5 && !term.altScreen
        opacity: shown ? 1 : 0
        scale: shown ? (jumpArea.pressed ? 0.9 : 1) : 0.6
        visible: opacity > 0
        Behavior on opacity { NumberAnimation { duration: Theme.fast } }
        Behavior on scale { NumberAnimation { duration: Theme.medium; easing.type: Easing.OutBack; easing.overshoot: 1.6 } }

        Cookie {
            anchors.fill: parent
            color: jumpArea.containsMouse ? Theme.cyan : Theme.blue
            rotation: jumpArea.containsMouse ? 20 : 0
            Behavior on rotation { NumberAnimation { duration: Theme.medium; easing.type: Easing.OutBack } }
        }
        Text {
            anchors.centerIn: parent
            text: "↓"
            color: Theme.base
            font { family: Theme.uiFont; pixelSize: 20; weight: Font.Bold }
        }
        MouseArea {
            id: jumpArea
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: { term.scrollToBottom(); term.forceActiveFocus() }
        }
    }

    // Link under the mouse, browser-style
    Rectangle {
        id: linkHint
        property bool shown: term.hoveredLink.length > 0
        anchors { left: parent.left; bottom: parent.bottom; leftMargin: 14; bottomMargin: 12 }
        height: 30
        width: Math.min(linkRow.implicitWidth + 28, parent.width - 120)
        radius: Theme.radiusFull
        color: Theme.surfaceHigh
        opacity: shown ? 0.97 : 0
        visible: opacity > 0
        Behavior on opacity { NumberAnimation { duration: Theme.fast } }

        Row {
            id: linkRow
            anchors { left: parent.left; leftMargin: 14; verticalCenter: parent.verticalCenter }
            spacing: 10
            Text {
                text: term.hoveredLink
                width: Math.min(implicitWidth, session.width - 120 - 28 - ctrlText.implicitWidth - 10)
                elide: Text.ElideMiddle
                color: Theme.blue
                font { family: Theme.uiFont; pixelSize: 12 }
            }
            Text {
                id: ctrlText
                text: "Ctrl+click to open"
                color: Theme.muted
                font { family: Theme.uiFont; pixelSize: 12 }
            }
        }
    }
}
