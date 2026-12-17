#include "quickpanel.h"

#include <QGuiApplication>
#include <QMargins>
#include <QWindow>

#ifdef TERMINAALI_HAVE_LAYERSHELL
#include <LayerShellQt/Window>
#endif

QuickPanel::QuickPanel(QObject *parent)
    : QObject(parent)
{
}

bool QuickPanel::layerShell() const
{
#ifdef TERMINAALI_HAVE_LAYERSHELL
    return QGuiApplication::platformName().startsWith(QLatin1String("wayland"));
#else
    return false;
#endif
}

void QuickPanel::prepare(QWindow *window)
{
    if (!window)
        return;
#ifdef TERMINAALI_HAVE_LAYERSHELL
    if (layerShell()) {
        using LS = LayerShellQt::Window;
        LS *panel = LS::get(window);
        panel->setScope(QStringLiteral("terminaali-quick"));
        panel->setLayer(LS::LayerTop);
        // Along the top edge, full width; the margins make it a floating card
        panel->setAnchors(LS::Anchors(LS::AnchorTop | LS::AnchorLeft | LS::AnchorRight));
        panel->setMargins(QMargins(8, 8, 8, 0));
        panel->setExclusiveZone(0); // drop below bars, don't push windows around
        panel->setKeyboardInteractivity(LS::KeyboardInteractivityOnDemand);
#if TERMINAALI_LAYERSHELL_VERSION >= 0x060700
        panel->setWantsToBeOnActiveScreen(true); // the screen you're working on
#else
        panel->setScreenConfiguration(LS::ScreenFromCompositor);
#endif
#if TERMINAALI_LAYERSHELL_VERSION >= 0x060500
        panel->setActivateOnShow(true);
#endif
        return;
    }
#endif
    // Anywhere else: a frameless window that stays on top
    window->setFlags(window->flags() | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
}
