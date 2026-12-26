import QtQuick
import QtQuick.Controls.Basic
import Terminaali
import TerminaaliCore

// Settings: M3 Expressive grouped lists, everything applies at once
Rectangle {
    id: page
    property bool open: false
    signal closed
    signal saveLayout
    signal openLayout(string name)
    signal editLayout(string name)
    signal deleteLayout(string name)

    function show() { open = true; forceActiveFocus() }
    function hide() { if (open) { open = false; closed() } }

    color: Theme.base
    radius: Theme.radiusLarge
    opacity: open ? 1 : 0
    visible: opacity > 0
    // Slides up a little as it opens
    transform: Translate { y: page.open ? 0 : 24; Behavior on y { NumberAnimation { duration: Theme.medium; easing.type: Easing.OutCubic } } }
    Behavior on opacity { NumberAnimation { duration: Theme.medium } }
    Keys.onEscapePressed: hide()
    // Swallow clicks so the panes underneath don't get them
    MouseArea { anchors.fill: parent; acceptedButtons: Qt.AllButtons; onWheel: (w) => w.accepted = false }

    // ---- building blocks

    component Group: Rectangle {
        default property alias rows: rowsColumn.data
        property string title
        width: parent ? parent.width : 0
        height: heading.height + 10 + box.height
        color: "transparent"
        Text {
            id: heading
            text: parent.title
            color: Theme.blue
            font { family: Theme.uiFont; pixelSize: 13; weight: Font.DemiBold }
            leftPadding: 18
        }
        Rectangle {
            id: box
            y: heading.height + 10
            width: parent.width
            height: rowsColumn.height
            radius: 22
            color: Theme.surface
            clip: true
            Column {
                id: rowsColumn
                width: parent.width
                spacing: 2
            }
        }
    }

    component Row_: Rectangle {
        id: row
        property string title
        property string subtitle
        default property alias control: slot.data
        width: parent ? parent.width : 0
        height: Math.max(64, texts.height + 28)
        color: "transparent"
        // Thin gaps between rows, in the page colour
        Rectangle { anchors { left: parent.left; right: parent.right; bottom: parent.top } height: 2; color: Theme.base; visible: row.y > 0 }
        Column {
            id: texts
            anchors { left: parent.left; leftMargin: 20; right: slot.left; rightMargin: 16; verticalCenter: parent.verticalCenter }
            spacing: 3
            Text {
                width: parent.width
                text: row.title
                color: Theme.text
                wrapMode: Text.Wrap
                font { family: Theme.uiFont; pixelSize: 15; weight: Font.Medium }
            }
            Text {
                width: parent.width
                visible: text.length > 0
                text: row.subtitle
                color: Theme.textMuted
                wrapMode: Text.Wrap
                font { family: Theme.uiFont; pixelSize: 12 }
            }
        }
        Item {
            id: slot
            anchors { right: parent.right; rightMargin: 18; verticalCenter: parent.verticalCenter }
            width: childrenRect.width
            height: childrenRect.height
        }
    }

    // A small button in a row that has several
    component RowButton: Rectangle {
        id: rowButton
        property string label
        property color tint: Theme.blue
        signal clicked
        width: rowButtonText.implicitWidth + 28; height: 36
        radius: rowButtonArea.pressed ? 10 : 18
        color: rowButtonArea.containsMouse ? Theme.surfaceHigh : "transparent"
        Behavior on radius { NumberAnimation { duration: Theme.fast } }
        Behavior on color { ColorAnimation { duration: Theme.fast } }
        Text { id: rowButtonText; anchors.centerIn: parent; text: rowButton.label; color: rowButton.tint; font { family: Theme.uiFont; pixelSize: 14; weight: Font.DemiBold } }
        MouseArea { id: rowButtonArea; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: rowButton.clicked() }
    }

    // ---- header

    Item {
        id: header
        anchors { left: parent.left; right: parent.right; top: parent.top }
        height: 72
        Rectangle {
            id: back
            width: 40; height: 40
            radius: backArea.pressed ? 12 : 20
            anchors { left: parent.left; leftMargin: 16; verticalCenter: parent.verticalCenter }
            color: backArea.containsMouse ? Theme.surfaceHigh : "transparent"
            Behavior on radius { NumberAnimation { duration: Theme.fast } }
            Text { anchors.centerIn: parent; text: "←"; color: Theme.text; font { family: Theme.uiFont; pixelSize: 20 } }
            MouseArea { id: backArea; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: page.hide() }
        }
        Text {
            anchors { left: back.right; leftMargin: 12; verticalCenter: parent.verticalCenter }
            text: "Settings"
            color: Theme.text
            font { family: Theme.uiFont; pixelSize: 24; weight: Font.DemiBold }
        }
    }

    // ---- content

    Flickable {
        id: flick
        anchors { left: parent.left; right: parent.right; top: header.bottom; bottom: parent.bottom; bottomMargin: 8 }
        contentHeight: content.height + 40
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollIndicator.vertical: ScrollIndicator { }

        Column {
            id: content
            width: Math.min(720, flick.width - 48)
            x: (flick.width - width) / 2
            spacing: 26

            // Preview: how the terminal will look
            Rectangle {
                width: parent.width
                height: previewColumn.height + 32
                radius: 22
                color: Prefs.cardColor
                border.width: 1
                border.color: Theme.surfaceHigh
                Column {
                    id: previewColumn
                    x: 20; y: 16
                    width: parent.width - 40
                    spacing: 2
                    readonly property var mono: ({ family: Prefs.termFontName, pixelSize: Math.round(Prefs.fontSize * 4 / 3) })
                    Text {
                        textFormat: Text.StyledText
                        font.family: Prefs.termFontName
                        font.pointSize: Prefs.fontSize
                        lineHeight: Prefs.lineHeight
                        color: Theme.text
                        text: "<font color='" + Prefs.ansi[4] + "'>~/Projects</font> <font color='" + Prefs.ansi[2] + "'>❯</font> ls --color"
                    }
                    Text {
                        textFormat: Text.StyledText
                        font.family: Prefs.termFontName
                        font.pointSize: Prefs.fontSize
                        lineHeight: Prefs.lineHeight
                        color: Theme.text
                        text: "<b><font color='" + Prefs.ansi[4] + "'>kansio</font></b>  <b><font color='" + Prefs.ansi[4] + "'>kuva</font></b>  "
                              + "<font color='" + Prefs.ansi[2] + "'>build.sh</font>  <font color='" + Prefs.ansi[5] + "'>photo.png</font>  "
                              + "<font color='" + Prefs.ansi[1] + "'>backup.tar.gz</font>  README.md"
                    }
                    Item { width: 1; height: 10 }
                    Row {
                        spacing: 6
                        Repeater {
                            model: 16
                            Rectangle {
                                required property int index
                                width: 22; height: 22
                                radius: index < 8 ? 11 : 7
                                color: Prefs.ansi[index]
                                border.width: index === 0 ? 1 : 0
                                border.color: Theme.outline
                            }
                        }
                    }
                }
            }

            Group {
                title: "Colours"
                Row_ {
                    title: "Colours"
                    subtitle: Prefs.colors !== "wallpaper" ? "Tokyo Night"
                            : ColorScheme.fromWallpaper ? (ColorScheme.wallpaper.length > 0
                                ? "From " + ColorScheme.wallpaper.substring(ColorScheme.wallpaper.lastIndexOf("/") + 1)
                                : "From shell-new's palette")
                            : "No wallpaper found, so Tokyo Night"
                    Segmented {
                        options: [{ label: "Wallpaper", value: "wallpaper" }, { label: "Tokyo Night", value: "tokyonight" }]
                        value: Prefs.colors
                        onPicked: (v) => Prefs.colors = v
                    }
                }
                Row_ {
                    title: "Terminal colours follow the wallpaper"
                    subtitle: "Programs' 16 colours lean towards the wallpaper but stay distinct. Off: exactly Tokyo Night's."
                    opacity: Prefs.colors === "wallpaper" ? 1 : 0.45
                    Switch { checked: Prefs.ansiFollow; onToggled: Prefs.ansiFollow = !Prefs.ansiFollow }
                }
                Row_ {
                    title: "Background opacity"
                    subtitle: Math.round(Prefs.opacity * 100) + " %" + (Prefs.opacity < 1 ? " · Hyprland can blur what shows through" : "")
                    ValueSlider { from: 0.6; to: 1.0; stepSize: 0.02; value: Prefs.opacity; onMoved: (v) => Prefs.opacity = v }
                }
            }

            Group {
                title: "Text"
                Row_ {
                    title: "Font"
                    subtitle: Prefs.fontFamily.length > 0 ? "" : "JetBrains Mono, or your system's monospace font"
                    Rectangle {
                        width: Math.min(260, Math.max(170, fontLabel.implicitWidth + 50))
                        height: 40
                        radius: fontArea.pressed ? 12 : 20
                        color: fontArea.containsMouse ? Theme.surfaceHigh : Theme.base
                        Behavior on radius { NumberAnimation { duration: Theme.fast } }
                        Text {
                            id: fontLabel
                            anchors { left: parent.left; leftMargin: 16; right: arrow.left; rightMargin: 6; verticalCenter: parent.verticalCenter }
                            text: Prefs.fontFamily.length > 0 ? Prefs.fontFamily : "Default"
                            elide: Text.ElideRight
                            color: Theme.text
                            font { family: Prefs.termFontName; pixelSize: 14 }
                        }
                        Text { id: arrow; anchors { right: parent.right; rightMargin: 14; verticalCenter: parent.verticalCenter } text: "▾"; color: Theme.textMuted }
                        MouseArea { id: fontArea; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: fontPicker.show() }
                    }
                }
                Row_ {
                    title: "Size"
                    subtitle: Prefs.fontSize.toFixed(1) + " pt · Ctrl+wheel changes it for one pane"
                    ValueSlider { from: 8; to: 20; stepSize: 0.5; value: Prefs.fontSize; onMoved: (v) => Prefs.fontSize = v }
                }
                Row_ {
                    title: "Line height"
                    subtitle: "×" + Prefs.lineHeight.toFixed(2)
                    ValueSlider { from: 1.0; to: 1.5; stepSize: 0.05; value: Prefs.lineHeight; onMoved: (v) => Prefs.lineHeight = v }
                }
            }

            Group {
                title: "Cursor"
                Row_ {
                    title: "Shape"
                    subtitle: "Programs like vim can still change it while they run"
                    Segmented {
                        options: [{ label: "Block", value: 0 }, { label: "Bar", value: 2 }, { label: "Underline", value: 1 }]
                        value: Prefs.cursorStyle
                        onPicked: (v) => Prefs.cursorStyle = v
                    }
                }
                Row_ {
                    title: "Blink"
                    Switch { checked: Prefs.cursorBlink; onToggled: Prefs.cursorBlink = !Prefs.cursorBlink }
                }
            }

            Group {
                title: "Scrolling"
                Row_ {
                    title: "Scrollback"
                    subtitle: "Lines each pane keeps"
                    Segmented {
                        options: [{ label: "1 000", value: 1000 }, { label: "10 000", value: 10000 },
                                  { label: "50 000", value: 50000 }, { label: "100 000", value: 100000 }]
                        value: Prefs.scrollback
                        onPicked: (v) => Prefs.scrollback = v
                    }
                }
                Row_ {
                    title: "Wheel speed"
                    subtitle: Prefs.wheelLines + (Prefs.wheelLines === 1 ? " line" : " lines") + " per notch"
                    ValueSlider { from: 1; to: 12; stepSize: 1; value: Prefs.wheelLines; onMoved: (v) => Prefs.wheelLines = v }
                }
            }

            Group {
                title: "Shell, tabs and windows"
                Row_ {
                    title: "Shell"
                    subtitle: "For new tabs and panes. Empty means your login shell (" + Config.userShell() + "). Arguments are fine, like “fish -l”."
                    Rectangle {
                        width: 220; height: 40
                        radius: shellField.activeFocus ? 12 : 20
                        color: Theme.base
                        border.width: shellField.activeFocus ? 2 : 0
                        border.color: Theme.blue
                        Behavior on radius { NumberAnimation { duration: Theme.fast } }
                        TextInput {
                            id: shellField
                            anchors { left: parent.left; right: parent.right; leftMargin: 16; rightMargin: 16; verticalCenter: parent.verticalCenter }
                            text: Prefs.shell
                            color: Theme.text
                            clip: true
                            selectionColor: Theme.selection
                            font { family: Prefs.termFontName; pixelSize: 14 }
                            onEditingFinished: Prefs.shell = text.trim()
                            Text {
                                visible: shellField.text.length === 0
                                text: Config.userShell()
                                color: Theme.muted
                                font: shellField.font
                            }
                        }
                    }
                }
                Row_ {
                    title: "Shell integration"
                    subtitle: "Marks each command so you can jump between prompts, select a command's output "
                              + "(click its mark), see the command history and get its exit status in notifications. Automatic for fish in new tabs; "
                              + "for bash or zsh add this to ~/.bashrc or ~/.zshrc:\n"
                              + "[ -n \"$TERMINAALI_SHELL_INTEGRATION\" ] && source \"$TERMINAALI_SHELL_INTEGRATION/terminaali.bash\" (or .zsh)"
                    Switch { checked: Prefs.shellIntegration; onToggled: Prefs.shellIntegration = !Prefs.shellIntegration }
                }
                Row_ {
                    title: "Keep the command in view"
                    subtitle: "While you scroll through long output, the command it came from stays at the top of the pane. "
                              + "Needs shell integration."
                    Switch { checked: Prefs.stickyCommand; onToggled: Prefs.stickyCommand = !Prefs.stickyCommand }
                }
                Row_ {
                    title: "Pictures from programs"
                    subtitle: "Shows images that programs draw with the kitty graphics protocol or sixel: chafa, timg, yazi, "
                              + "fastfetch's logos, kitten icat and others. Each pane keeps at most 128 MB of them."
                    Switch { checked: Prefs.inlineImages; onToggled: Prefs.inlineImages = !Prefs.inlineImages }
                }
                Row_ {
                    title: "Programs can copy"
                    subtitle: "Lets programs put text on the clipboard, also over SSH: Neovim, tmux and others (OSC 52)"
                    Switch { checked: Prefs.programsCopy; onToggled: Prefs.programsCopy = !Prefs.programsCopy }
                }
                Row_ {
                    title: "Programs can read the clipboard"
                    subtitle: "Lets any program in the terminal, also over SSH, read what you've copied without asking. "
                              + "Pasting yourself works either way."
                    Switch { checked: Prefs.programsPaste; onToggled: Prefs.programsPaste = !Prefs.programsPaste }
                }
                Row_ {
                    title: "Ask before pasting"
                    subtitle: "“If it runs” asks when a line break in the text would run it straight away. fish, and newer bash and zsh, "
                              + "put pasted lines at the prompt instead, so there it stays quiet. "
                              + "“Always” asks for anything with several lines or sudo."
                    Segmented {
                        options: [{ label: "If it runs", value: "run" }, { label: "Always", value: "always" }, { label: "Never", value: "off" }]
                        value: Prefs.pasteWarning
                        onPicked: (v) => Prefs.pasteWarning = v
                    }
                }
                Row_ {
                    title: "Editor for errors"
                    subtitle: "Ctrl+click a place like main.cpp:42 to open that line. Empty means the first known editor installed. "
                              + "For others, say where things go: myeditor --line {line} {file}"
                    Rectangle {
                        width: 220; height: 40
                        radius: editorField.activeFocus ? 12 : 20
                        color: Theme.base
                        border.width: editorField.activeFocus ? 2 : 0
                        border.color: Theme.blue
                        Behavior on radius { NumberAnimation { duration: Theme.fast } }
                        TextInput {
                            id: editorField
                            anchors { left: parent.left; right: parent.right; leftMargin: 16; rightMargin: 16; verticalCenter: parent.verticalCenter }
                            text: Prefs.editorCommand
                            color: Theme.text
                            clip: true
                            selectionColor: Theme.selection
                            font { family: Prefs.termFontName; pixelSize: 14 }
                            onEditingFinished: Prefs.editorCommand = text.trim()
                            Text {
                                visible: editorField.text.length === 0
                                text: Config.defaultEditor() || "none found"
                                color: Theme.muted
                                font: editorField.font
                            }
                        }
                    }
                }
                Row_ {
                    title: "Hide the tab bar with one tab"
                    subtitle: "It comes back when you open a second tab. Settings stay in the right-click menu."
                    Switch { checked: Prefs.hideTabBar; onToggled: Prefs.hideTabBar = !Prefs.hideTabBar }
                }
                Row_ {
                    title: "One process for all windows"
                    subtitle: (Prefs.singleInstance !== Prefs.startedSingle ? "Takes effect when you restart Terminaali. " : "")
                              + "New windows open in the running Terminaali, so each costs a few MB instead of a whole process. "
                              + "terminaali --new-process still starts a separate one."
                    Switch { checked: Prefs.singleInstance; onToggled: Prefs.singleInstance = !Prefs.singleInstance }
                }
                Row_ {
                    title: "New tabs and panes start in"
                    Segmented {
                        options: [{ label: "Current folder", value: "current" }, { label: "Home", value: "home" }]
                        value: Prefs.newTabDir
                        onPicked: (v) => Prefs.newTabDir = v
                    }
                }
            }

            Group {
                title: "Keyboard"
                Row_ {
                    title: "Shortcuts"
                    subtitle: "See them all and pick your own"
                    Rectangle {
                        width: editLabel.implicitWidth + 36; height: 40
                        radius: editArea.pressed ? 12 : 20
                        color: editArea.containsMouse ? Qt.lighter(Theme.blue, 1.08) : Theme.blue
                        Behavior on radius { NumberAnimation { duration: Theme.fast } }
                        Text { id: editLabel; anchors.centerIn: parent; text: "Edit shortcuts"; color: Theme.crust; font { family: Theme.uiFont; pixelSize: 14; weight: Font.DemiBold } }
                        MouseArea { id: editArea; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: page.showShortcuts() }
                    }
                }
            }

            Group {
                title: "Layouts"
                Row_ {
                    title: "Save this window as a layout"
                    subtitle: "Its tabs, splits, folders and running commands, to open again in one go: from the command palette ("
                              + (Shortcuts.labels.palette || "no keys set") + "), here, or with  terminaali --layout NAME"
                    Rectangle {
                        width: saveLabel.implicitWidth + 36; height: 40
                        radius: saveArea.pressed ? 12 : 20
                        color: saveArea.containsMouse ? Qt.lighter(Theme.blue, 1.08) : Theme.blue
                        Behavior on radius { NumberAnimation { duration: Theme.fast } }
                        Text { id: saveLabel; anchors.centerIn: parent; text: "Save layout"; color: Theme.crust; font { family: Theme.uiFont; pixelSize: 14; weight: Font.DemiBold } }
                        MouseArea { id: saveArea; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: page.saveLayout() }
                    }
                }
                Repeater {
                    model: Layouts.list
                    delegate: Row_ {
                        id: layoutRow
                        required property var modelData
                        title: modelData.name
                        subtitle: Layouts.describe(modelData)
                        Row {
                            spacing: 2
                            RowButton { label: "Open"; onClicked: page.openLayout(layoutRow.modelData.name) }
                            RowButton { label: "Edit"; onClicked: page.editLayout(layoutRow.modelData.name) }
                            RowButton { label: "Delete"; tint: Theme.red; onClicked: page.deleteLayout(layoutRow.modelData.name) }
                        }
                    }
                }
            }

            Group {
                title: "Startup"
                Row_ {
                    title: "Bring back your windows, tabs and panes"
                    subtitle: "When Terminaali starts on its own (not with a folder or command), it reopens what was open last time, "
                              + "each pane with a shell in its folder. Programs that were running aren't started again."
                    Switch { checked: Prefs.restoreSession; onToggled: Prefs.restoreSession = !Prefs.restoreSession }
                }
                Row_ {
                    title: "With what was in each pane"
                    subtitle: "The last 1 000 lines, colours included, so you can scroll back to them. "
                              + "Kept in " + Config.sessionFile + ", which only you can read."
                    opacity: Prefs.restoreSession ? 1 : 0.45
                    Switch { checked: Prefs.restoreContent; onToggled: Prefs.restoreContent = !Prefs.restoreContent }
                }
            }

            Group {
                title: "Quick terminal"
                Row_ {
                    title: "Drop down with a key"
                    subtitle: "Bind a key in your compositor to run  terminaali --quick  to show and hide it. "
                              + (QuickPanel.layerShell ? "It drops down from the top of the screen you're on."
                                 : "For a proper drop-down panel on Wayland, install layer-shell-qt and rebuild Terminaali; "
                                   + "until then it's an ordinary window that keeps itself on top.")
                }
                Row_ {
                    title: "Height"
                    subtitle: Math.round(Prefs.quickHeight * 100) + " % of the screen"
                    ValueSlider { from: 0.2; to: 0.9; stepSize: 0.05; value: Prefs.quickHeight; onMoved: (v) => Prefs.quickHeight = v }
                }
                Row_ {
                    title: "Hide when you click elsewhere"
                    Switch { checked: Prefs.quickHideOnBlur; onToggled: Prefs.quickHideOnBlur = !Prefs.quickHideOnBlur }
                }
                Row_ {
                    title: "Hide with Esc"
                    subtitle: "At an empty prompt. While a program runs (btop, vim, less…) or you've typed something, "
                              + "Esc goes to the terminal as usual."
                    Switch { checked: Prefs.quickEscapeHides; onToggled: Prefs.quickEscapeHides = !Prefs.quickEscapeHides }
                }
            }

            Group {
                title: "Alerts"
                Row_ {
                    title: "Ask before closing running programs"
                    subtitle: "When closing a pane, a tab or the window with something other than the shell running"
                    Switch { checked: Prefs.confirmClose; onToggled: Prefs.confirmClose = !Prefs.confirmClose }
                }
                Row_ {
                    title: "Notify when long commands finish"
                    subtitle: "In a tab you aren't looking at, or while Terminaali isn't focused"
                    Switch { checked: Prefs.notifyDone; onToggled: Prefs.notifyDone = !Prefs.notifyDone }
                }
                Row_ {
                    title: "Long means at least"
                    opacity: Prefs.notifyDone ? 1 : 0.45
                    Segmented {
                        options: [{ label: "10 s", value: 10 }, { label: "30 s", value: 30 },
                                  { label: "1 min", value: 60 }, { label: "5 min", value: 300 }]
                        value: Prefs.notifyAfter
                        onPicked: (v) => Prefs.notifyAfter = v
                    }
                }
                Row_ {
                    title: "Flash on bell"
                    subtitle: "A yellow outline around the pane"
                    Switch { checked: Prefs.bellFlash; onToggled: Prefs.bellFlash = !Prefs.bellFlash }
                }
            }

            Group {
                title: "Performance"
                Row_ {
                    title: "Draw with"
                    subtitle: (Prefs.renderer !== Prefs.startedWith ? "Takes effect when you restart Terminaali. " : "")
                              + "The CPU uses about 100 MB less memory, since the graphics driver isn't loaded; "
                              + "smooth scrolling and other animations cost a little more CPU while they run."
                    Segmented {
                        options: [{ label: "GPU", value: "gpu" }, { label: "CPU", value: "software" }]
                        value: Prefs.renderer
                        onPicked: (v) => Prefs.renderer = v
                    }
                }
            }

            Group {
                title: "About"
                Row_ {
                    title: "Terminaali " + Config.version
                    subtitle: "Qt " + Config.qtVersion + " · settings in " + Config.path
                    Rectangle {
                        width: resetLabel.implicitWidth + 36; height: 40
                        radius: resetArea.pressed ? 12 : 20
                        color: resetArea.containsMouse ? Qt.lighter(Theme.red, 1.08) : Theme.red
                        Behavior on radius { NumberAnimation { duration: Theme.fast } }
                        Text { id: resetLabel; anchors.centerIn: parent; text: "Reset settings"; color: Theme.crust; font { family: Theme.uiFont; pixelSize: 14; weight: Font.DemiBold } }
                        MouseArea { id: resetArea; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: Prefs.resetAll() }
                    }
                }
            }
        }
    }

    // ---- shortcuts, a page of their own over this one

    function showShortcuts() { shortcutsLoader.active = true; shortcutsLoader.item.show() }
    Loader {
        id: shortcutsLoader
        anchors.fill: parent
        active: false
        sourceComponent: Component { ShortcutsPage { onClosed: page.forceActiveFocus() } }
    }

    // ---- font picker

    Popup {
        id: fontPicker
        function show() {
            families = ["" ].concat(Config.monospaceFamilies())
            search.text = ""
            open()
            search.forceActiveFocus()
        }
        property var families: []
        readonly property var shown: families.filter(f => f.length === 0 || f.toLowerCase().indexOf(search.text.toLowerCase()) >= 0)
        parent: page
        anchors.centerIn: parent
        width: Math.min(420, page.width - 40)
        height: Math.min(520, page.height - 60)
        padding: 12
        modal: true
        focus: true
        background: Rectangle { radius: Theme.radiusLarge; color: Theme.surface; border.width: 1; border.color: Theme.surfaceHigh }
        enter: Transition {
            NumberAnimation { property: "opacity"; from: 0; to: 1; duration: Theme.fast }
            NumberAnimation { property: "scale"; from: 0.92; to: 1; duration: Theme.medium; easing.type: Easing.OutBack; easing.overshoot: 1.4 }
        }
        contentItem: Column {
            spacing: 10
            Rectangle {
                width: parent.width; height: 42
                radius: 21
                color: Theme.base
                TextInput {
                    id: search
                    anchors { left: parent.left; right: parent.right; leftMargin: 18; rightMargin: 18; verticalCenter: parent.verticalCenter }
                    color: Theme.text
                    font { family: Theme.uiFont; pixelSize: 14 }
                    Text { visible: search.text.length === 0; text: "Search fonts"; color: Theme.muted; font: search.font }
                    Keys.onEscapePressed: fontPicker.close()
                    Keys.onReturnPressed: if (fontPicker.shown.length > 0) { Prefs.fontFamily = fontPicker.shown[search.text.length > 0 && fontPicker.shown.length > 1 ? 1 : 0]; fontPicker.close() }
                }
            }
            ListView {
                width: parent.width
                height: fontPicker.availableHeight - 52
                clip: true
                model: fontPicker.shown
                spacing: 2
                boundsBehavior: Flickable.StopAtBounds
                ScrollIndicator.vertical: ScrollIndicator { }
                delegate: Rectangle {
                    required property string modelData
                    readonly property bool chosen: modelData === Prefs.fontFamily
                    width: ListView.view.width
                    height: 44
                    radius: chosen ? 22 : 12
                    color: chosen ? Theme.primaryContainer : itemArea.containsMouse ? Theme.surfaceHigh : "transparent"
                    Text {
                        anchors { left: parent.left; leftMargin: 16; right: parent.right; rightMargin: 16; verticalCenter: parent.verticalCenter }
                        text: modelData.length > 0 ? modelData : "Default (JetBrains Mono)"
                        elide: Text.ElideRight
                        color: Theme.text
                        font { family: modelData.length > 0 ? modelData : Theme.monoFonts[1]; pixelSize: 15 }
                    }
                    MouseArea {
                        id: itemArea
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: { Prefs.fontFamily = modelData; fontPicker.close() }
                    }
                }
            }
        }
    }
}
