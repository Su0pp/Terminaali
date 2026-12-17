#pragma once

#include <QObject>

class QWindow;

// The drop-down quick terminal's window. With layer-shell-qt on Wayland it becomes a
// layer-shell panel along the top of the active screen (like Kitty's and Ghostty's quick
// terminals): no window rules needed, on Hyprland, Sway, niri or river. Otherwise it stays
// an ordinary frameless window that keeps itself on top.
class QuickPanel : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool layerShell READ layerShell CONSTANT)

public:
    explicit QuickPanel(QObject *parent = nullptr);

    // Built with layer-shell-qt and running on Wayland
    bool layerShell() const;

    // Call once, before the window is first shown
    Q_INVOKABLE void prepare(QWindow *window);
};
