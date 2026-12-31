#include "terminalview.h"
#include "opener.h"
#include "graphics.h"
#include "keyencoder.h"
#include "shortcuts.h"
#include "ptyprocess.h"

#include <QClipboard>
#include <QDateTime>
#include <QDesktopServices>
#include <QElapsedTimer>
#include <QTextLayout>
#include <QtMath>
#include <QFile>
#include <QFileInfo>
#include <QDir>
#include <QLocale>
#include <QSysInfo>
#include <QRegularExpression>
#include <QUrl>
#include <QFontMetricsF>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QPainter>
#include <QPainterPath>
#include <QQuickWindow>
#include <QtMath>

#include <algorithm>
#include <cctype>
#include <cstring>

namespace {

// Tokyo Night terminal colours (normal, then bright)
const char *const kDefaultAnsi[16] = {
    "#15161e", "#f7768e", "#9ece6a", "#e0af68", "#7aa2f7", "#bb9af7", "#7dcfff", "#a9b1d6",
    "#414868", "#ff899d", "#9fe044", "#faba4a", "#8db0ff", "#c7a9ff", "#a4daff", "#c0caf5",
};

VTermColor rgb(const QColor &c)
{
    VTermColor v;
    vterm_color_rgb(&v, uint8_t(c.red()), uint8_t(c.green()), uint8_t(c.blue()));
    return v;
}

bool isSimple(uint32_t ch) { return ch >= 0x20 && ch < 0x7f; }

// Touchpads scroll this much faster than one pixel per pixel
constexpr qreal kTouchpadSpeed = 1.5;

constexpr uint32_t kWideFiller = 0xffffffffu; // right half of a wide character


bool isWordChar(uint32_t ch)
{
    if (ch == 0 || ch == kWideFiller)
        return false;
    if (ch > 0x7f)
        return QChar::isLetterOrNumber(char32_t(ch));
    return std::isalnum(int(ch)) || std::strchr("-_./~:@%+#?&=", int(ch));
}

struct Cell
{
    QRgb fg = 0, bg = 0;
    bool hasBg = false; // false = the surface behind shows through
    int font = 0;
    int width = 1;
    int nch = 0;
    uint32_t ch[VTERM_MAX_CHARS_PER_CELL];
    quint32 imageId = 0; // a kitty placeholder: the image its colour names
    VTermScreenCellAttrs attrs;
};

} // namespace

QString TerminalView::s_integrationDir;

TerminalView::TerminalView(QQuickItem *parent)
    : QQuickPaintedItem(parent)
{
    setFlag(ItemAcceptsInputMethod, false);
    setFlag(ItemIsFocusScope, false);
    setActiveFocusOnTab(false); // Tab on the settings page mustn't end up typing in here
    setAcceptedMouseButtons(Qt::AllButtons);
    setAcceptHoverEvents(true);
    setFlag(ItemAcceptsDrops, true);
    m_searchTimer.setSingleShot(true);
    m_searchTimer.setInterval(300);
    connect(&m_searchTimer, &QTimer::timeout, this, &TerminalView::refreshSearch);
    setCursor(Qt::IBeamCursor);
    setFillColor(Qt::transparent);
    setOpaquePainting(false);
    setAntialiasing(true);

    m_fontFamilies = {QStringLiteral("JetBrainsMono Nerd Font"), QStringLiteral("JetBrains Mono"),
                      QStringLiteral("monospace")};
    for (const char *c : kDefaultAnsi)
        m_ansi << QColor(QString::fromLatin1(c));

    m_vt = vterm_new(m_rows, m_cols);
    vterm_set_utf8(m_vt, 1);
    vterm_output_set_callback(m_vt, &TerminalView::cbOutput, this);
    m_state = vterm_obtain_state(m_vt);
    vterm_state_set_bold_highbright(m_state, 0);
    m_screen = vterm_obtain_screen(m_vt);

    static VTermScreenCallbacks callbacks = [] {
        VTermScreenCallbacks cb;
        std::memset(&cb, 0, sizeof cb);
        cb.damage = &TerminalView::cbDamage;
        cb.movecursor = &TerminalView::cbMoveCursor;
        cb.settermprop = &TerminalView::cbSetTermProp;
        cb.bell = &TerminalView::cbBell;
        cb.sb_pushline = &TerminalView::cbPushLine;
        cb.sb_popline = &TerminalView::cbPopLine;
        cb.sb_clear = &TerminalView::cbClearScrollback;
        return cb;
    }();
    vterm_screen_set_callbacks(m_screen, &callbacks, this);
    // Codes libvterm doesn't know itself come here: shell integration (OSC 133, OSC 7)
    static VTermStateFallbacks fallbacks = [] {
        VTermStateFallbacks fb;
        std::memset(&fb, 0, sizeof fb);
        fb.osc = &TerminalView::cbOsc;
        fb.apc = &TerminalView::cbApc; // kitty graphics
        fb.dcs = &TerminalView::cbDcs; // sixel
        fb.csi = &TerminalView::cbCsi; // pixel sizes, sixel limits
        return fb;
    }();
    vterm_state_set_unrecognised_fallbacks(m_state, &fallbacks, this);
    static const VTermSelectionCallbacks clipboard = {&TerminalView::cbSetClipboard, &TerminalView::cbQueryClipboard};
    vterm_state_set_selection_callbacks(m_state, &clipboard, this, m_selectionBuffer, sizeof m_selectionBuffer);
    vterm_screen_set_damage_merge(m_screen, VTERM_DAMAGE_SCREEN);
    vterm_screen_enable_altscreen(m_screen, 1);
    // Lines are rewrapped in terminalview_reflow.cpp, not by libvterm
    vterm_screen_enable_reflow(m_screen, false);
    vterm_screen_reset(m_screen, 1);
    applyColors();
    updateFontMetrics();

    m_blinkTimer.setInterval(530);
    connect(&m_blinkTimer, &QTimer::timeout, this, [this] {
        m_blinkOn = !m_blinkOn;
        // Stop blinking after a while of no activity, like most terminals; saves power.
        if (m_blinkOn && m_blinkTimer.property("count").toInt() > 30) {
            m_blinkTimer.stop();
        }
        m_blinkTimer.setProperty("count", m_blinkTimer.property("count").toInt() + 1);
        requestPaintChanged();
    });

    m_syncTimeout.setSingleShot(true);
    m_syncTimeout.setInterval(qEnvironmentVariableIntValue("TERMINAALI_SYNC_TIMEOUT") > 0
                                  ? qEnvironmentVariableIntValue("TERMINAALI_SYNC_TIMEOUT") : 150);
    connect(&m_syncTimeout, &QTimer::timeout, this, [this] {
        m_syncHold = false;
        m_paintPending = false;
        requestPaintChanged();
    });
    // A few milliseconds is enough to catch a frame that arrives in several reads,
    // and too short to notice when typing.
    m_repaintDelay.setSingleShot(true);
    m_repaintDelay.setInterval(4);
    connect(&m_repaintDelay, &QTimer::timeout, this, &TerminalView::requestPaintChanged);

    m_scrollTimer.setInterval(16);
    connect(&m_scrollTimer, &QTimer::timeout, this, &TerminalView::stepScroll);
    m_autoScroll.setInterval(40);
    connect(&m_autoScroll, &QTimer::timeout, this, [this] {
        // Dragging a selection past the top or bottom edge scrolls
        const qreal over = m_lastMouse.y() < 0 ? -m_lastMouse.y() : m_lastMouse.y() - height();
        if (over <= 0 || m_altScreen)
            return;
        const qreal lines = qBound<qreal>(0.25, over / m_cellH, 4);
        scrollTo(m_scrollPos + (m_lastMouse.y() < 0 ? lines : -lines));
        updateSelection(posAt(QPointF(m_lastMouse.x(), qBound<qreal>(0, m_lastMouse.y(), height() - 1)), true));
    });

    // Which program is in front and which folder the shell is in, for tab titles
    m_infoTimer.setSingleShot(true);
    connect(&m_infoTimer, &QTimer::timeout, this, [this] {
        refreshProcessInfo();
        m_infoAgain = !m_infoAgain;
        if (m_infoAgain) // once more, in case it was still getting going
            m_infoTimer.start(2500);
    });

    m_pty = new Pty(this);
    connect(m_pty, &Pty::received, this, &TerminalView::onReceived);
    connect(m_pty, &Pty::finished, this, [this](int code) {
        m_infoTimer.stop();
        setProgress(0, 0);
        emit runningChanged();
        emit finished(code);
    });
}

TerminalView::~TerminalView()
{
    delete m_pty; // hang up the shell before libvterm goes away
    m_pty = nullptr;
    vterm_free(m_vt);
}

// ---------------------------------------------------------------- setup

void TerminalView::componentComplete()
{
    QQuickPaintedItem::componentComplete();
    m_complete = true;
    // Wait for the layout to give us a size so the shell starts at the right one.
    QMetaObject::invokeMethod(this, &TerminalView::startIfReady, Qt::QueuedConnection);
}

void TerminalView::startIfReady()
{
    if (m_started || !m_complete || width() < 1 || height() < 1)
        return;
    m_started = true;
    updateGrid();
    if (!m_restoredContent.isEmpty()) {
        // What this pane showed last time, then a quiet note, then the new shell below
        onReceived(m_restoredContent.toUtf8() + "\x1b[0m\r\n\x1b[3;90m  ⟲ Restored\x1b[0m\r\n\r\n");
        m_restoredContent.clear();
    }
    QList<QPair<QByteArray, QByteArray>> env;
    if (m_integrationEnabled && !s_integrationDir.isEmpty()) {
        // fish loads vendor_conf.d/terminaali.fish from here by itself; bash and zsh users
        // source the script from $TERMINAALI_SHELL_INTEGRATION in their rc file
        const QByteArray dir = s_integrationDir.toLocal8Bit();
        QByteArray dataDirs = qgetenv("XDG_DATA_DIRS");
        if (dataDirs.isEmpty())
            dataDirs = "/usr/local/share:/usr/share";
        env << qMakePair(QByteArray("TERMINAALI_SHELL_INTEGRATION"), dir)
            << qMakePair(QByteArray("XDG_DATA_DIRS"), dir + ':' + dataDirs);
    }
    if (!m_pty->start(m_program, m_arguments, m_workDir, m_cols, m_rows, env)) {
        const QByteArray msg = "\x1b[31mTerminaali couldn't start the shell.\x1b[0m\r\n";
        onReceived(msg);
        return;
    }
    m_pty->resize(m_cols, m_rows, qRound(m_cols * m_cellW * deviceRatio()), qRound(m_rows * m_cellH * deviceRatio()));
    emit runningChanged();
    refreshProcessInfo();
    m_infoTimer.start(700);
    if (!m_startCommand.isEmpty()) // without shell integration there's no telling when it's ready
        QTimer::singleShot(1500, this, [this] {
            if (!hasShellIntegration())
                runStartCommand();
        });
}

void TerminalView::runStartCommand()
{
    if (m_startCommand.isEmpty() || !running())
        return;
    const QString command = std::exchange(m_startCommand, QString());
    if (!enterCommand(command, true).isEmpty())
        sendText(command + QLatin1Char('\r')); // the shell gets to it when it's done
}

bool TerminalView::running() const { return m_pty && m_pty->isRunning(); }

void TerminalView::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry)
{
    QQuickPaintedItem::geometryChange(newGeometry, oldGeometry);
    if (newGeometry.size() != oldGeometry.size()) {
        updateGrid();
        startIfReady();
    }
}

void TerminalView::updateFontMetrics()
{
    m_shaped.clear();
    for (int i = 0; i < 4; ++i) {
        QFont f;
        f.setFamilies(m_fontFamilies);
        f.setStyleHint(QFont::Monospace);
        f.setFixedPitch(true);
        f.setPointSizeF(m_fontSize);
        f.setKerning(false);
        f.setHintingPreference(QFont::PreferFullHinting);
        f.setBold(i & 1);
        f.setItalic(i & 2);
        m_fonts[i] = f;
    }
    const QFontMetricsF fm(m_fonts[0]);
    // Whole pixels per cell, so neighbouring backgrounds meet without seams.
    m_cellW = qMax<qreal>(1, qRound(fm.horizontalAdvance(QLatin1Char('M'))));
    const qreal natural = fm.ascent() + fm.descent();
    m_cellH = qMax<qreal>(1, qCeil(natural * m_lineHeight));
    m_ascent = qRound(fm.ascent() + (m_cellH - natural) / 2);
    // Nudge each style so every character advances exactly one cell; then a
    // whole run of text can be drawn at once and still sit on the grid.
    for (QFont &f : m_fonts) {
        const qreal adv = QFontMetricsF(f).horizontalAdvance(QLatin1Char('M'));
        f.setLetterSpacing(QFont::AbsoluteSpacing, m_cellW - adv);
    }
    updateGrid();
    requestPaint();
}

void TerminalView::updateGrid(bool force)
{
    const int cols = qMax(2, int(width() / m_cellW));
    const int rows = qMax(2, int(height() / m_cellH)); // libvterm loses lines with only one
    if (cols == m_cols && rows == m_rows)
        return;
    if (m_inString && !force) {
        // Half of a picture or a title has arrived, and moving the cursor now would break it
        // off: wait for the rest, though not for long
        if (!m_gridWaiting) {
            m_gridWaiting = true;
            QTimer::singleShot(300, this, [this] { if (m_gridWaiting) updateGrid(true); });
        }
        return;
    }
    m_gridWaiting = false;
    m_cols = cols;
    m_rows = rows;
    clearSelection();
    m_link = Link();
    resizeScreen(rows, cols);
    vterm_screen_flush_damage(m_screen);
    setScrollPos(qMin(m_scrollPos, qreal(m_sb.size())));
    m_scrollTarget = m_scrollPos;
    if (m_started)
        m_pty->resize(cols, rows, qRound(cols * m_cellW * deviceRatio()), qRound(rows * m_cellH * deviceRatio()));
    m_screenTouched = true;
    if (!m_images.empty())
        checkImages(); // rewrapped lines moved them
    emit gridChanged();
    requestPaint();
    if (!m_commands.empty())
        updateMarkers();
}

void TerminalView::applyColors()
{
    ++m_paletteChanges;
    for (int i = 0; i < 16 && i < m_ansi.size(); ++i) {
        const VTermColor c = rgb(currentColor(i));
        vterm_state_set_palette_color(m_state, i, &c);
    }
    const VTermColor fg = rgb(currentColor(256)), bg = rgb(currentColor(257));
    vterm_screen_set_default_colors(m_screen, &fg, &bg);
    requestPaint();
}

void TerminalView::setFontFamilies(const QStringList &families)
{
    if (families == m_fontFamilies || families.isEmpty())
        return;
    m_fontFamilies = families;
    updateFontMetrics();
    emit fontChanged();
}

void TerminalView::setDefaultFontSize(qreal size)
{
    m_defaultFontSize = qBound<qreal>(5, size, 72);
    setFontSize(m_defaultFontSize);
    emit fontChanged();
}

