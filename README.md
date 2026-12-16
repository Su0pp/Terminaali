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
- Ctrl+Shift+V or Shift+Insert pastes, Ctrl+wheel changes the font size

## Stages

1. Core terminal ← done
2. Scrollback, selection, copy/paste, links, zoom keys
3. Tabs
4. Split panes, search, close prompts, notifications
5. Settings and wallpaper colours
