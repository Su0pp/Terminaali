<p align="center">
  <img src="data/terminaali.svg" width="96" alt="Terminaali icon">
</p>

<h1 align="center">Terminaali</h1>

<p align="center">
  A terminal emulator for Linux with tabs, split panes and Material 3 Expressive shapes,
  in Tokyo Night colours or colours taken from your wallpaper.
</p>

<p align="center">
  <a href="https://github.com/Su0pp/Terminaali/actions/workflows/build.yml"><img src="https://github.com/Su0pp/Terminaali/actions/workflows/build.yml/badge.svg" alt="Build status"></a>
</p>

<p align="center">
  <img src="docs/screenshots/panes.png" alt="A tab split into three panes running yay, flatpak and fastfetch, next to a tab running btop">
</p>

Terminaali (Finnish for "terminal") is written in C++ and Qt 6 / QML. It uses
[libvterm](https://www.leonerd.org.uk/code/libvterm/) to understand what programs send,
and draws everything itself: rounded panes, pill-shaped tabs, a rounded cursor and
selection, and Powerline and block characters that line up exactly.

## Features

**Terminal**
- Truecolor and 256 colours, bold, italic, strikethrough, and single, double and curly underlines
- Full-screen programs (vim, htop, btop, less, tmux), with mouse support where the program asks for it
- Synchronized output, so programs like btop redraw without flicker
- Bracketed paste, focus reporting, window titles set by the shell
- The kitty keyboard protocol, so programs can tell apart keys like Ctrl+I and Tab, or
  Enter and Shift+Enter
- Programs can put text on the clipboard, also over SSH (OSC 52)
- Programs can ask for and change the colours (OSC 4, 10, 11 and 12), so they can match a
  dark background
- Powerline separators and block elements drawn to fit the grid exactly
- Ligatures, wide characters and font fallback for symbols and emoji

**Pictures**
- Images from programs, over both the kitty graphics protocol and sixel: `chafa`, `timg`,
  `kitten icat`, previews in yazi and other file managers, fastfetch's image logos
- Pictures scroll with the text, stay in the scrollback, follow lines that rewrap, and go
  away when the screen is cleared
- kitty's Unicode placeholders as well, which some tools use to show pictures inside tmux

**Scrollback, selection and search**
- Scrollback of 1 000 to 100 000 lines, with smooth wheel and touchpad scrolling
- Lines rewrap when the window is resized
- Save a command's output, or everything in a pane, to a text file
- Select by dragging, double-click for words, triple-click for lines; wrapped lines copy as one line
- Middle-click pastes the selection, here and in other apps
- Search the scrollback, also with regular expressions and across wrapped lines, with the
  matches highlighted, counted and marked on the scrollbar
- Links are underlined on hover and open with Ctrl+click, including the real hyperlinks
  programs print (OSC 8), such as `ls --hyperlink` or compiler messages
- Ctrl+click a file name to open it. A place in a file, like `main.cpp:42:7` in a
  compiler's error, opens in your editor at that line
- Drop files on a pane to paste their paths, quoted for the shell
- Asks before pasting something the shell would run straight away
- Hint mode puts a letter on every link, file path and git hash on screen: type it to
  open, or Shift and the letter to copy

**Shell integration**
- A mark beside each command, green when it succeeded and red when it failed
- Jump between prompts, and select or copy a command's output in one go
- Notifications say whether a long command succeeded, with its exit status
- A command history panel: every command run in the pane, with its exit status, duration
  and folder, to jump to, run again, edit or copy the output of
- While you scroll through long output, the command it came from stays at the top
- Automatic for fish; one line in `~/.bashrc` or `~/.zshrc` for bash and zsh

**Tabs and split panes**
- Tabs you can drag to reorder, rename, and scroll through when there are many
- Tabs show what's going on: a program running, new output, a bell, or a long command that finished,
  and how far along it is when a program reports that (OSC 9;4)
- Split panes right or down, nest them, resize them by dragging, and zoom one to fill the tab
- Move panes by dragging (onto another pane, onto a tab, or into a new tab), or swap them from the keyboard
- New tabs and panes open in the current folder
- Saved layouts: a set of tabs and panes, each with a folder and a command, opened in one go

**Windows**
- One process for all windows: launching Terminaali again opens a window in the running one,
  so each extra window costs a few MB instead of a whole process
- A drop-down quick terminal on a key: a panel that slides down from the top of the
  screen you're on, with its own tabs and panes, and hides again when you click elsewhere
- The tab bar can hide itself while a window has only one tab
- Windows, tabs and split panes come back next time, each pane in its folder and with
  its last 1 000 lines of text, colours included; saved as you go and on logout

**Desktop integration**
- Desktop notifications when a long command finishes in the background; click one to jump to that pane
- Asks before closing a pane, tab or window that still has a program running
- Marks the window urgent on a bell or a finished command, so your compositor can highlight it
- See-through background, for compositors that blur behind windows (such as Hyprland)

**Look and settings**
- A command palette to find any action, open tab or saved layout by typing
- Every keyboard shortcut can be changed, removed or given more keys
- Tokyo Night colours, or colours taken from your wallpaper that update live when it changes
- A settings page for colours, opacity, font, size, line height, cursor, scrolling, shell, alerts and more
- Optional CPU drawing, which uses about 100 MB less memory by not loading the GPU driver

<p align="center">
  <img src="docs/screenshots/fastfetch.png" alt="fastfetch in a single Terminaali window">
</p>

## Requirements

- Qt 6.4 or newer: Core, Gui, Network, Qml, Quick, Quick Controls 2, Quick Shapes
- [libvterm](https://www.leonerd.org.uk/code/libvterm/) 0.3 or newer
- zlib
- CMake 3.21 or newer, pkg-config, and a C++17 compiler
- Optional:
  - Qt SVG, for the window icon
  - Qt D-Bus, for desktop notifications and the system's file picker (which also needs
    xdg-desktop-portal)
  - [layer-shell-qt](https://invent.kde.org/plasma/layer-shell-qt) 6, for the quick terminal
    as a proper drop-down panel on Wayland (without it, it's an ordinary always-on-top window)
  - [JetBrains Mono](https://www.jetbrains.com/lp/mono/) or JetBrainsMono Nerd Font, the default font; any monospace font works

Terminaali is developed on CachyOS (Arch Linux) with Hyprland on Wayland, and also runs on X11.

### Installing the dependencies

**Arch Linux**
```sh
sudo pacman -S --needed base-devel cmake qt6-base qt6-declarative qt6-svg libvterm layer-shell-qt
```

**Fedora**
```sh
sudo dnf install cmake gcc-c++ qt6-qtbase-devel qt6-qtdeclarative-devel qt6-qtsvg-devel libvterm-devel zlib-devel layer-shell-qt-devel
```

**Debian / Ubuntu** (24.04 or newer)
```sh
sudo apt install build-essential cmake pkg-config qt6-base-dev qt6-declarative-dev qt6-svg-dev libvterm-dev zlib1g-dev \
  qml6-module-qtquick qml6-module-qtquick-controls qml6-module-qtquick-templates \
  qml6-module-qtquick-shapes qml6-module-qtquick-window qml6-module-qtqml-workerscript
```

On NixOS, see [NixOS](#nixos) instead: the flake brings all of it.

## Building

```sh
git clone https://github.com/Su0pp/Terminaali.git
cd Terminaali
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/terminaali
```

### Installing

```sh
sudo cmake --install build
```

This installs to `/usr/local` (add `-DCMAKE_INSTALL_PREFIX=/usr` when configuring to change that):

| File | Where |
|---|---|
| The program | `bin/terminaali` |
| Desktop entry | `share/applications/terminaali.desktop` |
| Icon | `share/icons/hicolor/scalable/apps/terminaali.svg` |

If your app launcher doesn't show the icon straight away, refresh its icon cache:
`sudo gtk-update-icon-cache -f /usr/local/share/icons/hicolor`. To uninstall, delete those
three files.

### NixOS

The flake has the package. In the `flake.nix` of your system:

```nix
{
  inputs = {
    nixpkgs.url = "github:NixOS/nixpkgs/nixos-unstable";
    terminaali.url = "github:Su0pp/Terminaali";
    terminaali.inputs.nixpkgs.follows = "nixpkgs";
  };

  outputs = { nixpkgs, terminaali, ... }: {
    nixosConfigurations.my-computer = nixpkgs.lib.nixosSystem {
      modules = [
        ./configuration.nix
        ({ pkgs, ... }: {
          environment.systemPackages = [
            terminaali.packages.${pkgs.stdenv.hostPlatform.system}.default
            pkgs.xdg-utils # opens links and files
          ];
          fonts.packages = [ pkgs.nerd-fonts.jetbrains-mono ]; # the default font
        })
      ];
    };
  };
}
```

After `sudo nixos-rebuild switch` it's in your app launcher. `nix flake update terminaali` and
another rebuild bring a newer version. To try it first without installing:

```sh
nix run github:Su0pp/Terminaali
```

To work on the code, `nix develop` in a clone gives a shell with everything needed for the
commands under [Building](#building). Start `./build/terminaali` from that shell too, as it's
what tells it where Qt's parts are. `nix build` makes the package itself, in `result`.

fish needs no setup here either. For bash and zsh, the line under
[Shell integration](#shell-integration) can go in `programs.bash.interactiveShellInit` or
`programs.zsh.interactiveShellInit`.

## Usage

```
terminaali [options] [-e command [arguments...]]
```

| Option | |
|---|---|
| `-d`, `--working-directory DIR` | Start in DIR |
| `-e COMMAND ...` | Run a command instead of the shell; everything after `-e` belongs to it |
| `--layout NAME` | Open a saved layout in a new window |
| `--quick` | Show or hide the drop-down quick terminal |
| `--new-process` | Open in a process of its own instead of the running Terminaali |
| `-h`, `--help` | Show help |
| `-v`, `--version` | Show the version |

Without options Terminaali starts your shell (`$SHELL`, or your login shell) in the
current folder, or in your home folder when started from an app launcher.

If Terminaali is already running, a new launch hands its folder and command to it and
exits, and the running Terminaali opens the window. Everything then shares one process.
The handover goes through a socket in `$XDG_RUNTIME_DIR`, one per display. This can be
turned off in the settings.

## Keyboard and mouse

### Text

| Keys | Action |
|---|---|
| Ctrl+Shift+C / Ctrl+Shift+V | Copy / paste (Shift+Insert pastes too) |
| Ctrl+Shift+A | Select all |
| Ctrl+Shift+F | Search the scrollback (Enter: older match, Shift+Enter: newer, Esc: close; `.*` for regular expressions) |
| Ctrl+Shift+H | Hint mode: type a label to open that link or file, Shift+label to copy, Esc to cancel |
| Ctrl+= / Ctrl+- / Ctrl+0 | Bigger / smaller / normal text (or Ctrl+wheel) |
| Shift+PageUp / Shift+PageDown | Scroll back / forward a page |
| Ctrl+Shift+Up / Down | Jump to the previous / next prompt (with shell integration; otherwise scroll a line) |
| Ctrl+Shift+L | Command history: Enter jumps to the command, Shift+Enter puts it at the prompt, Ctrl+Enter runs it again (with shell integration) |
| Ctrl+Shift+G | Select the last command's output (with shell integration) |
| Ctrl+Shift+Home / End | Scroll to the top or bottom |
| Ctrl+Shift+P | Command palette: type to find an action, a tab or a layout, Enter to use it |
| Ctrl+, | Settings |

| Mouse | Action |
|---|---|
| Drag, double-click, triple-click | Select characters, words, lines; Shift+click extends |
| Middle-click | Paste the selection |
| Ctrl+click | Open a link or a file, at the line if one is named |
| Drop files or text on a pane | Paste the paths or the text |
| Click the mark beside a command | Select its output (with shell integration) |
| Right-click | Menu |
| Shift + any of the above | Select text in programs that use the mouse (htop, vim) |

### Tabs

| Keys | Action |
|---|---|
| Ctrl+Shift+N | New window |
| Ctrl+Shift+T | New tab |
| Ctrl+Shift+Q | Close tab |
| Ctrl+Tab / Ctrl+Shift+Tab | Next / previous tab (also Ctrl+PageDown / Ctrl+PageUp) |
| Alt+1 … Alt+8, Alt+9 | Go to tab 1–8, or to the last tab |
| Ctrl+Shift+PageUp / PageDown | Move the tab left / right |
| Ctrl+Shift+R | Rename the tab (an empty name goes back to the automatic one) |

Tabs can also be dragged to reorder them, middle-clicked to close them, and double-clicked
to rename them.

### Split panes

| Keys | Action |
|---|---|
| Ctrl+Shift+E | Split: new pane to the right |
| Ctrl+Shift+O | Split: new pane below |
| Ctrl+Shift+W | Close the pane (the tab, if it's the last one) |
| Ctrl+Alt+arrows | Go to the pane in that direction |
| Ctrl+Alt+Shift+arrows | Swap the pane with the one in that direction |
| Ctrl+Shift+Z | Zoom the pane to fill the tab, and back |

| Mouse | Action |
|---|---|
| Drag a divider | Resize; double-click it for an even split |
| Ctrl+Shift+drag in a pane, or drag the grip at its top | Move the pane: onto a side of another pane, onto its middle to swap them, onto a tab, or onto + for a new tab |

### Changing the keys

The keys above are the defaults. **Settings → Keyboard → Edit shortcuts** lists them all:
click one and press the new keys, or add a second set with **+**. A few actions have no keys
to begin with, such as moving a pane to a new tab, saving a layout or clearing the scrollback. The ones you
change are kept in the settings file under `[shortcuts]`, for example
`newTab=Ctrl+Shift+T; F2`, or `none` for no keys. Keys your compositor uses never reach
Terminaali.

## Configuration

Everything can be changed on the settings page (Ctrl+,). Changes apply straight away and
are saved in `~/.config/terminaali/terminaali.conf`.

| Group | Settings |
|---|---|
| Colours | Wallpaper or Tokyo Night; whether programs' 16 colours follow the wallpaper; background opacity |
| Text | Font, size, line height |
| Cursor | Block, bar or underline; blinking (programs like vim can still change it) |
| Scrolling | Scrollback length, wheel speed |
| Shell, tabs and windows | Shell command (empty means your login shell; arguments allowed, like `fish -l`); shell integration; when to ask before pasting; the editor for errors; hide the tab bar with one tab; one process for all windows; whether new tabs start in the current folder or at home |
| Layouts | Save this window as a layout; open, edit or delete saved ones |
| Startup | Bring back last time's windows, tabs and panes; with what was in each pane |
| Quick terminal | Height; hide when you click elsewhere |
| Alerts | Ask before closing running programs; notify when long commands finish, and after how long; flash on bell |
| Performance | Draw with the GPU or the CPU (takes effect after a restart) |

### Shell integration

Shell integration lets your shell tell Terminaali where each prompt, command and output
starts, and how each command ended. This gives you the marks beside commands, prompt
jumping, output selection, the command history panel and exit status in notifications. It uses the standard OSC 133
and OSC 7 sequences, so a prompt or shell that already sends them works too.

- **fish:** automatic. Terminaali adds its script folder to `XDG_DATA_DIRS` for the shells
  it starts, and fish loads `fish/vendor_conf.d/terminaali.fish` from there.
- **bash:** add this line to the end of `~/.bashrc`:
  ```sh
  [ -n "$TERMINAALI_SHELL_INTEGRATION" ] && source "$TERMINAALI_SHELL_INTEGRATION/terminaali.bash"
  ```
- **zsh:** add this line to the end of `~/.zshrc`:
  ```sh
  [ -n "$TERMINAALI_SHELL_INTEGRATION" ] && source "$TERMINAALI_SHELL_INTEGRATION/terminaali.zsh"
  ```

The scripts are written to `~/.local/share/terminaali/shell-integration` when Terminaali
starts, and only act inside Terminaali. The setting turns off the automatic setup for fish.

The command history belongs to its pane and is kept in memory only, up to 500 commands.
Clearing the screen doesn't empty it, closing the pane does. A command with a space in front
is left out, like in most shells' own history.

### Opening errors in your editor

Hover over a place in a file that a program printed, and Ctrl+click it (or pick it in hint
mode) to open the file at that line. These are recognised: `main.cpp:42`, `main.cpp:42:7`,
`main.cpp(42,7)` and Python's `File "main.py", line 42`. The file has to exist, seen from
the folder the shell is in. Without a line number, files open in their usual app.

Terminaali uses the first of these it finds: Editori, VS Code, VSCodium, Cursor, Zed,
Sublime Text, Kate, KWrite, gedit, Geany, and then `$VISUAL` or `$EDITOR`. To choose
yourself, go to **Settings → Shell, tabs and windows → Editor for errors**. The name is
enough for those and for Neovim, Vim, Helix, micro and nano, which open in a new window. For
any other editor, write the command with `{file}`, `{line}` and `{column}` in it.

### Saving output

**Save output** in the command history panel (Ctrl+Shift+L), and **Save this command's
output** in the right-click menu, write what a command printed to a text file. The command
palette can also save the last command's output, or everything in the pane. Your system's
file picker asks where; without one, Terminaali asks itself. Single commands need shell
integration.

### Pasting

When text with a line break would run as soon as it's pasted, Terminaali shows it and asks
first. fish, and newer versions of bash and zsh, put pasted lines at the prompt instead of
running them, so there it doesn't ask. The setting can also ask for anything with several
lines or `sudo`, or never. Control characters in pasted text are always left out, as they
could be used to make a shell run it anyway.

### Layouts

A layout opens a set of tabs and split panes in one go, each pane in its folder and with its
command running: an editor, a build and a dev server for one project, say. Set the window up
the way you want it, then pick **Save as a layout** in the command palette (Ctrl+Shift+P).
What's running in each pane is filled in as its command, and you can change the folders and
commands before saving. When a command ends, its pane goes back to the shell.

Open one from the command palette (Shift+Enter opens it in a new window), from **Settings →
Layouts**, or by name, which also works on a key in your compositor:

```sh
terminaali --layout "Web dev"
```

Layouts are kept in `~/.config/terminaali/layouts.json`, which can be edited by hand too.

### Quick terminal

Bind a key in your compositor to run `terminaali --quick`. Each press shows or hides a
terminal that drops down from the top of the screen you're working on, and it keeps its
tabs, panes and shells between presses. It also hides when you click another window, or
when you press Esc at an empty prompt (while a program like btop, vim or less is running,
or you've typed something, Esc goes to the terminal as usual). Terminaali keeps running
for it even when no other windows are open.

```lua
-- Hyprland 0.55 and newer (Lua config)
hl.bind("SUPER + grave", hl.dsp.exec_cmd("terminaali --quick"))
```
```ini
# Older Hyprland (hyprlang config)
bind = SUPER, grave, exec, terminaali --quick
```

With layer-shell-qt installed when Terminaali is built, the quick terminal is a
layer-shell panel, so it needs no window rules and works the same on Hyprland, Sway, niri
and river. Without it, it's a frameless window that keeps itself on top. Its height, and
whether it hides when you click elsewhere or press Esc, are in the settings.

### Pictures

Programs that ask the terminal what it supports, like `kitten icat` and yazi, find out by
themselves that Terminaali shows pictures. Ones that go by the terminal's name instead need
to be told which protocol to use. Some to try:

```sh
kitten icat photo.jpg         # from the kitty package
chafa -f kitty photo.jpg      # or -f sixels; newer chafa versions work it out by themselves
img2sixel photo.jpg           # from libsixel
fastfetch --logo-type kitty-direct --logo ~/Pictures/logo.png
```

Both protocols are covered as programs use them:

- **kitty graphics protocol:** PNG, RGB and RGBA data, zlib compression, and sent directly,
  in chunks, through a file, a temporary file or shared memory. Pictures can be placed
  several times, cropped, scaled to a number of cells, drawn over or under the text, and
  deleted in all the protocol's ways. Unicode placeholders work too. Animation isn't
  supported; such programs show the first frame.
- **sixel:** up to 1 024 colours, RGB and HLS, transparent backgrounds. Programs can ask
  for the cell size in pixels (`CSI 16 t`) and the largest sixel picture (`XTSMGRAPHICS`).

A picture keeps its place in the text: it scrolls into the scrollback, moves when lines
rewrap on resize, and disappears when the cells under it are cleared, such as by `clear`,
Ctrl+L or a full-screen program redrawing. Each pane keeps at most 128 MB of pictures,
dropping the oldest first. **Settings → Shell, tabs and windows → Pictures from programs**
turns all of this off.

### What programs can do

Neovim, Helix, fish, tmux and others ask the terminal what it supports and use it by
themselves:

- **Keys:** all of the kitty keyboard protocol except event serials. Programs turn it on
  while they run; the shell integration for bash and zsh turns it off again after one that
  crashed. Terminaali's own shortcuts still come first.
- **Clipboard:** text copied in Neovim or tmux reaches your clipboard, also from another
  computer over SSH. For tmux, add `set -s set-clipboard on` to `~/.tmux.conf`. Reading the
  clipboard is off, since any program, also on a computer you're logged in to, could then
  see what you've copied. Both have a switch in **Settings → Shell, tabs and windows**.
- **Colours:** programs can read the text, background, cursor, selection and palette colours,
  and change them for their pane. `reset` brings the theme's colours back.

### Restoring windows, tabs and panes

When Terminaali starts without a folder or command (from your app launcher or a keybind),
it reopens the windows that were open last time. Tabs keep their names and splits, and
each pane gets a shell in the folder it was in, with its old text above it. Programs that
were running aren't started again.

The session is saved to `~/.local/state/terminaali/session.json` (readable only by you)
while you work, when the last window closes, and when you log out or shut down. A window
you close while others stay open isn't brought back, and closing every tab yourself means
the next start is a fresh window. Both parts can be turned off in the settings.

### Colours from your wallpaper

With **Colours: Wallpaper**, Terminaali takes one colour from your current wallpaper and
turns its interface towards it. Program colours lean towards it as well but stay
distinct from each other, so `ls`, git and prompts keep their meaning. It looks for the
wallpaper in this order:

1. `$XDG_STATE_HOME/shell-new/palette.json`, a file containing `{"source": "#rrggbb"}`
2. `$XDG_STATE_HOME/shell-new/wallpapers`, lines of the form `MONITOR|/path/to/image`
3. `hyprctl hyprpaper listactive`

If none of these find a wallpaper, it uses Tokyo Night. The folder is watched, so a new
wallpaper re-themes open windows straight away. Any wallpaper tool can use the first
option by writing that file.

### Environment

| Variable | Effect |
|---|---|
| `QT_QUICK_BACKEND=software` | Draw with the CPU regardless of the setting |
| `TERM`, `COLORTERM`, `TERM_PROGRAM` | Set for programs to `xterm-256color`, `truecolor` and `Terminaali` |
| `TERM_PROGRAM_VERSION` | Set for programs to Terminaali's version |
| `TERMINAALI_SHELL_INTEGRATION` | Set for programs to the folder with the shell integration scripts |

## Project layout

```
src/
  main.cpp           start-up, command line, settings that apply before the window opens
  terminalview.*     the terminal: libvterm, drawing, keyboard and mouse, scrollback, search
  terminalview_images.cpp  pictures on the grid: kitty graphics and sixel commands, placing, drawing
  terminalview_reflow.cpp  resizing: rewrapping lines on the screen and in the scrollback
  terminalview_paste.cpp   pasting, dropping files, and when to ask first
  terminalview_programs.cpp  what programs ask for: keyboard protocol, clipboard, colours
  shortcuts.*        every keyboard shortcut, its default keys and the ones you picked
  opener.*           opening files in an editor at a line
  keyencoder.*       the kitty keyboard protocol's codes
  graphics.*         decoding sixel and kitty graphics data
  ptyprocess.*       starts the shell on a pseudo-terminal and moves bytes in and out
  instance.*         one process for all windows: later launches hand their request over
  quickpanel.*       the quick terminal's window: a layer-shell panel where possible
  colorscheme.*      colours from the wallpaper
  config.*           settings file, font list
  notifier.*         desktop notifications over D-Bus
  filepicker.*       the system's "Save as" window, through the desktop portal
  packedline.*       how lines are kept in the scrollback
qml/
  App.qml            opens windows
  Main.qml           one window: tabs and panes, shortcuts
  Session.qml        one pane with its scrollbar, search bar and hints
  TabStrip.qml       the tab bar
  CommandPalette.qml, Layouts.qml, LayoutDialog.qml
  SettingsPage.qml   settings, with Switch, Segmented and ValueSlider controls
  Theme.qml, Prefs.qml
data/
  terminaali.svg     icon
  shell-integration/ scripts for fish, bash and zsh
nix/
  package.nix        the package for Nix, used by flake.nix
tools/
  check.sh           runs Terminaali without a screen and checks that it works
```

Every push and pull request is built on Arch Linux, Fedora, Ubuntu and with Nix, and then checked with
`tools/check.sh`. To run the same check on your own build: `sh tools/check.sh build/terminaali`.

## Credits

- [libvterm](https://www.leonerd.org.uk/code/libvterm/) by Paul Evans, for terminal emulation
- [Qt](https://www.qt.io/), for everything on screen
- The [Tokyo Night](https://github.com/enkia/tokyo-night-vscode-theme) colour scheme by enkia,
  with terminal colours from [tokyonight.nvim](https://github.com/folke/tokyonight.nvim)
- Shapes and motion after [Material 3 Expressive](https://m3.material.io/)

## License

Terminaali is free software: you can redistribute it and/or modify it under the terms of
the GNU General Public License, version 3, as published by the Free Software Foundation.
See [LICENSE](LICENSE) for the full text.