void TerminalView::setCursorStyle(int style)
{
    if (style == m_userCursorStyle) return;
    m_userCursorStyle = style;
    if (!m_appCursorShape)
        m_cursorShape = style == 1 ? VTERM_PROP_CURSORSHAPE_UNDERLINE
                      : style == 2 ? VTERM_PROP_CURSORSHAPE_BAR_LEFT : VTERM_PROP_CURSORSHAPE_BLOCK;
    requestPaint();
    emit cursorChanged();
}

void TerminalView::setCursorBlink(bool blink)
{
    if (blink == m_userCursorBlink) return;
    m_userCursorBlink = blink;
    if (!m_appCursorBlink) {
        m_cursorBlinkEnabled = blink;
        restartBlink();
    }
    requestPaint();
    emit cursorChanged();
}

void TerminalView::setFontSize(qreal size)
{
    size = qBound<qreal>(5, size, 72);
    if (qFuzzyCompare(size, m_fontSize))
        return;
    m_fontSize = size;
    updateFontMetrics();
    emit fontChanged();
}

void TerminalView::setLineHeight(qreal factor)
{
    factor = qBound<qreal>(0.8, factor, 2.0);
    if (qFuzzyCompare(factor, m_lineHeight))
        return;
    m_lineHeight = factor;
    updateFontMetrics();
    emit fontChanged();
}

void TerminalView::setForeground(const QColor &c)
{
    if (c == m_fg) return;
    m_fg = c;
    applyColors();
    emit colorsChanged();
}

void TerminalView::setBackground(const QColor &c)
{
    if (c == m_bg) return;
    m_bg = c;
    applyColors();
    emit colorsChanged();
}

QVariantList TerminalView::ansiColors() const
{
    QVariantList l;
    for (const QColor &c : m_ansi)
        l << c;
    return l;
}

void TerminalView::setAnsiColors(const QVariantList &colors)
{
    QList<QColor> l;
    for (const QVariant &v : colors)
        l << v.value<QColor>();
    if (l.size() < 16 || l == m_ansi)
        return;
    m_ansi = l;
    applyColors();
    emit colorsChanged();
}

void TerminalView::zoom(int steps)
{
    setFontSize(m_fontSize + steps * 0.5);
    emit zoomed();
}

void TerminalView::resetZoom()
{
    if (m_defaultFontSize > 0)
        setFontSize(m_defaultFontSize);
    emit zoomed();
}

// ---------------------------------------------------------------- libvterm

void TerminalView::handleSync(QByteArray &data)
{
    static const QByteArray begin = "\x1b[?2026h", end = "\x1b[?2026l", query = "\x1b[?2026$p";

    // "Do you support it?" — answer ourselves (1 = on, 2 = off) and keep the question
    // from libvterm, which would otherwise answer "unknown" as well.
    if (data.contains(query)) {
        data.replace(query, QByteArray());
        const QByteArray reply = m_syncHold ? "\x1b[?2026;1$y" : "\x1b[?2026;2$y";
        if (m_pty)
            m_pty->write(reply.constData(), size_t(reply.size()));
    }

    // Which came last in this chunk (also looking at the end of the previous one)
    const QByteArray scan = m_syncTail + data;
    const qsizetype b = scan.lastIndexOf(begin), e = scan.lastIndexOf(end);
    m_syncTail = data.right(8);
    if (b < 0 && e < 0)
        return;
    if (b > e) {
        m_syncHold = true;
        m_syncTimeout.start(); // started again by each new frame
    } else {
        m_syncHold = false;
        m_syncTimeout.stop();
        m_paintPending = true; // the frame is complete: show it (onReceived repaints)
    }
}

void TerminalView::onReceived(const QByteArray &data)
{
    QByteArray bytes = data;
    m_receiving = true;
    handleSync(bytes);
    feedInput(bytes.constData(), size_t(bytes.size()));
    if (m_gridWaiting && !m_inString)
        updateGrid();
    vterm_screen_flush_damage(m_screen);
    m_receiving = false;
    if (std::exchange(m_scrolled, false))
        emit scrollChanged();
    if (!m_images.empty() && m_screenTouched)
        checkImages();
    if (!m_syncHold && !m_repaintDelay.isActive())
        m_repaintDelay.start();
    m_paintPending = false;
    if (!m_commands.empty())
        updateMarkers();
    // What's running, and where, only changes along with some output
    if (m_infoAgain || !m_infoTimer.isActive()) {
        m_infoAgain = false;
        m_infoTimer.start(700);
    }
    emit activity();
}

bool TerminalView::liveBusy()
{
    refreshProcessInfo();
    return m_busy;
}

QString TerminalView::liveDirectory()
{
    if (!m_oscCwd.isEmpty() && QFileInfo(m_oscCwd).isDir())
        return m_oscCwd; // what the shell itself reported
    refreshProcessInfo();
    return m_cwd;
}

// Nix starts many programs through a script that sets them up, and calls the real one
// .name-wrapped (cut to 15 letters where the kernel says it): .nvim-wrapped is nvim
static QString unwrappedName(const QString &name)
{
    static const QRegularExpression re(QStringLiteral("^\\.(.+?)(?:-w(?:r(?:a(?:p(?:p(?:ed?)?)?)?)?)?_*)?$"));
    const auto m = re.match(name);
    // Only what Nix made: other names may start with a dot too
    if (!m.hasMatch() || (!name.contains(QLatin1String("-wrapped")) && name.size() != 15))
        return name;
    return m.captured(1);
}

void TerminalView::refreshProcessInfo()
{
    if (!m_pty || !m_pty->isRunning())
        return;
    const pid_t shell = m_pty->pid();
    const pid_t fg = m_pty->foregroundProcessGroup();
    QString name;
    if (fg > 0) {
        QFile comm(QStringLiteral("/proc/%1/comm").arg(fg));
        if (comm.open(QIODevice::ReadOnly))
            name = QString::fromLocal8Bit(comm.readAll()).trimmed();
        if (name.startsWith(QLatin1Char('.')))
            name = unwrappedName(name);
    }
    // The shell's own folder follows every cd
    const QString dir = QFileInfo(QStringLiteral("/proc/%1/cwd").arg(shell)).symLinkTarget();
    const bool busy = fg > 0 && fg != shell;
    if (name != m_fgProcess || dir != m_cwd || busy != m_busy) {
        m_fgProcess = name;
        m_cwd = dir;
        if (m_busy && !busy) // back at the shell
            setProgress(0, 0);
        m_busy = busy;
        emit processInfoChanged();
    }
}

void TerminalView::cbOutput(const char *s, size_t len, void *user)
{
    auto *self = static_cast<TerminalView *>(user);
    if (self->m_captured) {
        self->m_captured->append(s, qsizetype(len));
        return;
    }
    if (!self->m_pty)
        return;
    // Primary device attributes: libvterm says "VT100"; add what else we do. 4 is sixel,
    // 22 colour, 52 setting the clipboard
    static const char da1[] = "\x1b[?1;2c";
    if (len == sizeof da1 - 1 && std::memcmp(s, da1, len) == 0) {
        QByteArray ours = "\x1b[?62;";
        if (self->m_imagesEnabled)
            ours += "4;";
        ours += self->m_clipboardWrite ? "22;52c" : "22c";
        self->m_pty->write(ours.constData(), size_t(ours.size()));
        return;
    }
    self->m_pty->write(s, len);
}

int TerminalView::cbDamage(VTermRect, void *user)
{
    auto *self = static_cast<TerminalView *>(user);
    self->m_screenTouched = true;
    self->searchOutdated();
    self->scheduleRepaint();
    return 1;
}

int TerminalView::cbMoveCursor(VTermPos pos, VTermPos, int visible, void *user)
{
    auto *self = static_cast<TerminalView *>(user);
    self->m_cursor = pos;
    self->m_cursorVisible = visible;
    self->restartBlink();
    self->scheduleRepaint();
    return 1;
}

int TerminalView::cbSetTermProp(VTermProp prop, VTermValue *val, void *user)
{
    auto *self = static_cast<TerminalView *>(user);
    switch (prop) {
    case VTERM_PROP_CURSORVISIBLE:
        self->m_cursorVisible = val->boolean;
        break;
    case VTERM_PROP_CURSORBLINK:
        // libvterm reports its defaults while starting up; only a running program's choice counts
        if (!self->m_started) break;
        self->m_appCursorBlink = true;
        self->m_cursorBlinkEnabled = val->boolean;
        self->restartBlink();
        break;
    case VTERM_PROP_CURSORSHAPE:
        if (!self->m_started) break;
        self->m_appCursorShape = true;
        self->m_cursorShape = val->number;
        break;
    case VTERM_PROP_ALTSCREEN:
        self->m_altScreen = val->boolean;
        if (!self->m_altScreen)
            self->m_keyModes[1].clear(); // the program is gone, and with it what it asked for
        self->clearSelection();
        self->m_screenTouched = true;
        if (!self->m_altScreen) // the full-screen app is gone, and its pictures with it
            self->dropImages([](const Image &i) { return i.alt; });
        if (self->m_altScreen)
            self->scrollTo(0); // full-screen apps always show live
        emit self->scrollChanged();
        break;
    case VTERM_PROP_MOUSE:
        self->m_mouseMode = val->number;
        break;
    case VTERM_PROP_FOCUSREPORT:
        self->m_focusReport = val->boolean;
        break;
    case VTERM_PROP_REVERSE:
        self->m_reverseScreen = val->boolean;
        break;
    case VTERM_PROP_TITLE: {
        const VTermStringFragment &f = val->string;
        if (f.initial)
            self->m_titleBuf.clear();
        self->m_titleBuf.append(f.str, qsizetype(f.len));
        if (f.final) {
            const QString t = QString::fromUtf8(self->m_titleBuf).trimmed();
            if (t != self->m_title) {
                self->m_title = t;
                emit self->titleChanged();
            }
        }
        break;
    }
    default:
        return 0;
    }
    self->scheduleRepaint();
    return 1;
}

int TerminalView::cbClearScrollback(void *user)
{
    static_cast<TerminalView *>(user)->clearScrollback();
    return 1;
}

int TerminalView::cbBell(void *user)
{
    emit static_cast<TerminalView *>(user)->bell();
    return 1;
}

void TerminalView::scheduleRepaint()
{
    // While output is still arriving in pieces, wait: the repaint timer catches up.
    if (m_repaintDelay.isActive() || m_receiving)
        return;
    requestPaintChanged();
}

void TerminalView::requestPaint()
{
    // During a synchronized frame nothing repaints (not even the blinking cursor), so the
    // last complete picture stays up until the frame ends.
    if (m_syncHold) {
        m_paintPending = true;
        m_rowPrints.clear(); // and then all of it
        return;
    }
    m_rowPrints.clear();
    // (Spelled out, as an empty rectangle would be forgotten if a smaller one came after it)
    update(QRect(0, 0, qCeil(width()), qCeil(height())));
}

// A number for each row on screen that changes when anything in it would be painted
// differently, and one for what they have in common
void TerminalView::takeRowPrints(std::vector<quint64> &rows, quint64 &all) const
{
    auto mix = [](quint64 &h, quint64 v) {
        h = (h ^ v) * 0x9e3779b97f4a7c15ull;
        h ^= h >> 32;
    };
    auto color = [](const VTermColor &c) { // as it's written; the palette is counted below
        quint32 v;
        static_assert(sizeof v == sizeof c);
        std::memcpy(&v, &c, sizeof v);
        return quint64(v);
    };
    const bool focused = hasActiveFocus();
    const qreal top = topVirtual();
    all = 1;
    for (const int which : {256, 257, 258})
        mix(all, currentColor(which).rgba());
    mix(all, quint64(qRound64(top * 1000)) - quint64(m_sb.size()) * 1000); // how far it's scrolled back
    if (m_scrollPos > 0)
        mix(all, quint64(toAbs(int(std::floor(top)))));
    mix(all, m_paletteChanges);
    mix(all, (m_reverseScreen ? 1 : 0) | (focused ? 2 : 0));
    mix(all, quint64(m_cols) << 32 | quint64(m_rows));

    const bool cursor = m_cursorVisible && !m_selecting && (m_blinkOn || !focused || !m_cursorBlinkEnabled);
    const int first = int(std::floor(top));
    rows.assign(size_t(m_rows) + 1, 0);
    VTermScreenCell c;
    for (int i = 0; i <= m_rows; ++i) {
        const int virt = first + i;
        if (virt < 0 || virt >= totalLines())
            continue;
        quint64 h = 2;
        for (int col = 0; col < m_cols; ++col) {
            readCell(virt, col, c);
            quint32 attrs = 0;
            std::memcpy(&attrs, &c.attrs, qMin(sizeof attrs, sizeof c.attrs));
            mix(h, quint64(c.chars[0]) << 32 | attrs);
            mix(h, color(c.fg) << 32 | color(c.bg));
            for (int k = 1; k < VTERM_MAX_CHARS_PER_CELL && c.chars[k - 1] && c.chars[k]; ++k)
                mix(h, c.chars[k]);
        }
        if (cursor && virt - int(m_sb.size()) == m_cursor.row)
            mix(h, quint64(m_cursor.col) << 8 | quint64(m_cursorShape));
        rows[size_t(i)] = h;
    }
}

void TerminalView::requestPaintChanged()
{
    // These are placed by line rather than by what's in the row, so all of it is painted
    if (m_syncHold || m_selActive || m_selecting || m_hintMode || !m_matches.empty()
        || !m_images.empty() || !m_virtual.empty() || !m_link.url.isEmpty() || m_scrollTimer.isActive()) {
        requestPaint();
        return;
    }
    std::vector<quint64> rows;
    quint64 all;
    takeRowPrints(rows, all);
    if (all != m_viewPrint || rows.size() != m_rowPrints.size()) {
        requestPaint();
    } else {
        int from = -1, to = -1;
        for (int i = 0; i < int(rows.size()); ++i)
            if (rows[size_t(i)] != m_rowPrints[size_t(i)]) {
                from = from < 0 ? i : from;
                to = i;
            }
        if (from >= 0) {
            // A row more on each side, as some characters reach out of their row
            const qreal top = topVirtual(), offset = -(top - std::floor(top)) * m_cellH;
            const int y0 = qMax(0, qFloor(offset + (from - 1) * m_cellH));
            const int y1 = qMin(qCeil(height()), qCeil(offset + (to + 2) * m_cellH));
            update(QRect(0, y0, qCeil(width()), y1 - y0));
        }
    }
    m_rowPrints = std::move(rows);
    m_viewPrint = all;
}

QSGNode *TerminalView::updatePaintNode(QSGNode *old, UpdatePaintNodeData *data)
{
    if (!old) // a new picture (the window was hidden, say): there's nothing in it yet
        update(QRect(0, 0, qCeil(width()), qCeil(height())));
    return QQuickPaintedItem::updatePaintNode(old, data);
}

void TerminalView::itemChange(ItemChange change, const ItemChangeData &value)
{
    QQuickPaintedItem::itemChange(change, value);
    if (change == ItemDevicePixelRatioHasChanged || change == ItemVisibleHasChanged)
        requestPaint();
}

void TerminalView::restartBlink()
{
    m_blinkOn = true;
    m_blinkTimer.setProperty("count", 0);
    if (m_cursorBlinkEnabled && hasActiveFocus())
        m_blinkTimer.start();
    else
        m_blinkTimer.stop();
}

