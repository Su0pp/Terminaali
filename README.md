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
| Ctrl+Shift+W, middle-click, or × | Close tab |
| Ctrl+Tab / Ctrl+Shift+Tab | Next / previous tab (also Ctrl+PageDown / Ctrl+PageUp) |
| Alt+1 … Alt+8, Alt+9 | Go to tab 1–8, or the last tab |
| Ctrl+Shift+PageUp / PageDown | Move the tab left / right (or drag it) |
| Ctrl+Shift+R, or double-click | Rename the tab (empty name = automatic again) |
| Wheel over the tabs | Scroll them when there are many |

A spinning cookie on a tab means a program is running in it; a cyan dot means new
output in a background tab, and a yellow dot means it rang the bell.

In programs that use the mouse (htop, vim with mouse on), hold Shift to select text.
The scrollback keeps the last 10,000 lines.

## Stages

1. Core terminal ✓
2. Scrollback, selection, copy/paste, links, zoom keys ✓
3. Tabs ✓
4. Split panes, search, close prompts, notifications
5. Settings and wallpaper colours
