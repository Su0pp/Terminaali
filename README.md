# Terminaali

A terminal for Linux in Tokyo Night with Material 3 Expressive shapes.
Sibling of Kansio, Kuva, Mittari and Muistio. C++ / Qt 6 / QML, with libvterm
handling the escape sequences.

## Build

Needs Qt 6 (base, declarative, svg), libvterm 0.3+, CMake and a compiler.
On Arch: `sudo pacman -S --needed qt6-base qt6-declarative qt6-svg libvterm cmake`

```sh
cmake -S . -B build && cmake --build build
./build/terminaali
```

Install (binary, desktop entry and icon): `sudo cmake --install build`

Font: JetBrainsMono Nerd Font if you have it, then JetBrains Mono, then your
system monospace font.

## Use

- `terminaali` starts your shell (`$SHELL`) in the current folder, or in your home folder
  when launched from the desktop
- `terminaali -d DIR` starts in DIR
- `terminaali -e htop` runs a program instead of the shell

### Shortcuts and mouse

| | |
|---|---|
| Ctrl+Shift+C / Ctrl+Shift+V | Copy / paste (also Shift+Insert) |
| Ctrl+Shift+A | Select all |
| Drag, double-click, triple-click | Select characters, words, lines (Shift+click extends) |
| Middle-click | Paste the last selection |
| Right-click | Menu: copy, paste, links, clear scrollback |
| Ctrl+click | Open a link |
| Wheel, Shift+PageUp/PageDown | Scroll back (Shift+wheel scrolls by pages) |
| Ctrl+Shift+Up/Down/Home/End | Scroll a line, or to the top or bottom |
| Ctrl+= / Ctrl+- / Ctrl+0 | Font size bigger / smaller / back to normal (or Ctrl+wheel) |

### Tabs

| | |
|---|---|
| Ctrl+Shift+T, or the + button | New tab, in the same folder as the current one |
| Ctrl+Shift+Q, middle-click, or × | Close tab |
| Ctrl+Tab / Ctrl+Shift+Tab | Next / previous tab (also Ctrl+PageDown / Ctrl+PageUp) |
| Alt+1 … Alt+8, Alt+9 | Go to tab 1–8, or the last tab |
| Ctrl+Shift+PageUp / PageDown | Move the tab left / right (or drag it) |
| Ctrl+Shift+R, or double-click | Rename the tab (empty name = automatic again) |
| Wheel over the tabs | Scroll them when there are many |

A spinning cookie on a tab means a program is running in it; a cyan dot means new
output in a background tab, a yellow dot means it rang the bell, and a green dot means a
long command finished there. A number on the tab is how many panes it's split into.

### Split panes

| | |
|---|---|
| Ctrl+Shift+E | Split: new pane to the right |
| Ctrl+Shift+O | Split: new pane below |
| Ctrl+Shift+W | Close the pane (the tab, if it's the last one) |
| Ctrl+Alt+arrows, or click | Move to the pane in that direction |
| Ctrl+Shift+Z | Zoom: show only this pane, and back |
| Drag a divider | Resize (double-click it for an even split) |
| Ctrl+Alt+Shift+arrows | Swap the pane with its neighbour in that direction |
| Ctrl+Shift+drag anywhere in a pane, or drag the grip at its top | Move it: onto a side of another pane, onto its middle to swap, onto a tab to move it there, or onto + for a new tab |

### Search

Ctrl+Shift+F searches the pane's scrollback. Enter or ↑ goes to older matches,
Shift+Enter or ↓ to newer ones, Aa matches case, Esc closes.

### Closing and notifications

Closing a pane, a tab or the window asks first if a program (anything other than the
shell) is still running in it. When a command that ran for 10 seconds or more finishes
in a tab you aren't looking at, or while Terminaali isn't focused, you get a desktop
notification (click it to jump there) and the window is marked urgent. A bell while
Terminaali isn't focused marks it urgent too.

In programs that use the mouse (htop, vim with mouse on), hold Shift to select text.
The scrollback keeps the last 10,000 lines.

## Settings

Ctrl+, (or the gear, or Settings in the right-click menu). Everything applies at once and
is kept in `~/.config/terminaali/terminaali.conf`.

- **Colours:** follow the wallpaper or plain Tokyo Night, using the same colour engine as
  Kansio, Kuva, Mittari and Muistio. It reads `~/.local/state/shell-new/palette.json`, then
  shell-new's `wallpapers` file, then `hyprctl hyprpaper listactive`, and re-themes live when
  the wallpaper changes. Programs' 16 colours can lean towards the wallpaper too (on by
  default) while staying distinct. Background opacity, for Hyprland's blur.
- **Text:** font (any installed monospace font), size, line height
- **Cursor:** block, bar or underline, and blinking. Programs like vim can still change it.
- **Scrolling:** scrollback length, wheel speed
- **Shell and tabs:** the shell command (empty = your login shell), and whether new tabs and
  panes start in the current folder or at home
- **Alerts:** ask before closing running programs, notify when long commands finish (and
  after how long), flash on bell

## Stages

1. Core terminal ✓
2. Scrollback, selection, copy/paste, links, zoom keys ✓
3. Tabs ✓
4. Split panes, search, close prompts, notifications ✓
5. Settings and wallpaper colours ✓