// ---------------------------------------------------------------- lines

void TerminalView::readCell(int virt, int col, VTermScreenCell &out) const
{
    const int sb = int(m_sb.size());
    std::memset(&out, 0, sizeof out);
    out.width = 1;
    if (virt >= sb) {
        vterm_screen_get_cell(m_screen, VTermPos{virt - sb, col}, &out);
        if (out.chars[0] == kWideFiller && col > 0) { // libvterm doesn't always colour these
            VTermScreenCell left;
            vterm_screen_get_cell(m_screen, VTermPos{virt - sb, col - 1}, &left);
            out.fg = left.fg;
            out.bg = left.bg;
            out.attrs = left.attrs;
        }
    } else if (virt >= 0 && col < m_sb[size_t(virt)].size()) {
        const SbCell c = m_sb[size_t(virt)].at(col);
        out.chars[0] = c.ch;
        out.chars[1] = c.combining;
        out.width = c.width;
        out.attrs = c.attrs;
        out.fg = c.fg;
        out.bg = c.bg;
    } else {
        out.fg.type = VTERM_COLOR_DEFAULT_FG;
        out.bg.type = VTERM_COLOR_DEFAULT_BG;
    }
    if (graphics::isMarker(out.chars[0])) { // under a picture: blank, for everything but checkImages
        out.chars[0] = 0;
        out.chars[1] = 0;
    }
}

bool TerminalView::lineContinues(int virt) const
{
    const int sb = int(m_sb.size());
    if (virt <= 0 || virt >= totalLines())
        return false;
    if (virt - 1 < sb)
        return m_sb[size_t(virt - 1)].wraps;
    const VTermLineInfo *info = vterm_state_get_lineinfo(m_state, virt - sb);
    return info && info->continuation;
}

QString TerminalView::lineText(int virt, std::vector<int> *colOfChar) const
{
    QString text;
    text.reserve(m_cols);
    VTermScreenCell c;
    for (int col = 0; col < m_cols; ++col) {
        readCell(virt, col, c);
        if (c.chars[0] == kWideFiller)
            continue;
        const int before = int(text.size());
        if (c.chars[0] == 0 || c.chars[0] == graphics::kPlaceholder) {
            text += QLatin1Char(' ');
        } else if (c.chars[0] < 0xd800 && c.chars[1] == 0) {
            text += QChar(ushort(c.chars[0]));
        } else {
            int n = 0;
            while (n < VTERM_MAX_CHARS_PER_CELL && c.chars[n])
                ++n;
            text += QString::fromUcs4(reinterpret_cast<const char32_t *>(c.chars), n);
        }
        if (colOfChar)
            for (int i = before; i < int(text.size()); ++i)
                colOfChar->push_back(col);
    }
    return text;
}

// ---------------------------------------------------------------- scrolling

void TerminalView::setScrollPos(qreal pos)
{
    pos = qBound<qreal>(0, pos, qreal(m_sb.size()));
    if (qFuzzyCompare(pos + 1, m_scrollPos + 1))
        return;
    m_scrollPos = pos;
    requestPaint();
    emit scrollChanged();
    if (!m_commands.empty())
        updateMarkers();
}

void TerminalView::scrollTo(qreal linesBack, bool animate)
{
    m_scrollTarget = qBound<qreal>(0, linesBack, qreal(m_sb.size()));
    if (animate) {
        if (!m_scrollTimer.isActive())
            m_scrollTimer.start();
    } else {
        m_scrollTimer.stop();
        setScrollPos(m_scrollTarget);
    }
}

void TerminalView::scrollBy(qreal lines)
{
    scrollTo(m_scrollTarget + lines, true);
}

void TerminalView::stepScroll()
{
    // Ease towards the target; land exactly on a whole line so text stays crisp.
    const qreal d = m_scrollTarget - m_scrollPos;
    if (qAbs(d) < 0.02) {
        m_scrollTimer.stop();
        setScrollPos(m_scrollTarget);
        return;
    }
    setScrollPos(m_scrollPos + d * 0.45);
}

void TerminalView::snapToBottom()
{
    if (m_scrollPos != 0 || m_scrollTarget != 0)
        scrollTo(0);
}

void TerminalView::clearScrollback()
{
    m_dropped += qint64(m_sb.size());
    m_sb.clear();
    if (!m_images.empty())
        dropImages([this](const Image &i) { return i.line + i.rows <= m_dropped; });
    while (!m_commands.empty() && m_commands.front().promptLine < m_dropped)
        m_commands.erase(m_commands.begin());
    updateMarkers();
    emit commandsChanged();
    m_scrollPos = m_scrollTarget = 0;
    clearSelection();
    requestPaint();
    emit scrollChanged();
}

// ---------------------------------------------------------------- saving

namespace {
// SGR codes for a colour (default, one of the 256, or 24-bit)
QByteArray sgrColor(const VTermColor &c, bool fg)
{
    if (fg ? VTERM_COLOR_IS_DEFAULT_FG(&c) : VTERM_COLOR_IS_DEFAULT_BG(&c))
        return fg ? "39" : "49";
    if (VTERM_COLOR_IS_INDEXED(&c)) {
        const int i = c.indexed.idx;
        if (i < 8)
            return QByteArray::number((fg ? 30 : 40) + i);
        if (i < 16)
            return QByteArray::number((fg ? 90 : 100) + i - 8);
        return (fg ? "38;5;" : "48;5;") + QByteArray::number(i);
    }
    return (fg ? "38;2;" : "48;2;") + QByteArray::number(c.rgb.red) + ';' + QByteArray::number(c.rgb.green)
           + ';' + QByteArray::number(c.rgb.blue);
}
} // namespace

// A cell's look as SGR parameters
QByteArray TerminalView::cellSgr(const VTermScreenCellAttrs &a, const VTermColor &fg, const VTermColor &bg)
{
    QByteArray sgr = "0";
    if (a.bold) sgr += ";1";
    if (a.italic) sgr += ";3";
    if (a.underline == 1) sgr += ";4";
    else if (a.underline == 2) sgr += ";21";
    else if (a.underline == 3) sgr += ";4:3";
    if (a.reverse) sgr += ";7";
    if (a.strike) sgr += ";9";
    return sgr + ';' + sgrColor(fg, true) + ';' + sgrColor(bg, false);
}

QString TerminalView::saveContent(int maxLines) const
{
    // Up to (not including) the prompt the shell is showing now: the new shell draws its own
    int end = int(m_sb.size()) + m_cursor.row; // exclusive
    if (!m_commands.empty())
        end = qMin(end, toVirt(m_commands.back().promptLine));
    if (m_altScreen)
        end = int(m_sb.size()); // a full-screen program's screen isn't worth keeping
    while (end > 0 && lineText(end - 1).trimmed().isEmpty())
        --end;
    const int start = qMax(0, end - maxLines);

    QByteArray out;
    VTermScreenCell c;
    QByteArray lastSgr = "0";
    for (int v = start; v < end; ++v) {
        // Find where the line's text (or coloured background) ends
        int used = m_cols;
        const bool goesOn = v + 1 < end && lineContinues(v + 1);
        while (used > 0) {
            readCell(v, used - 1, c);
            if (goesOn && c.chars[0] == ' ')
                break; // a space between two words, not the end
            if (c.chars[0] != 0 && c.chars[0] != ' ')
                break;
            if (!VTERM_COLOR_IS_DEFAULT_BG(&c.bg) || c.attrs.reverse)
                break;
            --used;
        }
        for (int col = 0; col < used; ++col) {
            readCell(v, col, c);
            if (c.chars[0] == 0xffffffffu)
                continue; // right half of a wide character
            const QByteArray sgr = cellSgr(c.attrs, c.fg, c.bg);
            if (sgr != lastSgr) {
                out += "\x1b[" + sgr + 'm';
                lastSgr = sgr;
            }
            if (c.chars[0] == 0) {
                out += ' ';
            } else {
                int n = 0;
                while (n < VTERM_MAX_CHARS_PER_CELL && c.chars[n])
                    ++n;
                out += QString::fromUcs4(reinterpret_cast<const char32_t *>(c.chars), n).toUtf8();
            }
        }
        // A wrapped line carries on without a line break, so it rewraps to the new width
        if (v + 1 < end && !lineContinues(v + 1)) {
            if (lastSgr != "0") {
                out += "\x1b[0m";
                lastSgr = "0";
            }
            out += "\r\n";
        }
    }
    if (!out.isEmpty())
        out += "\x1b[0m";
    return QString::fromUtf8(out);
}

// ---------------------------------------------------------------- links and hints

// A file (its full path, perhaps with a line: /src/main.cpp:42:7) or a web address
void TerminalView::openLink(const QString &target)
{
    QUrl url(target);
    if (target.startsWith(QLatin1String("www."))) {
        url = QUrl(QStringLiteral("https://") + target);
    } else if (target.startsWith(QLatin1Char('/')) || url.isLocalFile()) {
        opener::Place place;
        if (url.isLocalFile()) {
            place.path = url.toLocalFile();
            place.line = url.fragment().toInt(); // file://…#42, as ripgrep can print them
        } else {
            place = opener::parse(target);
        }
        const QString name = QFileInfo(place.path).fileName();
        if (place.line > 0 && !QFileInfo(place.path).isDir()) {
            const QString editor = opener::openAt(place, m_editorCommand);
            if (!editor.isEmpty()) {
                emit hintUsed(QStringLiteral("Opening %1 at line %2 in %3").arg(name).arg(place.line).arg(editor));
                return;
            }
            if (!m_editorCommand.trimmed().isEmpty()) {
                emit hintUsed(QStringLiteral("Couldn't start %1").arg(m_editorCommand.trimmed()));
                return;
            }
        }
        url = QUrl::fromLocalFile(place.path);
        emit hintUsed(QStringLiteral("Opening ") + (name.isEmpty() ? place.path : name));
    }
    QDesktopServices::openUrl(url);
}

// Paths, with the line number compilers and others put after them
static const QRegularExpression &pathPattern()
{
    static const QRegularExpression re(
        QStringLiteral(R"((?:~|\.{1,2})?/?[\w.@%+~-]*[/.][\w.@%+~/-]*\w)") + QLatin1String(opener::kLineSuffix)
            + QLatin1Char('?'),
        QRegularExpression::UseUnicodePropertiesOption);
    return re;
}

// The existing file a path on screen means: its full path, with the line as :42 or :42:7
QString TerminalView::resolvePath(const QString &text) const
{
    const QString dir = !m_oscCwd.isEmpty() ? m_oscCwd : m_cwd;
    auto find = [&dir](QString p) {
        if (p.startsWith(QLatin1String("~/")))
            p = QDir::homePath() + p.mid(1);
        if (p.isEmpty())
            return QString();
        const QFileInfo info(QFileInfo(p).isAbsolute() || dir.isEmpty() ? p : QDir(dir).absoluteFilePath(p));
        return info.exists() ? info.absoluteFilePath() : QString();
    };
    const opener::Place place = opener::parse(text);
    QString found = find(place.path);
    if (!found.isEmpty() && place.line > 0) {
        found += QLatin1Char(':') + QString::number(place.line);
        if (place.column > 0)
            found += QLatin1Char(':') + QString::number(place.column);
    }
    return found;
}

void TerminalView::findHints()
{
    m_hints.clear();
    const int first = qMax(0, int(std::floor(topVirtual())));
    const int last = qMin(totalLines() - 1, first + m_rows);

    auto overlaps = [this](const Pos &s, const Pos &e) {
        for (const Hint &h : m_hints)
            if (s < h.end && h.start < e)
                return true;
        return false;
    };

    // Links programs printed come first
    for (const Hyperlink &h : m_hyperlinks) {
        if (toVirt(h.end.line) < first || toVirt(h.start.line) > last || overlaps(h.start, h.end))
            continue;
        if (textRange(h.start, h.end) != h.text)
            continue;
        const QUrl url(h.url);
        const bool file = url.isLocalFile();
        m_hints.push_back(Hint{h.start, h.end, h.text, file ? url.toLocalFile() : h.url,
                               file ? HintPath : HintUrl, QString()});
    }

    // Then what can be read off the screen, a logical (unwrapped) line at a time
    static const QRegularExpression urlRe(
        QStringLiteral(R"((?:https?|ftp|file)://[^\s<>"'`]+|www\.[a-zA-Z0-9-]+\.[^\s<>"'`]+)"));
    static const QRegularExpression hashRe(QStringLiteral(R"(\b[0-9a-f]{7,40}\b)"));

    for (int v = first; v <= last;) {
        int end = v;
        while (end + 1 <= last && lineContinues(end + 1))
            ++end;
        QString text;
        std::vector<std::pair<int, int>> where;
        for (int l = v; l <= end; ++l) {
            std::vector<int> cols;
            text += lineText(l, &cols);
            for (int c : cols)
                where.emplace_back(l, c);
        }
        auto add = [&](qsizetype s, qsizetype e, HintKind kind, const QString &target) {
            if (e <= s)
                return;
            const Pos ps{toAbs(where[size_t(s)].first), where[size_t(s)].second};
            const Pos pe{toAbs(where[size_t(e - 1)].first), where[size_t(e - 1)].second + 1};
            if (!overlaps(ps, pe))
                m_hints.push_back(Hint{ps, pe, text.mid(s, e - s), target, kind, QString()});
        };
        for (auto it = urlRe.globalMatch(text); it.hasNext();) {
            const auto m = it.next();
            qsizetype s = m.capturedStart(), e = m.capturedEnd();
            while (e > s && QStringLiteral(".,;:!?'\")]").contains(text[e - 1]))
                --e;
            add(s, e, HintUrl, text.mid(s, e - s));
        }
        for (auto it = pathPattern().globalMatch(text); it.hasNext();) {
            const auto m = it.next();
            const QString target = resolvePath(m.captured());
            if (!target.isEmpty())
                add(m.capturedStart(), m.capturedEnd(), HintPath, target);
        }
        for (auto it = hashRe.globalMatch(text); it.hasNext();) {
            const auto m = it.next();
            const QString h = m.captured();
            // A hash has both digits and letters (not a plain number or word)
            if (h.contains(QRegularExpression(QStringLiteral("[0-9]"))) && h.contains(QRegularExpression(QStringLiteral("[a-f]"))))
                add(m.capturedStart(), m.capturedEnd(), HintHash, h);
        }
        v = end + 1;
    }

    // Reading order, then labels: home-row letters first; two letters when there are many
    std::sort(m_hints.begin(), m_hints.end(), [](const Hint &a, const Hint &b) { return a.start < b.start; });
    static const QString alphabet = QStringLiteral("asdfjklghqwertyuiopzxcvbnm");
    const int n = int(m_hints.size());
    for (int i = 0; i < n; ++i) {
        if (n <= alphabet.size())
            m_hints[size_t(i)].label = alphabet.at(i);
        else
            m_hints[size_t(i)].label = QString(alphabet.at(i / alphabet.size() % alphabet.size())) + alphabet.at(i % alphabet.size());
    }
}

void TerminalView::startHints()
{
    refreshProcessInfo(); // the current folder, for paths
    findHints();
    if (m_hints.empty()) {
        emit hintUsed(QStringLiteral("Nothing to pick on screen"));
        return;
    }
    m_hintMode = true;
    m_hintTyped.clear();
    requestPaint();
    emit hintModeChanged();
}

void TerminalView::cancelHints()
{
    if (!m_hintMode)
        return;
    m_hintMode = false;
    m_hints.clear();
    m_hintTyped.clear();
    requestPaint();
    emit hintModeChanged();
}

void TerminalView::useHint(int index, bool copy)
{
    const Hint h = m_hints[size_t(index)];
    cancelHints();
    // Hashes are only ever copied; links and paths open unless Shift was held
    if (copy || h.kind == HintHash) {
        QGuiApplication::clipboard()->setText(h.kind == HintPath ? h.text : h.target, QClipboard::Clipboard);
        emit hintUsed(QStringLiteral("Copied ") + (h.kind == HintPath ? h.text : h.target));
    } else {
        if (h.kind != HintPath)
            emit hintUsed(QStringLiteral("Opening ") + h.text);
        openLink(h.target); // says itself what it does with a file
    }
}

// ---------------------------------------------------------------- shell integration

int TerminalView::cbOsc(int command, VTermStringFragment frag, void *user)
{
    const bool color = command == 4 || (command >= 10 && command <= 19) || command == 104
                       || (command >= 110 && command <= 119);
    if (command != 133 && command != 7 && command != 8 && command != 9 && !color)
        return 0; // not ours
    auto *self = static_cast<TerminalView *>(user);
    if (frag.initial)
        self->m_oscBuf.clear();
    self->m_oscBuf.append(frag.str, qsizetype(frag.len));
    if (frag.final && color)
        self->colorCommand(command, self->m_oscBuf);
    else if (frag.final)
        self->handleOsc(command, self->m_oscBuf);
    return 1;
}

void TerminalView::setProgress(int state, int value)
{
    if (state < 0 || state > 4)
        return;
    // Failed and paused may leave the number out: it stays where it was
    value = state == 0 || state == 3 ? 0 : value < 0 ? (state == 1 ? 0 : m_progressValue) : qMin(value, 100);
    if (state == m_progressState && value == m_progressValue)
        return;
    m_progressState = state;
    m_progressValue = value;
    emit progressChanged();
}

void TerminalView::forgetCommandsFrom(qint64 line)
{
    // A prompt appeared at or above earlier ones: the screen was cleared (clear, Ctrl+L)
    // and those are gone
    while (!m_commands.empty() && m_commands.back().promptLine >= line)
        m_commands.pop_back();
}

TerminalView::Pos TerminalView::cursorPos() const
{
    VTermPos cur;
    vterm_state_get_cursorpos(m_state, &cur);
    return Pos{toAbs(int(m_sb.size()) + cur.row), cur.col};
}

void TerminalView::handleOsc(int command, const QByteArray &data)
{
    if (command == 8) {
        // OSC 8 ; params ; URI — a link starts; an empty URI ends it
        const qsizetype semi = data.indexOf(';');
        const QString uri = semi >= 0 ? QString::fromUtf8(data.mid(semi + 1)) : QString();
        const Pos here = cursorPos();
        if (m_hyperlinkOpen && m_hyperlinkStart < here) {
            Hyperlink h{m_hyperlinkStart, here, m_hyperlinkUrl, textRange(m_hyperlinkStart, here)};
            if (!h.text.trimmed().isEmpty())
                m_hyperlinks.push_back(h);
            if (m_hyperlinks.size() > 5000)
                m_hyperlinks.erase(m_hyperlinks.begin(), m_hyperlinks.begin() + 1000);
        }
        m_hyperlinkOpen = !uri.isEmpty();
        m_hyperlinkStart = here;
        m_hyperlinkUrl = uri;
        return;
    }
    if (command == 9) {
        // OSC 9 ; 4 ; state ; percent — ConEmu's progress reports, which others took over
        const QList<QByteArray> parts = data.split(';');
        if (parts.value(0) == "4")
            setProgress(parts.value(1).toInt(), parts.size() > 2 && !parts.at(2).isEmpty() ? parts.at(2).toInt() : -1);
        return;
    }
    if (command == 7) {
        // file://host/path: only trust it for this computer (not over ssh)
        const QUrl url(QString::fromUtf8(data));
        const QString host = url.host();
        if (url.isLocalFile() || url.scheme() == QLatin1String("file")) {
            if (host.isEmpty() || host == QLatin1String("localhost") || host == QSysInfo::machineHostName())
                m_oscCwd = url.path();
            else
                m_oscCwd.clear();
        }
        return;
    }
    if (m_altScreen || data.isEmpty())
        return;

    VTermPos cur;
    vterm_state_get_cursorpos(m_state, &cur);
    const qint64 line = toAbs(int(m_sb.size()) + cur.row);
    const bool had = hasShellIntegration();

    switch (data.at(0)) {
    case 'A': { // a prompt starts
        setProgress(0, 0); // whatever it was, it's over
        if (!m_commands.empty() && m_commands.back().promptLine == line)
            break; // the same mark twice (e.g. fish marks prompts itself too)
        forgetCommandsFrom(line);
        if (!m_commands.empty()) {
            Command &last = m_commands.back();
            if (last.outputStart >= 0 && last.outputEnd.line < 0)
                last.outputEnd = Pos{line, 0}; // never got its "finished" mark
        }
        // Same for the history: whatever it was is over
        if (!m_history.empty() && m_history.back().endedMs < 0) {
            m_history.back().endedMs = QDateTime::currentMSecsSinceEpoch();
            emit historyChanged();
        }
        Command c;
        c.id = m_nextCommandId++;
        c.promptLine = line;
        m_commands.push_back(c);
        break;
    }
    case 'B': // the prompt ends; what's typed next is the command
        if (!m_commands.empty() && m_commands.back().outputStart < 0)
            m_commands.back().inputStart = Pos{line, cur.col};
        if (!m_startCommand.isEmpty()) // let the shell finish drawing its prompt first
            QTimer::singleShot(50, this, &TerminalView::runStartCommand);
        break;
    case 'C': { // the command runs; output starts here
        if (m_commands.empty()) {
            Command c;
            c.id = m_nextCommandId++;
            c.promptLine = line;
            m_commands.push_back(c);
        }
        Command &c = m_commands.back();
        // The shell may say exactly what it runs; otherwise it's read off the screen
        QString exact;
        for (const QByteArray &part : data.split(';'))
            if (part.startsWith("cmdline_url="))
                exact = QString::fromUtf8(QByteArray::fromPercentEncoding(part.mid(12)));
        if (c.outputStart >= 0)
            break;
        if (exact.isEmpty() && c.inputStart.line >= 0)
            exact = textRange(c.inputStart, Pos{line, cur.col});
        c.text = exact.simplified();
        c.outputStart = line;
        c.startedMs = QDateTime::currentMSecsSinceEpoch();
        noteCommand(c, exact);
        emit commandStarted(c.text);
        break;
    }
    case 'D': { // finished, with its exit status
        if (m_commands.empty())
            break;
        Command &c = m_commands.back();
        if (c.outputStart < 0 || c.exitCode != INT_MIN)
            break; // nothing ran (an empty line), or already reported
        c.outputEnd = Pos{line, cur.col};
        bool ok = false;
        const int code = data.mid(2).split(';').value(0).trimmed().toInt(&ok);
        c.exitCode = ok ? code : 0;
        if (!m_history.empty() && m_history.back().id == c.id) {
            m_history.back().endedMs = QDateTime::currentMSecsSinceEpoch();
            m_history.back().exitCode = c.exitCode;
            emit historyChanged();
        }
        emit commandFinished(c.text, c.exitCode, (QDateTime::currentMSecsSinceEpoch() - c.startedMs) / 1000.0);
        break;
    }
    default:
        return;
    }
    Q_UNUSED(had);
    emit commandsChanged();
    updateMarkers();
}

bool TerminalView::outputRange(int index, Pos &start, Pos &end) const
{
    if (index < 0 || index >= int(m_commands.size()))
        return false;
    const Command &c = m_commands[size_t(index)];
    if (c.outputStart < 0)
        return false;
    start = Pos{qMax(c.outputStart, m_dropped), 0};
    if (c.outputEnd.line >= 0) {
        // Up to where the next prompt began; a cursor at the start of a line means the
        // output ended with the line before
        end = c.outputEnd.col == 0 ? Pos{c.outputEnd.line - 1, m_cols} : c.outputEnd;
        // ...and stop where its text stops, not at the right edge
        if (end.col == m_cols) {
            std::vector<int> cols;
            const QString text = lineText(toVirt(end.line), &cols);
            int last = int(text.size()) - 1;
            while (last >= 0 && text[last].isSpace())
                --last;
            end.col = last >= 0 ? cols[size_t(last)] + 1 : 0;
        }
    } else {
        VTermPos cur;
        vterm_state_get_cursorpos(m_state, &cur);
        end = Pos{toAbs(int(m_sb.size()) + cur.row), cur.col}; // still running: up to now
    }
    return start < end;
}

QString TerminalView::commandText(int index) const
{
    return index >= 0 && index < int(m_commands.size()) ? m_commands[size_t(index)].text : QString();
}

QString TerminalView::outputOf(int id) const { return commandOutput(commandIndex(id)); }

QString TerminalView::allText() const
{
    QString t = textRange(Pos{toAbs(0), 0}, Pos{toAbs(totalLines() - 1), m_cols});
    while (t.endsWith(QLatin1Char('\n')))
        t.chop(1);
    return t;
}

QString TerminalView::runningCommand()
{
    if (!liveBusy())
        return QString();
    if (!m_commands.empty() && m_commands.back().outputStart >= 0 && m_commands.back().exitCode == INT_MIN
        && !m_commands.back().text.isEmpty())
        return m_commands.back().text;
    // Without shell integration: the program in front and its arguments
    QFile file(QStringLiteral("/proc/%1/cmdline").arg(m_pty->foregroundProcessGroup()));
    if (!file.open(QIODevice::ReadOnly))
        return QString();
    QStringList words;
    QByteArray line = file.readAll();
    if (line.endsWith('\0'))
        line.chop(1);
    QList<QByteArray> parts = line.split('\0');
    // Programs in the Nix store by name: the place they're in goes away with the next update.
    // Scripts there have their interpreter in front, which isn't what was typed.
    static const QByteArray store = "/nix/store/";
    if (parts.size() > 1 && parts[0].startsWith(store) && parts[1].startsWith(store) && parts[1].contains("/bin/"))
        parts.removeFirst();
    if (parts[0].startsWith(store))
        parts[0] = unwrappedName(QFileInfo(QString::fromLocal8Bit(parts[0])).fileName()).toLocal8Bit();
    for (const QByteArray &word : parts)
        words << shellQuoted(QString::fromLocal8Bit(word));
    return words.join(QLatin1Char(' '));
}

QString TerminalView::commandOutput(int index) const
{
    Pos s, e;
    if (!outputRange(index, s, e))
        return QString();
    QString t = textRange(s, e);
    while (t.endsWith(QLatin1Char('\n')))
        t.chop(1);
    return t;
}

bool TerminalView::selectCommandOutput(int index)
{
    Pos s, e;
    if (!outputRange(index, s, e))
        return false;
    m_selMode = SelChars;
    m_anchorStart = m_anchorEnd = s;
    updateSelection(e);
    copyTo(QClipboard::Selection);
    // Show where it starts, if that's above the view
    const int virt = toVirt(s.line);
    if (virt < topVirtual())
        scrollTo(qreal(m_sb.size()) - virt, true);
    return true;
}

int TerminalView::lastFinishedCommand() const
{
    for (int i = int(m_commands.size()) - 1; i >= 0; --i)
        if (m_commands[size_t(i)].outputStart >= 0)
            return i;
    return -1;
}

int TerminalView::commandAt(qreal y) const
{
    const qint64 abs = toAbs(int(std::floor(topVirtual() + y / m_cellH)));
    for (int i = int(m_commands.size()) - 1; i >= 0; --i) {
        const Command &c = m_commands[size_t(i)];
        if (c.promptLine > abs)
            continue;
        const qint64 endLine = c.outputEnd.line >= 0 ? c.outputEnd.line : LLONG_MAX;
        return abs <= endLine ? i : -1;
    }
    return -1;
}

void TerminalView::jumpToPrompt(int direction)
{
    if (m_commands.empty())
        return;
    const qreal top = std::floor(m_sb.size() - m_scrollTarget); // where we're heading, so repeats keep going
    int target = -1;
    if (direction < 0) {
        for (int i = int(m_commands.size()) - 1; i >= 0; --i)
            if (toVirt(m_commands[size_t(i)].promptLine) < top) { target = i; break; }
    } else {
        for (int i = 0; i < int(m_commands.size()); ++i)
            if (toVirt(m_commands[size_t(i)].promptLine) > top) { target = i; break; }
    }
    if (target < 0) {
        if (direction > 0)
            scrollTo(0, true); // past the last prompt: back to live
        return;
    }
    // That prompt at the top of the view
    scrollTo(qreal(m_sb.size()) - toVirt(m_commands[size_t(target)].promptLine), true);
}

static QString statusName(bool running, int exitCode)
{
    return running ? QStringLiteral("running")
         : exitCode == INT_MIN ? QStringLiteral("unknown")
         : exitCode == 0 ? QStringLiteral("ok") : QStringLiteral("failed");
}

void TerminalView::updateMarkers()
{
    QVariantList list;
    const qreal top = topVirtual();
    for (int i = 0; i < int(m_commands.size()); ++i) {
        const Command &c = m_commands[size_t(i)];
        if (c.outputStart < 0)
            continue; // only prompts where something ran
        const qreal y = (toVirt(c.promptLine) - top) * m_cellH;
        if (y < -m_cellH || y > height())
            continue;
        const bool running = c.outputEnd.line < 0 && i == int(m_commands.size()) - 1;
        QVariantMap m;
        m.insert(QStringLiteral("y"), y);
        m.insert(QStringLiteral("index"), i);
        m.insert(QStringLiteral("status"), statusName(running, c.exitCode));
        m.insert(QStringLiteral("exitCode"), c.exitCode == INT_MIN ? 0 : c.exitCode);
        list << m;
    }
    if (list != m_markers) {
        m_markers = list;
        emit markersChanged();
    }
    updateSticky();
}

// ---------------------------------------------------------------- command history

void TerminalView::updateSticky()
{
    QVariantMap sticky;
    const qreal top = topVirtual();
    if (m_scrollPos > 0.5 && !m_altScreen) {
        for (int i = int(m_commands.size()) - 1; i >= 0; --i) {
            const Command &c = m_commands[size_t(i)];
            if (toVirt(c.promptLine) > top)
                continue;
            // The last line of the command itself (prompts and commands can take several)
            const qint64 typed = qMax(c.promptLine, c.outputStart - 1);
            if (c.outputStart < 0 || c.text.isEmpty() || toVirt(typed) + 0.5 > top
                || (c.outputEnd.line >= 0 && toVirt(c.outputEnd.line) - 1 < top))
                break;
            const bool running = c.outputEnd.line < 0 && i == int(m_commands.size()) - 1;
            sticky.insert(QStringLiteral("id"), c.id);
            sticky.insert(QStringLiteral("text"), c.text);
            sticky.insert(QStringLiteral("status"), statusName(running, c.exitCode));
            sticky.insert(QStringLiteral("exitCode"), c.exitCode == INT_MIN ? 0 : c.exitCode);
            break;
        }
    }
    if (sticky != m_sticky) {
        m_sticky = sticky;
        emit stickyCommandChanged();
    }
}

int TerminalView::commandIndex(qint64 id) const
{
    for (int i = int(m_commands.size()) - 1; i >= 0; --i)
        if (m_commands[size_t(i)].id == id)
            return i;
    return -1;
}

void TerminalView::noteCommand(const Command &c, const QString &exact)
{
    // A space in front keeps a command out of the shell's history, and out of this one
    if (c.text.isEmpty() || exact.startsWith(QLatin1Char(' ')))
        return;
    HistoryEntry h;
    h.id = c.id;
    h.text = exact.trimmed();
    h.directory = liveDirectory();
    h.startedMs = c.startedMs;
    m_history.push_back(h);
    while (m_history.size() > 500)
        m_history.pop_front();
    emit historyChanged();
}

QVariantList TerminalView::commandHistory() const
{
    QVariantList list;
    for (auto it = m_history.rbegin(); it != m_history.rend(); ++it) {
        const int index = commandIndex(it->id);
        QVariantMap m;
        m.insert(QStringLiteral("id"), it->id);
        m.insert(QStringLiteral("text"), it->text);
        m.insert(QStringLiteral("directory"), it->directory);
        m.insert(QStringLiteral("started"), double(it->startedMs));
        m.insert(QStringLiteral("seconds"), it->endedMs < 0 ? -1.0 : double(it->endedMs - it->startedMs) / 1000.0);
        m.insert(QStringLiteral("status"), statusName(it->endedMs < 0, it->exitCode));
        m.insert(QStringLiteral("exitCode"), it->exitCode == INT_MIN ? 0 : it->exitCode);
        m.insert(QStringLiteral("reachable"), index >= 0);
        list << m;
    }
    return list;
}

bool TerminalView::jumpToCommand(qint64 id)
{
    const int index = commandIndex(id);
    if (index < 0)
        return false;
    scrollTo(qreal(m_sb.size()) - toVirt(m_commands[size_t(index)].promptLine), true);
    return true;
}

bool TerminalView::copyOutputOf(qint64 id)
{
    const QString text = commandOutput(commandIndex(id));
    if (text.isEmpty())
        return false;
    copyText(text);
    return true;
}

QString TerminalView::enterCommand(const QString &text, bool run)
{
    if (!m_pty || m_altScreen || liveBusy())
        return QStringLiteral("Something is running in this pane");
    if (!m_commands.empty()) {
        const Command &c = m_commands.back();
        if (c.outputStart >= 0)
            return QStringLiteral("Something is running in this pane");
        if (c.inputStart.line >= 0 && cursorPos() != c.inputStart)
            return QStringLiteral("There's already something typed at the prompt");
    }
    QString clean;
    for (const QChar ch : text)
        if (ch == QLatin1Char('\n') || ch == QLatin1Char('\t') || ch >= QLatin1Char(' '))
            clean += ch == QLatin1Char('\n') ? QLatin1Char('\r') : ch;
    // Pasted in brackets a line break is only text; without them it runs what's before it
    QByteArray start, end;
    pasteBrackets(start, end);
    if (start.isEmpty() && !run && clean.contains(QLatin1Char('\r')))
        return QStringLiteral("This shell can't take several lines without running them");
    snapToBottom();
    clearSelection();
    QByteArray bytes = start + clean.toUtf8() + end;
    if (run)
        bytes += '\r';
    m_pty->write(bytes.constData(), size_t(bytes.size()));
    return QString();
}

// ---------------------------------------------------------------- search

void TerminalView::findMatches()
{
    m_matches.clear();
    m_searchStale = false;
    m_searchCut = false;
    m_searchValid = true;
    if (m_searchText.isEmpty())
        return;
    const Qt::CaseSensitivity cs = m_searchCase ? Qt::CaseSensitive : Qt::CaseInsensitive;
    QRegularExpression re;
    if (m_searchRegex) {
        re = QRegularExpression(m_searchText, (m_searchCase ? QRegularExpression::NoPatternOption
                                                            : QRegularExpression::CaseInsensitiveOption)
                                                  | QRegularExpression::UseUnicodePropertiesOption);
        m_searchValid = re.isValid();
        if (!m_searchValid)
            return;
    }
    QElapsedTimer took;
    took.start();
    const int total = totalLines();
    std::vector<int> cols;     // the column of each character of text
    std::vector<int> rowStart; // where each row begins in text
    for (int v = 0; v < total;) {
        // A line as it was printed, however many rows it wraps over
        cols.clear();
        rowStart.clear();
        QString text;
        int end = v;
        do {
            rowStart.push_back(int(text.size()));
            text += lineText(end, &cols);
            ++end;
        } while (end < total && lineContinues(end));
        while (text.endsWith(QLatin1Char(' ')))
            text.chop(1); // the empty rest of the row

        auto add = [&](qsizetype from, qsizetype to) {
            auto place = [&](qsizetype i) {
                const int row = int(std::upper_bound(rowStart.begin(), rowStart.end(), int(i)) - rowStart.begin()) - 1;
                return Pos{toAbs(v + row), cols[size_t(i)]};
            };
            Match m{place(from), place(to - 1)};
            ++m.end.col;
            m_matches.push_back(m);
        };
        if (m_searchRegex) {
            for (auto it = re.globalMatch(text); it.hasNext();) {
                const auto m = it.next();
                if (m.capturedLength() > 0)
                    add(m.capturedStart(), m.capturedEnd());
            }
        } else {
            for (qsizetype from = 0; (from = text.indexOf(m_searchText, from, cs)) >= 0; from += m_searchText.size())
                add(from, from + m_searchText.size());
        }
        v = end;
        // Some patterns take forever; don't hang on them
        if (took.elapsed() > 700) {
            m_searchCut = v < total;
            break;
        }
    }
}

void TerminalView::search(const QString &text, bool caseSensitive, bool regex)
{
    m_searchText = text;
    m_searchCase = caseSensitive;
    m_searchRegex = regex;
    findMatches();
    m_current = -1;
    if (!m_matches.empty()) {
        // Start from the newest match at or above the bottom of what's on screen
        const qint64 bottom = toAbs(int(std::floor(topVirtual())) + m_rows - 1);
        m_current = int(m_matches.size()) - 1;
        while (m_current > 0 && m_matches[size_t(m_current)].start.line > bottom)
            --m_current;
        revealMatch();
    }
    searchDone();
}

// The screen changed since the search
void TerminalView::searchOutdated()
{
    if (m_searchText.isEmpty())
        return;
    m_searchStale = true;
    if (!m_searchTimer.isActive())
        m_searchTimer.start();
}

// Find again, staying at the current match (or the last one before where it was)
void TerminalView::refreshSearch()
{
    if (!m_searchStale || m_searchText.isEmpty())
        return;
    const Pos old = m_current >= 0 && m_current < int(m_matches.size()) ? m_matches[size_t(m_current)].start
                                                                        : Pos{toAbs(totalLines()), 0};
    findMatches();
    const auto after = std::upper_bound(m_matches.begin(), m_matches.end(), old,
                                        [](const Pos &p, const Match &m) { return p < m.start; });
    m_current = m_matches.empty() ? -1 : qMax(0, int(after - m_matches.begin()) - 1);
    searchDone();
}

void TerminalView::searchDone()
{
    // Marks for the scrollbar: no more than can be told apart, however many matches there are
    m_searchMarks.clear();
    constexpr int kSlots = 240;
    const qreal total = qMax(1, totalLines());
    int last = -1;
    for (const Match &m : m_matches) {
        const int slot = int(toVirt(m.start.line) / total * kSlots);
        if (slot != last)
            m_searchMarks.append(qreal(slot) / kSlots);
        last = slot;
    }
    requestPaint();
    emit searchChanged();
}

qreal TerminalView::searchMark() const
{
    return m_current < 0 ? -1 : toVirt(m_matches[size_t(m_current)].start.line) / qreal(qMax(1, totalLines()));
}

void TerminalView::searchStep(int direction)
{
    if (m_searchText.isEmpty())
        return;
    refreshSearch(); // if there's new output
    if (m_matches.empty()) {
        m_current = -1;
    } else {
        const int n = int(m_matches.size());
        m_current = ((direction > 0 ? m_current - 1 : m_current + 1) % n + n) % n;
        revealMatch();
    }
    requestPaint();
    emit searchChanged();
}

void TerminalView::revealMatch()
{
    if (m_current < 0)
        return;
    const int virt = toVirt(m_matches[size_t(m_current)].start.line);
    const qreal top = topVirtual();
    if (virt >= top && virt <= top + m_rows - 1)
        return;
    // Bring it to the middle of the view
    const qreal newTop = virt - m_rows / 2.0;
    scrollTo(qreal(m_sb.size()) - qRound(newTop), true);
}

void TerminalView::clearSearch()
{
    m_searchText.clear();
    m_searchTimer.stop();
    m_matches.clear();
    m_searchMarks.clear();
    m_current = -1;
    requestPaint();
    emit searchChanged();
}

// ---------------------------------------------------------------- selection

TerminalView::Pos TerminalView::posAt(const QPointF &p, bool roundToBoundary) const
{
    Pos pos;
    const int virt = qBound(0, int(std::floor(topVirtual() + p.y() / m_cellH)), totalLines() - 1);
    pos.line = toAbs(virt);
    const qreal x = p.x() / m_cellW;
    pos.col = qBound(0, int(roundToBoundary ? std::floor(x + 0.5) : std::floor(x)),
                     roundToBoundary ? m_cols : m_cols - 1);
    return pos;
}

void TerminalView::wordBounds(qint64 absLine, int col, Pos &start, Pos &end) const
{
    const int virt = toVirt(absLine);
    VTermScreenCell c;
    auto charAt = [&](int x) {
        readCell(virt, x, c);
        return c.chars[0];
    };
    auto sameKind = [&](uint32_t a, uint32_t b) {
        if (isWordChar(a)) return isWordChar(b);
        if (a == 0 || a == ' ') return b == 0 || b == ' ';
        return a == b;
    };
    col = qBound(0, col, m_cols - 1);
    if (charAt(col) == kWideFiller && col > 0)
        --col;
    const uint32_t kind = charAt(col);
    int s = col, e = col + 1;
    while (s > 0) {
        uint32_t ch = charAt(s - 1);
        if (ch == kWideFiller && s > 1) { --s; continue; }
        if (!sameKind(kind, ch)) break;
        --s;
    }
    while (e < m_cols) {
        uint32_t ch = charAt(e);
        if (ch != kWideFiller && !sameKind(kind, ch)) break;
        ++e;
    }
    // Paths and URLs often end in punctuation that belongs to the sentence.
    if (isWordChar(kind))
        while (e - 1 > s && std::strchr(".:,?", int(charAt(e - 1)) & 0xff) && charAt(e - 1) < 0x80)
            --e;
    start = Pos{absLine, s};
    end = Pos{absLine, e};
}

void TerminalView::updateSelection(const Pos &head)
{
    Pos s, e;
    switch (m_selMode) {
    case SelChars:
        s = qMin(m_anchorStart, head);
        e = qMax(m_anchorStart, head);
        break;
    case SelWords: {
        Pos hs, he;
        wordBounds(head.line, head.col, hs, he);
        s = qMin(m_anchorStart, hs);
        e = qMax(m_anchorEnd, he);
        break;
    }
    case SelLines:
        s = Pos{qMin(m_anchorStart.line, head.line), 0};
        e = Pos{qMax(m_anchorStart.line, head.line), m_cols};
        break;
    }
    if (s == m_selStart && e == m_selEnd && m_selActive)
        return;
    const bool had = hasSelection();
    m_selActive = true;
    m_selStart = s;
    m_selEnd = e;
    requestPaint();
    if (had != hasSelection())
        emit selectionChanged();
}

bool TerminalView::isSelected(qint64 abs, int col) const
{
    if (!m_selActive)
        return false;
    const Pos p{abs, col};
    return m_selStart <= p && p < m_selEnd;
}

void TerminalView::clearSelection()
{
    if (!m_selActive)
        return;
    const bool had = hasSelection();
    m_selActive = false;
    m_selecting = false;
    m_selStart = m_selEnd = Pos();
    requestPaint();
    if (had)
        emit selectionChanged();
}

void TerminalView::selectAll()
{
    m_selMode = SelChars;
    m_anchorStart = Pos{toAbs(0), 0};
    m_anchorEnd = m_anchorStart;
    // Up to the last line that has anything on it
    int last = totalLines() - 1;
    while (last > 0 && lineText(last).trimmed().isEmpty())
        --last;
    updateSelection(Pos{toAbs(last), m_cols});
}

QString TerminalView::selectedText() const
{
    return hasSelection() ? textRange(m_selStart, m_selEnd) : QString();
}

QString TerminalView::textRange(const Pos &start, const Pos &end) const
{
    QString out;
    const int first = qMax(0, toVirt(start.line));
    const int last = qMin(totalLines() - 1, toVirt(end.line));
    for (int v = first; v <= last; ++v) {
        std::vector<int> cols;
        const QString text = lineText(v, &cols);
        const int c0 = toAbs(v) == start.line ? start.col : 0;
        const int c1 = toAbs(v) == end.line ? end.col : m_cols;
        QString part;
        for (int i = 0; i < int(text.size()); ++i)
            if (cols[size_t(i)] >= c0 && cols[size_t(i)] < c1)
                part += text[i];
        const bool joinNext = v < last && lineContinues(v + 1);
        if (!joinNext)
            while (part.endsWith(QLatin1Char(' ')))
                part.chop(1);
        out += part;
        if (v < last && !joinNext)
            out += QLatin1Char('\n');
    }
    return out;
}

void TerminalView::copyTo(int mode)
{
    const QString text = selectedText();
    if (!text.isEmpty())
        QGuiApplication::clipboard()->setText(text, QClipboard::Mode(mode));
}

void TerminalView::copy() { copyTo(QClipboard::Clipboard); }

void TerminalView::copyText(const QString &text)
{
    QGuiApplication::clipboard()->setText(text, QClipboard::Clipboard);
}

// ---------------------------------------------------------------- links

void TerminalView::updateLink(const QPointF &p, bool ctrl)
{
    Link link;
    if (p.x() >= 0 && p.y() >= 0 && p.x() < width() && p.y() < height()) {
        const Pos at = posAt(p, false);
        // A link a program printed (OSC 8), if its text is still there
        for (int i = int(m_hyperlinks.size()) - 1; i >= 0; --i) {
            const Hyperlink &h = m_hyperlinks[size_t(i)];
            if (at < h.start || !(at < h.end))
                continue;
            if (textRange(h.start, h.end) != h.text) {
                m_hyperlinks.erase(m_hyperlinks.begin() + i); // drawn over since
                continue;
            }
            link.url = h.url;
            link.start = h.start;
            link.end = h.end;
            break;
        }
    }
    if (link.url.isEmpty() && p.x() >= 0 && p.y() >= 0 && p.x() < width() && p.y() < height()) {
        const Pos at = posAt(p, false);
        const int virt = toVirt(at.line);
        // The whole logical line, following wraps both ways
        int first = virt, last = virt;
        while (first > 0 && virt - first < 8 && lineContinues(first))
            --first;
        while (last + 1 < totalLines() && last - virt < 8 && lineContinues(last + 1))
            ++last;
        QString text;
        std::vector<std::pair<int, int>> where; // (virt, col) for each character
        for (int v = first; v <= last; ++v) {
            std::vector<int> cols;
            text += lineText(v, &cols);
            for (int c : cols)
                where.emplace_back(v, c);
        }
        int hovered = -1;
        for (int i = 0; i < int(where.size()); ++i)
            if (where[size_t(i)].first == virt && where[size_t(i)].second == at.col) {
                hovered = i;
                break;
            }
        static const QRegularExpression re(
            QStringLiteral(R"((?:https?|ftp|file)://[^\s<>"'`]+|www\.[a-zA-Z0-9-]+\.[^\s<>"'`]+)"));
        auto it = re.globalMatch(text);
        while (hovered >= 0 && it.hasNext()) {
            const auto m = it.next();
            int s = int(m.capturedStart()), e = int(m.capturedEnd());
            // Trailing punctuation and unmatched closing brackets belong to the sentence
            while (e > s) {
                const QChar ch = text[e - 1];
                const QString url = text.mid(s, e - s);
                if (QStringLiteral(".,;:!?'\"").contains(ch)) { --e; continue; }
                if ((ch == QLatin1Char(')') && url.count(QLatin1Char('(')) < url.count(QLatin1Char(')')))
                    || (ch == QLatin1Char(']') && url.count(QLatin1Char('[')) < url.count(QLatin1Char(']')))) {
                    --e;
                    continue;
                }
                break;
            }
            if (hovered < s || hovered >= e)
                continue;
            link.url = text.mid(s, e - s);
            link.start = Pos{toAbs(where[size_t(s)].first), where[size_t(s)].second};
            link.end = Pos{toAbs(where[size_t(e - 1)].first), where[size_t(e - 1)].second + 1};
            break;
        }
        // A file: always when it names a line, otherwise only while Ctrl is held, as nearly
        // everything ls prints is one
        if (link.url.isEmpty() && hovered >= 0 && !text[hovered].isSpace()) {
            for (auto paths = pathPattern().globalMatch(text); paths.hasNext();) {
                const auto m = paths.next();
                const int s = int(m.capturedStart()), e = int(m.capturedEnd());
                if (hovered < s || hovered >= e)
                    continue;
                if (!ctrl && opener::parse(m.captured()).line == 0)
                    break;
                link.url = resolvePath(m.captured());
                link.start = Pos{toAbs(where[size_t(s)].first), where[size_t(s)].second};
                link.end = Pos{toAbs(where[size_t(e - 1)].first), where[size_t(e - 1)].second + 1};
                break;
            }
        }
    }
    if (link.url == m_link.url && link.start == m_link.start)
        return;
    m_link = link;
    setCursor(link.url.isEmpty() ? Qt::IBeamCursor : Qt::PointingHandCursor);
    requestPaint();
    emit hoveredLinkChanged();
}

// ---------------------------------------------------------------- input

VTermModifier TerminalView::modifiers(Qt::KeyboardModifiers mods) const
{
    int m = VTERM_MOD_NONE;
    if (mods & Qt::ShiftModifier) m |= VTERM_MOD_SHIFT;
    if (mods & Qt::AltModifier) m |= VTERM_MOD_ALT;
    if (mods & Qt::ControlModifier) m |= VTERM_MOD_CTRL;
    return VTermModifier(m);
}

// Esc belongs to the terminal only when the shell sits at an empty prompt: no program
// running (btop, vim, less, a full-screen or mouse-using app), and with shell integration,
// nothing typed yet, so fish can still use Esc to close its completion list
bool TerminalView::escapeIsFree()
{
    if (m_altScreen || mouseReporting() || liveBusy())
        return false;
    if (!m_commands.empty()) {
        const Command &c = m_commands.back();
        if (c.inputStart.line >= 0 && c.outputStart < 0)
            return cursorPos() == c.inputStart;
    }
    return true;
}

// False if it doesn't apply right now, and the key should go to the program instead
bool TerminalView::runShortcut(const QString &id)
{
    auto is = [&id](const char *name) { return id == QLatin1String(name); };
    if (is("hints")) startHints();
    else if (is("paste")) paste();
    else if (is("copy")) copy();
    else if (is("selectAll")) selectAll();
    else if (is("zoomIn")) zoom(1);
    else if (is("zoomOut")) zoom(-1);
    else if (is("zoomReset")) resetZoom();
    else if (m_altScreen) return false; // full-screen programs have no scrollback
    else if (is("pageUp")) scrollBy(m_rows - 1);
    else if (is("pageDown")) scrollBy(-(m_rows - 1));
    // With shell integration these jump between prompts, otherwise they scroll a line
    else if (is("previousPrompt")) hasShellIntegration() ? jumpToPrompt(-1) : scrollBy(1);
    else if (is("nextPrompt")) hasShellIntegration() ? jumpToPrompt(1) : scrollBy(-1);
    else if (is("selectOutput")) selectCommandOutput(lastFinishedCommand());
    else if (is("scrollTop")) scrollTo(m_sb.size(), true);
    else if (is("scrollBottom")) scrollTo(0, true);
    else if (is("clearScrollback")) clearScrollback();
    else return false;
    return true;
}

void TerminalView::keyPressEvent(QKeyEvent *e)
{
    const Qt::KeyboardModifiers mods = e->modifiers() & ~Qt::KeypadModifier;
    const int key = e->key();
    VTermModifier vm = modifiers(mods);
    const bool ctrl = mods & Qt::ControlModifier;
    const bool alt = mods & Qt::AltModifier;
    const bool shift = mods & Qt::ShiftModifier;

    auto handled = [e] { e->accept(); };

    // Hint mode takes every key: letters pick, Shift+letters copy, Esc leaves
    if (m_hintMode) {
        if (key == Qt::Key_Escape) {
            cancelHints();
        } else if (key == Qt::Key_Backspace) {
            m_hintTyped.chop(1);
            requestPaint();
        } else if (key >= Qt::Key_A && key <= Qt::Key_Z && !ctrl && !alt) {
            m_hintTyped += QChar(char16_t('a' + (key - Qt::Key_A)));
            int match = -1, candidates = 0;
            for (int i = 0; i < int(m_hints.size()); ++i) {
                if (m_hints[size_t(i)].label == m_hintTyped)
                    match = i;
                if (m_hints[size_t(i)].label.startsWith(m_hintTyped))
                    ++candidates;
            }
            if (match >= 0)
                useHint(match, shift);
            else if (candidates == 0)
                m_hintTyped.chop(1); // no such label: ignore the key
            requestPaint();
        }
        return handled();
    }

    // The quick terminal hides on Esc, when nothing in it wants the key
    if (m_escapeHides && key == Qt::Key_Escape && !ctrl && !alt && !shift && escapeIsFree()) {
        emit escapeHideRequested();
        return handled();
    }

    // Terminaali's own shortcuts (the rest belong to the window and never get here)
    if (const Shortcuts *all = Shortcuts::instance()) {
        const QString action = all->match(e, Shortcuts::Terminal);
        if (!action.isEmpty() && runShortcut(action))
            return handled();
    }

    // A program asked for the kitty keyboard protocol
    if (keyFlags() & (keys::Disambiguate | keys::ReportEvents | keys::ReportAll)) {
        if (sendKittyKey(e, false))
            return handled();
        QQuickPaintedItem::keyPressEvent(e);
        return;
    }

    // A lone modifier press does nothing (and mustn't jump back to the bottom).
    if (key == Qt::Key_Shift || key == Qt::Key_Control || key == Qt::Key_Alt || key == Qt::Key_Meta
        || key == Qt::Key_Super_L || key == Qt::Key_Super_R || key == Qt::Key_AltGr
        || key == Qt::Key_CapsLock || key == Qt::Key_NumLock) {
        if (key == Qt::Key_Control)
            m_ctrlHeld = true;
        if (key == Qt::Key_Control && m_hovered)
            updateLink(m_lastMouse, true); // file names become links while it's held
        QQuickPaintedItem::keyPressEvent(e);
        return;
    }

    auto raw = [this, alt](const char *s, size_t n) {
        if (alt)
            m_pty->write("\x1b", 1);
        m_pty->write(s, n);
    };

    VTermKey vk = VTERM_KEY_NONE;
    switch (key) {
    case Qt::Key_Return:
    case Qt::Key_Enter: vk = VTERM_KEY_ENTER; break;
    case Qt::Key_Tab: vk = VTERM_KEY_TAB; break;
    case Qt::Key_Backtab: vk = VTERM_KEY_TAB; vm = VTermModifier(vm | VTERM_MOD_SHIFT); break;
    case Qt::Key_Backspace:
        vk = VTERM_KEY_BACKSPACE;
        vm = VTermModifier(vm & ~VTERM_MOD_SHIFT);
        break;
    case Qt::Key_Escape: vk = VTERM_KEY_ESCAPE; break;
    case Qt::Key_Up: vk = VTERM_KEY_UP; break;
    case Qt::Key_Down: vk = VTERM_KEY_DOWN; break;
    case Qt::Key_Left: vk = VTERM_KEY_LEFT; break;
    case Qt::Key_Right: vk = VTERM_KEY_RIGHT; break;
    case Qt::Key_Insert: vk = VTERM_KEY_INS; break;
    case Qt::Key_Delete: vk = VTERM_KEY_DEL; break;
    case Qt::Key_Home: vk = VTERM_KEY_HOME; break;
    case Qt::Key_End: vk = VTERM_KEY_END; break;
    case Qt::Key_PageUp: vk = VTERM_KEY_PAGEUP; break;
    case Qt::Key_PageDown: vk = VTERM_KEY_PAGEDOWN; break;
    default:
        if (key >= Qt::Key_F1 && key <= Qt::Key_F12)
            vk = VTermKey(VTERM_KEY_FUNCTION(key - Qt::Key_F1 + 1));
        break;
    }

    if (e->text().isEmpty() && vk == VTERM_KEY_NONE && !ctrl) {
        QQuickPaintedItem::keyPressEvent(e);
        return;
    }

    // Typing: back to the bottom, and the old selection goes away
    snapToBottom();
    clearSelection();

    // libvterm sends new-style codes for Ctrl+I, Shift+Enter and such unasked; programs that
    // want those ask for the kitty protocol, and the rest expect the plain old bytes
    if (key == Qt::Key_Backspace && ctrl) {
        raw("\x08", 1); // delete a word in most shells
    } else if (vk == VTERM_KEY_ENTER || vk == VTERM_KEY_ESCAPE || (vk == VTERM_KEY_TAB && !(vm & VTERM_MOD_SHIFT))) {
        if (alt)
            m_pty->write("\x1b", 1);
        vterm_keyboard_key(m_vt, vk, VTERM_MOD_NONE);
    } else if (vk == VTERM_KEY_TAB) {
        raw("\x1b[Z", 3);
    } else if (vk != VTERM_KEY_NONE) {
        vterm_keyboard_key(m_vt, vk, vm);
    } else if (ctrl && key >= Qt::Key_A && key <= Qt::Key_Z) {
        const char c = char(key - Qt::Key_A + 1);
        raw(&c, 1);
    } else if (ctrl && key == Qt::Key_BracketLeft) {
        raw("\x1b", 1);
    } else if (ctrl && (key == Qt::Key_Slash || key == Qt::Key_Underscore)) {
        raw("\x1f", 1); // undo in readline, nano, emacs
    } else if (ctrl && (key == Qt::Key_Space || key == Qt::Key_2 || key == Qt::Key_At)) {
        raw("\0", 1);
    } else {
        const QString text = e->text();
        if (text.isEmpty()) {
            QQuickPaintedItem::keyPressEvent(e);
            return;
        }
        const VTermModifier textMods = VTermModifier(vm & VTERM_MOD_ALT);
        for (const uint ch : text.toUcs4()) {
            if (ch < 0x20 || ch == 0x7f) {
                const char c = char(ch);
                raw(&c, 1);
            } else {
                vterm_keyboard_unichar(m_vt, ch, textMods);
            }
        }
    }
    e->accept();
    restartBlink();
}

bool TerminalView::event(QEvent *e)
{
    // Keep Tab and Shift+Tab for the shell instead of moving focus.
    if (e->type() == QEvent::ShortcutOverride) {
        auto *ke = static_cast<QKeyEvent *>(e);
        if ((ke->key() == Qt::Key_Tab || ke->key() == Qt::Key_Backtab)
            && !(ke->modifiers() & Qt::ControlModifier)) {
            e->accept();
            return true;
        }
    }
    if (e->type() == QEvent::KeyPress) {
        auto *ke = static_cast<QKeyEvent *>(e);
        if ((ke->key() == Qt::Key_Tab || ke->key() == Qt::Key_Backtab)
            && !(ke->modifiers() & Qt::ControlModifier)) {
            keyPressEvent(ke);
            return true;
        }
    }
    return QQuickPaintedItem::event(e);
}

void TerminalView::focusInEvent(QFocusEvent *event)
{
    QQuickPaintedItem::focusInEvent(event);
    vterm_state_focus_in(m_state);
    restartBlink();
    requestPaint();
}

void TerminalView::focusOutEvent(QFocusEvent *event)
{
    m_keysDown.clear();
    QQuickPaintedItem::focusOutEvent(event);
    vterm_state_focus_out(m_state);
    m_blinkTimer.stop();
    m_blinkOn = true;
    requestPaint();
}

VTermPos TerminalView::cellAt(const QPointF &p) const
{
    VTermPos pos;
    pos.row = qBound(0, int(p.y() / m_cellH), m_rows - 1);
    pos.col = qBound(0, int(p.x() / m_cellW), m_cols - 1);
    return pos;
}

static int vtermButton(Qt::MouseButton b)
{
    switch (b) {
    case Qt::LeftButton: return 1;
    case Qt::MiddleButton: return 2;
    case Qt::RightButton: return 3;
    default: return 0;
    }
}

void TerminalView::mousePressEvent(QMouseEvent *e)
{
    forceActiveFocus(Qt::MouseFocusReason);
    cancelHints();
    const QPointF p = e->position();
    m_lastMouse = p;

    // Ctrl+Shift+drag moves the whole pane
    if (e->button() == Qt::LeftButton
        && (e->modifiers() & (Qt::ControlModifier | Qt::ShiftModifier)) == (Qt::ControlModifier | Qt::ShiftModifier)) {
        m_paneDragPress = true;
        m_paneDragging = false;
        m_pressPos = p;
        setCursor(Qt::ClosedHandCursor);
        e->accept();
        return;
    }

    // Ctrl+click opens the link under the mouse
    if (e->button() == Qt::LeftButton && (e->modifiers() & Qt::ControlModifier)) {
        updateLink(p, true);
        if (!m_link.url.isEmpty()) {
            openLink(m_link.url);
            e->accept();
            return;
        }
    }

    // Programs that use the mouse get the clicks; hold Shift to select instead.
    if (mouseReporting() && !(e->modifiers() & Qt::ShiftModifier)) {
        const VTermPos pos = cellAt(p);
        const VTermModifier vm = modifiers(e->modifiers());
        vterm_mouse_move(m_vt, pos.row, pos.col, vm);
        if (const int b = vtermButton(e->button())) {
            vterm_mouse_button(m_vt, b, true, vm);
            m_mouseButtons |= 1 << b;
        }
        e->accept();
        return;
    }

    if (e->button() == Qt::MiddleButton) {
        pasteSelection();
        e->accept();
        return;
    }
    if (e->button() == Qt::RightButton) {
        emit contextMenuRequested(p.x(), p.y());
        e->accept();
        return;
    }
    if (e->button() != Qt::LeftButton) {
        e->ignore();
        return;
    }

    // Count clicks: 1 = characters, 2 = words, 3 = lines
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const bool repeat = now - m_lastClickTime < 400 && QLineF(p, m_pressPos).length() < 6;
    m_clickCount = repeat ? (m_clickCount % 3) + 1 : 1;
    m_lastClickTime = now;
    m_pressPos = p;

    if (m_clickCount == 1 && (e->modifiers() & Qt::ShiftModifier) && m_selActive
        && !(mouseReporting() && !m_selActive)) {
        // Shift+click extends the selection
        m_selecting = true;
        updateSelection(posAt(p, m_selMode == SelChars));
        e->accept();
        return;
    }

    if (m_clickCount == 1) {
        clearSelection(); // also ends any drag, so the new one starts below
        m_selMode = SelChars;
        m_anchorStart = m_anchorEnd = posAt(p, true);
        m_selStart = m_selEnd = m_anchorStart;
        m_selActive = true;
    } else if (m_clickCount == 2) {
        m_selMode = SelWords;
        const Pos at = posAt(p, false);
        wordBounds(at.line, at.col, m_anchorStart, m_anchorEnd);
        updateSelection(at);
    } else {
        m_selMode = SelLines;
        const Pos at = posAt(p, false);
        m_anchorStart = Pos{at.line, 0};
        m_anchorEnd = Pos{at.line, m_cols};
        updateSelection(at);
    }
    m_selecting = true;
    e->accept();
}

void TerminalView::mouseDoubleClickEvent(QMouseEvent *e)
{
    // Qt already sent this click as a press too, and we count clicks ourselves.
    if (mouseReporting() && !(e->modifiers() & Qt::ShiftModifier))
        mousePressEvent(e); // programs that use the mouse still get every click
    else
        e->accept();
}

void TerminalView::mouseReleaseEvent(QMouseEvent *e)
{
    if (m_paneDragPress && e->button() == Qt::LeftButton) {
        if (m_paneDragging)
            emit paneDragEnded();
        m_paneDragPress = m_paneDragging = false;
        setCursor(m_link.url.isEmpty() ? Qt::IBeamCursor : Qt::PointingHandCursor);
        e->accept();
        return;
    }
    const int b = vtermButton(e->button());
    if (b && (m_mouseButtons & (1 << b))) {
        const VTermPos pos = cellAt(e->position());
        const VTermModifier vm = modifiers(e->modifiers());
        vterm_mouse_move(m_vt, pos.row, pos.col, vm);
        vterm_mouse_button(m_vt, b, false, vm);
        m_mouseButtons &= ~(1 << b);
        e->accept();
        return;
    }
    if (e->button() == Qt::LeftButton && m_selecting) {
        m_selecting = false;
        m_autoScroll.stop();
        if (hasSelection())
            copyTo(QClipboard::Selection); // what middle-click pastes, here and in other apps
        else
            clearSelection();
    }
    e->accept();
}

// Something else took the mouse in the middle of a drag: there won't be a release
void TerminalView::mouseUngrabEvent()
{
    m_autoScroll.stop();
    m_selecting = false;
    m_paneDragPress = m_paneDragging = false;
    QQuickPaintedItem::mouseUngrabEvent();
}

void TerminalView::mouseMoveEvent(QMouseEvent *e)
{
    const QPointF p = e->position();
    m_lastMouse = p;
    if (m_paneDragPress) {
        if (!m_paneDragging && QLineF(p, m_pressPos).length() > 6)
            m_paneDragging = true;
        if (m_paneDragging) {
            const QPointF w = mapToScene(p);
            emit paneDragMoved(w.x(), w.y());
        }
        e->accept();
        return;
    }
    if (mouseReporting() && m_mouseButtons) {
        const VTermPos pos = cellAt(p);
        vterm_mouse_move(m_vt, pos.row, pos.col, modifiers(e->modifiers()));
        e->accept();
        return;
    }
    if (m_selecting) {
        if (QLineF(p, m_pressPos).length() >= 6)
            m_lastClickTime = 0; // a drag, so a press right after it isn't a double click
        const QPointF clamped(p.x(), qBound<qreal>(0, p.y(), height() - 1));
        updateSelection(posAt(clamped, m_selMode == SelChars));
        if (p.y() < 0 || p.y() > height())
            m_autoScroll.start();
        else
            m_autoScroll.stop();
    }
    e->accept();
}

void TerminalView::hoverMoveEvent(QHoverEvent *e)
{
    // Qt repeats the last hover after a frame, with the modifiers from before the last key
    if (!m_hovered || e->position() != m_lastMouse)
        m_ctrlHeld = e->modifiers() & Qt::ControlModifier;
    m_lastMouse = e->position();
    m_hovered = true;
    if (m_mouseMode == VTERM_PROP_MOUSE_MOVE) {
        const VTermPos pos = cellAt(e->position());
        vterm_mouse_move(m_vt, pos.row, pos.col, modifiers(e->modifiers()));
    }
    updateLink(e->position(), m_ctrlHeld);
    QQuickPaintedItem::hoverMoveEvent(e);
}

void TerminalView::hoverLeaveEvent(QHoverEvent *e)
{
    m_hovered = false;
    updateLink(QPointF(-1, -1));
    QQuickPaintedItem::hoverLeaveEvent(e);
}

void TerminalView::wheelEvent(QWheelEvent *e)
{
    const QPoint pixels = e->pixelDelta();
    const qreal dy = e->angleDelta().y();
    if (dy == 0 && pixels.y() == 0) {
        e->ignore();
        return;
    }
    if (e->modifiers() & Qt::ControlModifier) {
        // Ctrl+wheel: font size
        m_wheelAccum += dy;
        while (qAbs(m_wheelAccum) >= 120) {
            zoom(m_wheelAccum > 0 ? 1 : -1);
            m_wheelAccum -= m_wheelAccum > 0 ? 120 : -120;
        }
        e->accept();
        return;
    }

    if (mouseReporting() || m_altScreen) {
        m_wheelAccum += dy;
        const int notches = int(m_wheelAccum / 120);
        m_wheelAccum -= notches * 120;
        if (notches == 0) {
            e->accept();
            return;
        }
        if (mouseReporting()) {
            const VTermPos pos = cellAt(e->position());
            vterm_mouse_move(m_vt, pos.row, pos.col, modifiers(e->modifiers()));
            const int b = notches > 0 ? 4 : 5;
            for (int i = 0; i < qAbs(notches); ++i) {
                vterm_mouse_button(m_vt, b, true, VTERM_MOD_NONE);
                vterm_mouse_button(m_vt, b, false, VTERM_MOD_NONE);
            }
        } else {
            // Full-screen apps without mouse support (less, man): scroll with arrows.
            const VTermKey k = notches > 0 ? VTERM_KEY_UP : VTERM_KEY_DOWN;
            for (int i = 0; i < qAbs(notches) * 3; ++i)
                vterm_keyboard_key(m_vt, k, VTERM_MOD_NONE);
        }
        e->accept();
        return;
    }

    // Scrollback: touchpads scroll by the pixel, wheels glide three lines a notch.
    if (!pixels.isNull() && (e->source() != Qt::MouseEventNotSynthesized || qAbs(dy) < 120)) {
        scrollTo(m_scrollPos + pixels.y() * kTouchpadSpeed / m_cellH);
    } else {
        const qreal perNotch = (e->modifiers() & Qt::ShiftModifier) ? m_rows - 1 : m_wheelLines;
        scrollBy(dy / 120.0 * perNotch);
    }
    if (m_selecting)
        updateSelection(posAt(m_lastMouse, m_selMode == SelChars));
    updateLink(e->position(), e->modifiers() & Qt::ControlModifier);
    e->accept();
}

void TerminalView::sendText(const QString &text)
{
    const QByteArray bytes = text.toUtf8();
    snapToBottom();
    if (m_pty)
        m_pty->write(bytes.constData(), size_t(bytes.size()));
}

// ---------------------------------------------------------------- drawing

QColor TerminalView::toQColor(VTermColor c) const
{
    if (!VTERM_COLOR_IS_RGB(&c))
        vterm_screen_convert_color_to_rgb(m_screen, &c);
    return QColor(c.rgb.red, c.rgb.green, c.rgb.blue);
}
bool TerminalView::drawBlockElement(QPainter *p, uint32_t ch, const QRectF &r, const QColor &fg)
{
    const qreal x = r.x(), y = r.y(), w = r.width(), h = r.height();
    auto fill = [&](qreal fx, qreal fy, qreal fw, qreal fh) {
        p->fillRect(QRectF(x + fx * w, y + fy * h, fw * w, fh * h), fg);
    };

    if (ch >= 0x2580 && ch <= 0x259f) {
        if (ch == 0x2580) fill(0, 0, 1, 0.5);
        else if (ch <= 0x2588) { const qreal f = (ch - 0x2580) / 8.0; fill(0, 1 - f, 1, f); }
        else if (ch <= 0x258f) { const qreal f = (0x2590 - ch) / 8.0; fill(0, 0, f, 1); }
        else if (ch == 0x2590) fill(0.5, 0, 0.5, 1);
        else if (ch <= 0x2593) {
            QColor c = fg;
            c.setAlphaF(0.25 * (ch - 0x2590));
            p->fillRect(r, c);
        }
        else if (ch == 0x2594) fill(0, 0, 1, 1 / 8.0);
        else if (ch == 0x2595) fill(7 / 8.0, 0, 1 / 8.0, 1);
        else {
            // Quadrants: bit 1 upper left, 2 upper right, 4 lower left, 8 lower right
            static const int q[] = {4, 8, 1, 1 | 4 | 8, 1 | 8, 1 | 2 | 4, 1 | 2 | 8, 2, 2 | 4, 2 | 4 | 8};
            const int m = q[ch - 0x2596];
            if (m & 1) fill(0, 0, 0.5, 0.5);
            if (m & 2) fill(0.5, 0, 0.5, 0.5);
            if (m & 4) fill(0, 0.5, 0.5, 0.5);
            if (m & 8) fill(0.5, 0.5, 0.5, 0.5);
        }
        return true;
    }

    // Powerline separators, drawn so they meet the neighbouring cells exactly.
    if (ch >= 0xe0b0 && ch <= 0xe0b7) {
        p->save();
        p->setRenderHint(QPainter::Antialiasing, true);
        QPainterPath path;
        const bool left = (ch == 0xe0b2 || ch == 0xe0b3 || ch == 0xe0b6 || ch == 0xe0b7);
        const bool round = ch >= 0xe0b4;
        const bool thin = (ch & 1);
        if (!round) {
            if (!left) { path.moveTo(x, y); path.lineTo(x + w, y + h / 2); path.lineTo(x, y + h); }
            else { path.moveTo(x + w, y); path.lineTo(x, y + h / 2); path.lineTo(x + w, y + h); }
        } else {
            const QRectF e = left ? QRectF(x, y, 2 * w, h) : QRectF(x - w, y, 2 * w, h);
            path.arcMoveTo(e, left ? 90 : 90);
            path.arcTo(e, 90, left ? 180 : -180);
        }
        if (thin) {
            p->setPen(QPen(fg, qMax<qreal>(1, w / 8), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p->setBrush(Qt::NoBrush);
            p->drawPath(path);
        } else {
            path.closeSubpath();
            p->setPen(Qt::NoPen);
            p->setBrush(fg);
            p->drawPath(path);
        }
        p->restore();
        return true;
    }
    return false;
}

// Laying text out (finding the font, joining letters) is most of the work of drawing it, and
// the same words come by again and again, so what comes out of that is kept.
void TerminalView::drawRun(QPainter *p, const QPointF &baseline, const QString &text, int font)
{
    const QString key = QChar(char16_t(font)) + text;
    QList<QGlyphRun> *runs = m_shaped.object(key);
    if (!runs) {
        QTextLayout layout(text, QFont(m_fonts[font], p->device()));
        QTextOption option;
        option.setWrapMode(QTextOption::NoWrap);
        option.setTextDirection(Qt::LeftToRight);
        layout.setTextOption(option);
        layout.beginLayout();
        layout.createLine();
        layout.endLayout();
        runs = new QList<QGlyphRun>(layout.glyphRuns());
        // Their positions count from the top of the line; from the baseline is handier here
        const QPointF down(0, layout.lineAt(0).ascent());
        for (QGlyphRun &run : *runs) {
            QList<QPointF> at = run.positions();
            for (QPointF &point : at)
                point -= down;
            run.setPositions(at);
        }
        m_shaped.insert(key, runs);
    }
    for (const QGlyphRun &run : *runs)
        p->drawGlyphRun(baseline, run);
}

void TerminalView::paint(QPainter *p)
{
    // The theme's colours, or what a program set over them
    const QRgb fgDefault = currentColor(256).rgb(), bgDefault = currentColor(257).rgb();
    const QColor cursorColor = currentColor(258);
    p->setRenderHint(QPainter::Antialiasing, false);
    p->setRenderHint(QPainter::TextAntialiasing, true);
    // Only some rows may be needed (requestPaintChanged)
    const QRectF wanted = p->hasClipping() ? p->clipBoundingRect() : QRectF(0, 0, width(), height());
    p->setClipRect(QRectF(0, 0, width(), height()), p->hasClipping() ? Qt::IntersectClip : Qt::ReplaceClip);

    const bool focused = hasActiveFocus();
    const bool showCursor = m_cursorVisible && m_cursor.row >= 0 && m_cursor.row < m_rows
                            && !m_selecting
                            && (m_blinkOn || !focused || !m_cursorBlinkEnabled);
    const bool blockCursor = showCursor && focused && m_cursorShape == VTERM_PROP_CURSORSHAPE_BLOCK;

    std::vector<Cell> line(static_cast<size_t>(m_cols));
    VTermScreenCell vc;

    // Which lines are visible: scrolled back by a fraction of a line draws one extra.
    const qreal top = topVirtual();
    const int firstVirt = int(std::floor(top));
    const qreal yOffset = -(top - firstVirt) * m_cellH;
    const int sbSize = int(m_sb.size());
    const qreal selRadius = qMin<qreal>(5, m_cellH * 0.28);

    for (int i = 0; i <= m_rows; ++i) {
        const int virt = firstVirt + i;
        if (virt < 0 || virt >= totalLines())
            continue;
        const qreal y = yOffset + i * m_cellH;
        if (y >= height() || y > wanted.bottom() + m_cellH)
            break;
        if (y + 2 * m_cellH < wanted.top())
            continue;
        const int row = virt - sbSize; // screen row, negative in the scrollback
        const qint64 abs = toAbs(virt);

        // Read the row and work out colours
        for (int col = 0; col < m_cols; ++col) {
            Cell &c = line[size_t(col)];
            readCell(virt, col, vc);
            c.attrs = vc.attrs;
            c.width = vc.width;
            c.nch = 0;
            while (vc.chars[0] != kWideFiller && c.nch < VTERM_MAX_CHARS_PER_CELL && vc.chars[c.nch]) {
                c.ch[c.nch] = vc.chars[c.nch];
                ++c.nch;
            }
            const bool defBg = VTERM_COLOR_IS_DEFAULT_BG(&vc.bg);
            QRgb fg = VTERM_COLOR_IS_DEFAULT_FG(&vc.fg) ? fgDefault : toQColor(vc.fg).rgb();
            QRgb bg = defBg ? bgDefault : toQColor(vc.bg).rgb();
            bool hasBg = !defBg;
            if (bool(vc.attrs.reverse) != m_reverseScreen) {
                std::swap(fg, bg);
                hasBg = true;
            }
            c.fg = fg;
            c.bg = bg;
            c.hasBg = hasBg;
            c.font = (vc.attrs.bold ? 1 : 0) | (vc.attrs.italic ? 2 : 0);
            c.imageId = 0;
            if (vc.chars[0] == graphics::kPlaceholder) {
                // kitty placeholders name their image with the text colour
                if (VTERM_COLOR_IS_RGB(&vc.fg) && !VTERM_COLOR_IS_DEFAULT_FG(&vc.fg))
                    c.imageId = (quint32(vc.fg.rgb.red) << 16) | (quint32(vc.fg.rgb.green) << 8) | vc.fg.rgb.blue;
                else if (VTERM_COLOR_IS_INDEXED(&vc.fg) && !VTERM_COLOR_IS_DEFAULT_FG(&vc.fg))
                    c.imageId = vc.fg.indexed.idx;
            }
        }

        // Hint mode: which picks touch this row; everything else fades back
        std::vector<int> rowHints;
        if (m_hintMode) {
            for (int h = 0; h < int(m_hints.size()); ++h) {
                const Hint &hint = m_hints[size_t(h)];
                if (hint.start.line <= abs && abs <= hint.end.line && hint.label.startsWith(m_hintTyped))
                    rowHints.push_back(h);
            }
            for (int col = 0; col < m_cols; ++col) {
                bool in = false;
                for (int h : rowHints) {
                    const Hint &hint = m_hints[size_t(h)];
                    if (!(Pos{abs, col} < hint.start) && Pos{abs, col} < hint.end) { in = true; break; }
                }
                if (!in)
                    line[size_t(col)].fg = (line[size_t(col)].fg & 0xffffff) | 0x59000000; // 35 %
            }
        }

        // Backgrounds, merged into runs
        for (int col = 0; col < m_cols;) {
            const Cell &c = line[size_t(col)];
            if (!c.hasBg) { ++col; continue; }
            int end = col + 1;
            while (end < m_cols && line[size_t(end)].hasBg && line[size_t(end)].bg == c.bg)
                ++end;
            p->fillRect(QRectF(col * m_cellW, y, (end - col) * m_cellW, m_cellH), QColor::fromRgba(c.bg));
            col = end;
        }

        // Pictures below the text (sixel, and kitty's with a negative z)
        if (!m_images.empty())
            drawImages(p, y, abs, false);

        // kitty Unicode placeholders: each cell shows its piece of the picture. A cell may
        // leave out its row and column; then it carries on from the cell before it.
        if (!m_virtual.empty()) {
            int prevCol = -2, prevRow = 0, prevPlaceCol = 0, prevMsb = 0;
            quint32 prevId = 0;
            for (int col = 0; col < m_cols; ++col) {
                const Cell &c = line[size_t(col)];
                if (c.nch == 0 || c.ch[0] != graphics::kPlaceholder)
                    continue;
                int r = c.nch > 1 ? graphics::diacriticIndex(c.ch[1]) : -1;
                int k = c.nch > 2 ? graphics::diacriticIndex(c.ch[2]) : -1;
                int msb = c.nch > 3 ? graphics::diacriticIndex(c.ch[3]) : -1;
                const bool follows = prevCol == col - 1 && prevId == c.imageId;
                if (r < 0) {
                    r = follows ? prevRow : 0;
                    k = follows ? prevPlaceCol + 1 : 0;
                    msb = follows ? prevMsb : 0;
                } else if (k < 0) {
                    k = follows && r == prevRow ? prevPlaceCol + 1 : 0;
                }
                if (msb < 0)
                    msb = follows ? prevMsb : 0;
                drawPlaceholder(p, QRectF(col * m_cellW, y, m_cellW, m_cellH), c.imageId | (quint32(msb) << 24), r, k);
                prevCol = col;
                prevId = c.imageId;
                prevRow = r;
                prevPlaceCol = k;
                prevMsb = msb;
            }
        }

        // Hint mode: a soft band under each pick
        for (int h : rowHints) {
            const Hint &hint = m_hints[size_t(h)];
            const int c0 = hint.start.line == abs ? hint.start.col : 0;
            const int c1 = hint.end.line == abs ? hint.end.col : m_cols;
            QColor band = m_hintColor;
            band.setAlphaF(0.18);
            p->setRenderHint(QPainter::Antialiasing, true);
            p->setPen(Qt::NoPen);
            p->setBrush(band);
            p->drawRoundedRect(QRectF(c0 * m_cellW, y, (c1 - c0) * m_cellW, m_cellH), selRadius, selRadius);
            p->setRenderHint(QPainter::Antialiasing, false);
        }

        // Search matches; the current one is solid, with dark text on it
        if (!m_matches.empty()) {
            // From the first one that ends on this row or later: a match can wrap over rows
            auto it = std::partition_point(m_matches.begin(), m_matches.end(),
                                           [abs](const Match &m) { return m.end.line < abs; });
            for (; it != m_matches.end() && it->start.line <= abs; ++it) {
                const bool cur = (it - m_matches.begin()) == m_current;
                const int c0 = it->start.line == abs ? it->start.col : 0;
                const int c1 = qMin(m_cols, it->end.line == abs ? it->end.col : m_cols);
                p->setRenderHint(QPainter::Antialiasing, true);
                p->setPen(Qt::NoPen);
                p->setBrush(cur ? m_currentMatchColor : m_matchColor);
                p->drawRoundedRect(QRectF(c0 * m_cellW, y, (c1 - c0) * m_cellW, m_cellH), selRadius, selRadius);
                p->setRenderHint(QPainter::Antialiasing, false);
                if (cur)
                    for (int c = c0; c < c1; ++c)
                        line[size_t(c)].fg = bgDefault;
            }
        }

        // Selection: a soft rounded band under the text
        if (m_selActive && abs >= m_selStart.line && abs <= m_selEnd.line) {
            const int s0 = abs == m_selStart.line ? m_selStart.col : 0;
            int s1 = abs == m_selEnd.line ? m_selEnd.col : m_cols;
            if (abs != m_selEnd.line) {
                // Don't paint the empty tail of a line, unless the text wraps on
                int last = m_cols;
                while (last > s0 && line[size_t(last - 1)].nch == 0 && !line[size_t(last - 1)].hasBg)
                    --last;
                if (!lineContinues(virt + 1))
                    s1 = qMin(m_cols, qMax(last + 1, s0 + 1));
            }
            if (s1 > s0) {
                p->setRenderHint(QPainter::Antialiasing, true);
                p->setPen(Qt::NoPen);
                p->setBrush(m_selColor);
                p->drawRoundedRect(QRectF(s0 * m_cellW, y, (s1 - s0) * m_cellW, m_cellH), selRadius, selRadius);
                p->setRenderHint(QPainter::Antialiasing, false);
            }
        }

        // Cursor block goes under the text
        const bool cursorRow = showCursor && row == m_cursor.row;
        const int cursorCol = qBound(0, m_cursor.col, m_cols - 1);
        const int cursorWidth = cursorRow ? qMax(1, line[size_t(cursorCol)].width) : 1;
        const QRectF cursorRect(cursorCol * m_cellW, y, cursorWidth * m_cellW, m_cellH);
        const qreal radius = qMin(m_cellW, m_cellH) * 0.22;
        if (cursorRow && blockCursor) {
            p->setRenderHint(QPainter::Antialiasing, true);
            p->setPen(Qt::NoPen);
            p->setBrush(cursorColor);
            p->drawRoundedRect(cursorRect, radius, radius);
            p->setRenderHint(QPainter::Antialiasing, false);
        }

        // Text: plain ASCII is drawn in runs, everything else one cell at a time
        for (int col = 0; col < m_cols;) {
            const Cell &c = line[size_t(col)];
            const int w = qMax(1, c.width);
            const bool atCursor = cursorRow && blockCursor && col == cursorCol;
            if (c.nch == 0 || c.attrs.conceal || (c.nch == 1 && c.ch[0] == ' ') || c.ch[0] == graphics::kPlaceholder) {
                col += w;
                continue;
            }
            const QColor fg = atCursor ? m_cursorTextColor : QColor::fromRgba(c.fg);
            const qreal x = col * m_cellW;

            if (c.nch == 1 && w == 1 && isSimple(c.ch[0]) && !atCursor) {
                QString run;
                int end = col;
                while (end < m_cols) {
                    const Cell &n = line[size_t(end)];
                    const bool nAtCursor = cursorRow && blockCursor && end == cursorCol;
                    if (nAtCursor || n.width != 1 || n.attrs.conceal || n.font != c.font)
                        break;
                    if (n.nch == 0) { run += QLatin1Char(' '); ++end; continue; }
                    if (n.nch != 1 || !isSimple(n.ch[0]) || n.fg != c.fg)
                        break;
                    run += QChar(char16_t(n.ch[0]));
                    ++end;
                }
                while (run.endsWith(QLatin1Char(' '))) run.chop(1);
                p->setPen(fg);
                drawRun(p, QPointF(x, y + m_ascent), run, c.font);
                col = end;
                continue;
            }

            const QRectF cellRect(x, y, w * m_cellW, m_cellH);
            if (!(c.nch == 1 && drawBlockElement(p, c.ch[0], cellRect, fg))) {
                p->setPen(fg);
                drawRun(p, QPointF(x, y + m_ascent), QString::fromUcs4(reinterpret_cast<const char32_t *>(c.ch), c.nch), c.font);
            }
            col += w;
        }

        // The link under the mouse
        if (!m_link.url.isEmpty() && abs >= m_link.start.line && abs <= m_link.end.line) {
            const int l0 = abs == m_link.start.line ? m_link.start.col : 0;
            const int l1 = abs == m_link.end.line ? m_link.end.col : m_cols;
            const qreal thick = qMax<qreal>(1, qRound(m_cellH / 16.0));
            const qreal uy = y + qMin(m_cellH - thick, m_ascent + thick + 1);
            p->fillRect(QRectF(l0 * m_cellW, uy, (l1 - l0) * m_cellW, thick), m_linkColor);
        }

        // Underlines and strikethrough
        for (int col = 0; col < m_cols; ++col) {
            const Cell &c = line[size_t(col)];
            if (!c.attrs.underline && !c.attrs.strike)
                continue;
            const bool atCursor = cursorRow && blockCursor && col == cursorCol;
            const QColor fg = atCursor ? m_cursorTextColor : QColor::fromRgba(c.fg);
            const qreal x = col * m_cellW;
            const qreal thick = qMax<qreal>(1, qRound(m_cellH / 16.0));
            const qreal uy = y + qMin(m_cellH - thick, m_ascent + thick + 1);
            switch (c.attrs.underline) {
            case VTERM_UNDERLINE_SINGLE:
                p->fillRect(QRectF(x, uy, m_cellW, thick), fg);
                break;
            case VTERM_UNDERLINE_DOUBLE:
                p->fillRect(QRectF(x, uy - thick, m_cellW, thick), fg);
                p->fillRect(QRectF(x, uy + thick, m_cellW, thick), fg);
                break;
            case VTERM_UNDERLINE_CURLY: {
                p->save();
                p->setRenderHint(QPainter::Antialiasing, true);
                p->setPen(QPen(fg, thick));
                QPainterPath wave;
                wave.moveTo(x, uy);
                wave.cubicTo(x + m_cellW * 0.25, uy - 2 * thick, x + m_cellW * 0.25, uy - 2 * thick, x + m_cellW * 0.5, uy);
                wave.cubicTo(x + m_cellW * 0.75, uy + 2 * thick, x + m_cellW * 0.75, uy + 2 * thick, x + m_cellW, uy);
                p->drawPath(wave);
                p->restore();
                break;
            }
            default:
                break;
            }
            if (c.attrs.strike)
                p->fillRect(QRectF(x, y + qRound(m_ascent * 0.62), m_cellW, thick), fg);
        }

        // Pictures over the text (kitty's default)
        if (!m_images.empty())
            drawImages(p, y, abs, true);

        // Other cursor shapes go over the text
        if (cursorRow && !blockCursor) {
            p->setRenderHint(QPainter::Antialiasing, true);
            const qreal t = qMax<qreal>(2, qRound(m_cellW / 5.0));
            if (!focused) {
                p->setPen(QPen(cursorColor, 1.2));
                p->setBrush(Qt::NoBrush);
                p->drawRoundedRect(cursorRect.adjusted(0.6, 0.6, -0.6, -0.6), radius, radius);
            } else if (m_cursorShape == VTERM_PROP_CURSORSHAPE_UNDERLINE) {
                p->setPen(Qt::NoPen);
                p->setBrush(cursorColor);
                p->drawRoundedRect(QRectF(cursorRect.x(), cursorRect.bottom() - t, cursorRect.width(), t), t / 2, t / 2);
            } else {
                p->setPen(Qt::NoPen);
                p->setBrush(cursorColor);
                p->drawRoundedRect(QRectF(cursorRect.x(), cursorRect.y(), t, cursorRect.height()), t / 2, t / 2);
            }
            p->setRenderHint(QPainter::Antialiasing, false);
        }

        // Hint labels: a pill at the start of each pick, showing the letters still to type
        for (int h : rowHints) {
            const Hint &hint = m_hints[size_t(h)];
            if (hint.start.line != abs)
                continue;
            const QString rest = hint.label.mid(m_hintTyped.size());
            QFont f = m_fonts[1];
            f.setLetterSpacing(QFont::AbsoluteSpacing, 0);
            // About one cell wide, so it covers as little of the text as it can
            const qreal w = qMax<qreal>(m_cellW + 2, QFontMetricsF(f).horizontalAdvance(rest) + 6);
            const QRectF pill(qMax<qreal>(0, hint.start.col * m_cellW - 1), y + 1, w, m_cellH - 2);
            p->setRenderHint(QPainter::Antialiasing, true);
            p->setPen(Qt::NoPen);
            p->setBrush(m_hintColor);
            p->drawRoundedRect(pill, pill.height() / 2, pill.height() / 2);
            p->setFont(f);
            p->setPen(QColor::fromRgb(bgDefault));
            p->drawText(pill, Qt::AlignCenter, rest);
            p->setRenderHint(QPainter::Antialiasing, false);
        }
    }
}
