#include "terminalview.h"
#include "ptyprocess.h"

#include <QClipboard>
#include <QFontMetricsF>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QPainter>
#include <QPainterPath>
#include <QQuickWindow>
#include <QtMath>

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

struct Cell
{
    QColor fg, bg;
    bool hasBg = false; // false = the surface behind shows through
    int font = 0;
    int width = 1;
    int nch = 0;
    uint32_t ch[VTERM_MAX_CHARS_PER_CELL];
    VTermScreenCellAttrs attrs;
};

} // namespace

TerminalView::TerminalView(QQuickItem *parent)
    : QQuickPaintedItem(parent)
{
    setFlag(ItemAcceptsInputMethod, false);
    setFlag(ItemIsFocusScope, false);
    setActiveFocusOnTab(true);
    setAcceptedMouseButtons(Qt::AllButtons);
    setAcceptHoverEvents(true);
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
        return cb;
    }();
    vterm_screen_set_callbacks(m_screen, &callbacks, this);
    vterm_screen_set_damage_merge(m_screen, VTERM_DAMAGE_SCREEN);
    vterm_screen_enable_altscreen(m_screen, 1);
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
        update();
    });

    m_pty = new Pty(this);
    connect(m_pty, &Pty::received, this, &TerminalView::onReceived);
    connect(m_pty, &Pty::finished, this, [this](int code) {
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
    if (!m_pty->start(m_program, m_arguments, m_workDir, m_cols, m_rows)) {
        const QByteArray msg = "\x1b[31mTerminaali couldn't start the shell.\x1b[0m\r\n";
        onReceived(msg);
        return;
    }
    m_pty->resize(m_cols, m_rows, qRound(m_cols * m_cellW), qRound(m_rows * m_cellH));
    emit runningChanged();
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
    update();
}

void TerminalView::updateGrid()
{
    const int cols = qMax(2, int(width() / m_cellW));
    const int rows = qMax(1, int(height() / m_cellH));
    if (cols == m_cols && rows == m_rows)
        return;
    m_cols = cols;
    m_rows = rows;
    vterm_set_size(m_vt, rows, cols);
    vterm_screen_flush_damage(m_screen);
    if (m_started)
        m_pty->resize(cols, rows, qRound(cols * m_cellW), qRound(rows * m_cellH));
    emit gridChanged();
    update();
}

void TerminalView::applyColors()
{
    for (int i = 0; i < 16 && i < m_ansi.size(); ++i) {
        const VTermColor c = rgb(m_ansi[i]);
        vterm_state_set_palette_color(m_state, i, &c);
    }
    const VTermColor fg = rgb(m_fg), bg = rgb(m_bg);
    vterm_screen_set_default_colors(m_screen, &fg, &bg);
    update();
}

void TerminalView::setFontFamilies(const QStringList &families)
{
    if (families == m_fontFamilies || families.isEmpty())
        return;
    m_fontFamilies = families;
    updateFontMetrics();
    emit fontChanged();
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
}

// ---------------------------------------------------------------- libvterm

void TerminalView::onReceived(const QByteArray &data)
{
    vterm_input_write(m_vt, data.constData(), size_t(data.size()));
    vterm_screen_flush_damage(m_screen);
}

void TerminalView::cbOutput(const char *s, size_t len, void *user)
{
    auto *self = static_cast<TerminalView *>(user);
    if (self->m_pty)
        self->m_pty->write(s, len);
}

int TerminalView::cbDamage(VTermRect, void *user)
{
    static_cast<TerminalView *>(user)->scheduleRepaint();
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
        self->m_cursorBlinkEnabled = val->boolean;
        self->restartBlink();
        break;
    case VTERM_PROP_CURSORSHAPE:
        self->m_cursorShape = val->number;
        break;
    case VTERM_PROP_ALTSCREEN:
        self->m_altScreen = val->boolean;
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

int TerminalView::cbBell(void *user)
{
    emit static_cast<TerminalView *>(user)->bell();
    return 1;
}

void TerminalView::scheduleRepaint() { update(); }

void TerminalView::restartBlink()
{
    m_blinkOn = true;
    m_blinkTimer.setProperty("count", 0);
    if (m_cursorBlinkEnabled && hasActiveFocus())
        m_blinkTimer.start();
    else
        m_blinkTimer.stop();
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

void TerminalView::keyPressEvent(QKeyEvent *e)
{
    const Qt::KeyboardModifiers mods = e->modifiers() & ~Qt::KeypadModifier;
    const int key = e->key();
    VTermModifier vm = modifiers(mods);
    const bool ctrl = mods & Qt::ControlModifier;
    const bool alt = mods & Qt::AltModifier;
    const bool shift = mods & Qt::ShiftModifier;

    // Terminaali's own shortcuts
    if (ctrl && shift && key == Qt::Key_V) {
        paste();
        e->accept();
        return;
    }
    if (shift && !ctrl && key == Qt::Key_Insert) {
        paste();
        e->accept();
        return;
    }

    auto raw = [this, alt](const char *s) {
        if (alt)
            m_pty->write("\x1b", 1);
        m_pty->write(s, std::strlen(s));
    };

    VTermKey vk = VTERM_KEY_NONE;
    switch (key) {
    case Qt::Key_Return:
    case Qt::Key_Enter: vk = VTERM_KEY_ENTER; break;
    case Qt::Key_Tab: vk = VTERM_KEY_TAB; break;
    case Qt::Key_Backtab: vk = VTERM_KEY_TAB; vm = VTermModifier(vm | VTERM_MOD_SHIFT); break;
    case Qt::Key_Backspace:
        if (ctrl) { raw("\x08"); e->accept(); restartBlink(); return; } // delete word in most shells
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

    if (vk != VTERM_KEY_NONE) {
        vterm_keyboard_key(m_vt, vk, vm);
    } else if (ctrl && key >= Qt::Key_A && key <= Qt::Key_Z) {
        vterm_keyboard_unichar(m_vt, uint32_t('a' + (key - Qt::Key_A)),
                               VTermModifier(vm & ~VTERM_MOD_SHIFT));
    } else if (ctrl && key == Qt::Key_BracketLeft) {
        raw("\x1b");
    } else if (ctrl && (key == Qt::Key_Slash || key == Qt::Key_Underscore || key == Qt::Key_Minus)) {
        raw("\x1f"); // undo in readline, nano, emacs
    } else if (ctrl && (key == Qt::Key_Space || key == Qt::Key_2 || key == Qt::Key_At)) {
        m_pty->write(alt ? "\x1b\0" : "\0", alt ? 2 : 1);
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
                if (alt)
                    m_pty->write("\x1b", 1);
                m_pty->write(&c, 1);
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
        if (ke->key() == Qt::Key_Tab || ke->key() == Qt::Key_Backtab) {
            e->accept();
            return true;
        }
    }
    if (e->type() == QEvent::KeyPress) {
        auto *ke = static_cast<QKeyEvent *>(e);
        if (ke->key() == Qt::Key_Tab || ke->key() == Qt::Key_Backtab) {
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
    update();
}

void TerminalView::focusOutEvent(QFocusEvent *event)
{
    QQuickPaintedItem::focusOutEvent(event);
    vterm_state_focus_out(m_state);
    m_blinkTimer.stop();
    m_blinkOn = true;
    update();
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
    if (mouseReporting() && !(e->modifiers() & Qt::ShiftModifier)) {
        const VTermPos pos = cellAt(e->position());
        const VTermModifier vm = modifiers(e->modifiers());
        vterm_mouse_move(m_vt, pos.row, pos.col, vm);
        if (const int b = vtermButton(e->button())) {
            vterm_mouse_button(m_vt, b, true, vm);
            m_mouseButtons |= 1 << b;
        }
        e->accept();
        return;
    }
    // Selection arrives in stage 2.
    e->accept();
}

void TerminalView::mouseReleaseEvent(QMouseEvent *e)
{
    const int b = vtermButton(e->button());
    if (b && (m_mouseButtons & (1 << b))) {
        const VTermPos pos = cellAt(e->position());
        const VTermModifier vm = modifiers(e->modifiers());
        vterm_mouse_move(m_vt, pos.row, pos.col, vm);
        vterm_mouse_button(m_vt, b, false, vm);
        m_mouseButtons &= ~(1 << b);
    }
    e->accept();
}

void TerminalView::mouseMoveEvent(QMouseEvent *e)
{
    if (mouseReporting() && m_mouseButtons) {
        const VTermPos pos = cellAt(e->position());
        vterm_mouse_move(m_vt, pos.row, pos.col, modifiers(e->modifiers()));
    }
    e->accept();
}

void TerminalView::hoverMoveEvent(QHoverEvent *e)
{
    if (m_mouseMode == VTERM_PROP_MOUSE_MOVE) {
        const VTermPos pos = cellAt(e->position());
        vterm_mouse_move(m_vt, pos.row, pos.col, modifiers(e->modifiers()));
    }
    QQuickPaintedItem::hoverMoveEvent(e);
}

void TerminalView::wheelEvent(QWheelEvent *e)
{
    const qreal dy = e->angleDelta().y();
    if (dy == 0) {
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
    m_wheelAccum += dy;
    int notches = int(m_wheelAccum / 120);
    if (notches == 0) {
        e->accept();
        return;
    }
    m_wheelAccum -= notches * 120;
    if (mouseReporting()) {
        const VTermPos pos = cellAt(e->position());
        const VTermModifier vm = modifiers(e->modifiers());
        vterm_mouse_move(m_vt, pos.row, pos.col, vm);
        const int b = notches > 0 ? 4 : 5;
        for (int i = 0; i < qAbs(notches); ++i) {
            vterm_mouse_button(m_vt, b, true, VTERM_MOD_NONE);
            vterm_mouse_button(m_vt, b, false, VTERM_MOD_NONE);
        }
    } else if (m_altScreen) {
        // Full-screen apps without mouse support (less, man): scroll with arrows.
        const VTermKey k = notches > 0 ? VTERM_KEY_UP : VTERM_KEY_DOWN;
        for (int i = 0; i < qAbs(notches) * 3; ++i)
            vterm_keyboard_key(m_vt, k, VTERM_MOD_NONE);
    }
    // Scrolling back through the shell's history arrives in stage 2.
    e->accept();
}

void TerminalView::paste()
{
    QString text = QGuiApplication::clipboard()->text();
    if (text.isEmpty() || !m_pty)
        return;
    text.replace(QLatin1String("\r\n"), QLatin1String("\r"));
    text.replace(QLatin1Char('\n'), QLatin1Char('\r'));
    const QByteArray bytes = text.toUtf8();
    vterm_keyboard_start_paste(m_vt); // bracketed paste, if the program asked for it
    m_pty->write(bytes.constData(), size_t(bytes.size()));
    vterm_keyboard_end_paste(m_vt);
}

void TerminalView::sendText(const QString &text)
{
    const QByteArray bytes = text.toUtf8();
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

void TerminalView::paint(QPainter *p)
{
    p->setRenderHint(QPainter::Antialiasing, false);
    p->setRenderHint(QPainter::TextAntialiasing, true);

    const bool focused = hasActiveFocus();
    const bool showCursor = m_cursorVisible && m_cursor.row >= 0 && m_cursor.row < m_rows
                            && (m_blinkOn || !focused || !m_cursorBlinkEnabled);
    const bool blockCursor = showCursor && focused && m_cursorShape == VTERM_PROP_CURSORSHAPE_BLOCK;

    std::vector<Cell> line(static_cast<size_t>(m_cols));
    VTermScreenCell vc;

    for (int row = 0; row < m_rows; ++row) {
        const qreal y = row * m_cellH;

        // Read the row and work out colours
        for (int col = 0; col < m_cols; ++col) {
            Cell &c = line[size_t(col)];
            vterm_screen_get_cell(m_screen, VTermPos{row, col}, &vc);
            c.attrs = vc.attrs;
            c.width = vc.width;
            c.nch = 0;
            while (c.nch < VTERM_MAX_CHARS_PER_CELL && vc.chars[c.nch]) {
                c.ch[c.nch] = vc.chars[c.nch];
                ++c.nch;
            }
            const bool defBg = VTERM_COLOR_IS_DEFAULT_BG(&vc.bg);
            QColor fg = VTERM_COLOR_IS_DEFAULT_FG(&vc.fg) ? m_fg : toQColor(vc.fg);
            QColor bg = defBg ? m_bg : toQColor(vc.bg);
            bool hasBg = !defBg;
            if (bool(vc.attrs.reverse) != m_reverseScreen) {
                std::swap(fg, bg);
                hasBg = true;
            }
            c.fg = fg;
            c.bg = bg;
            c.hasBg = hasBg;
            c.font = (vc.attrs.bold ? 1 : 0) | (vc.attrs.italic ? 2 : 0);
        }

        // Backgrounds, merged into runs
        for (int col = 0; col < m_cols;) {
            const Cell &c = line[size_t(col)];
            if (!c.hasBg) { ++col; continue; }
            int end = col + 1;
            while (end < m_cols && line[size_t(end)].hasBg && line[size_t(end)].bg == c.bg)
                ++end;
            p->fillRect(QRectF(col * m_cellW, y, (end - col) * m_cellW, m_cellH), c.bg);
            col = end;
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
            p->setBrush(m_cursorColor);
            p->drawRoundedRect(cursorRect, radius, radius);
            p->setRenderHint(QPainter::Antialiasing, false);
        }

        // Text: plain ASCII is drawn in runs, everything else one cell at a time
        for (int col = 0; col < m_cols;) {
            const Cell &c = line[size_t(col)];
            const int w = qMax(1, c.width);
            const bool atCursor = cursorRow && blockCursor && col == cursorCol;
            if (c.nch == 0 || c.attrs.conceal || (c.nch == 1 && c.ch[0] == ' ')) {
                col += w;
                continue;
            }
            const QColor fg = atCursor ? m_cursorTextColor : c.fg;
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
                p->setFont(m_fonts[c.font]);
                p->setPen(fg);
                p->drawText(QPointF(x, y + m_ascent), run);
                col = end;
                continue;
            }

            const QRectF cellRect(x, y, w * m_cellW, m_cellH);
            if (!(c.nch == 1 && drawBlockElement(p, c.ch[0], cellRect, fg))) {
                p->setFont(m_fonts[c.font]);
                p->setPen(fg);
                p->drawText(QPointF(x, y + m_ascent),
                            QString::fromUcs4(reinterpret_cast<const char32_t *>(c.ch), c.nch));
            }
            col += w;
        }

        // Underlines and strikethrough
        for (int col = 0; col < m_cols; ++col) {
            const Cell &c = line[size_t(col)];
            if (!c.attrs.underline && !c.attrs.strike)
                continue;
            const bool atCursor = cursorRow && blockCursor && col == cursorCol;
            const QColor fg = atCursor ? m_cursorTextColor : c.fg;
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

        // Other cursor shapes go over the text
        if (cursorRow && !blockCursor) {
            p->setRenderHint(QPainter::Antialiasing, true);
            const qreal t = qMax<qreal>(2, qRound(m_cellW / 5.0));
            if (!focused) {
                p->setPen(QPen(m_cursorColor, 1.2));
                p->setBrush(Qt::NoBrush);
                p->drawRoundedRect(cursorRect.adjusted(0.6, 0.6, -0.6, -0.6), radius, radius);
            } else if (m_cursorShape == VTERM_PROP_CURSORSHAPE_UNDERLINE) {
                p->setPen(Qt::NoPen);
                p->setBrush(m_cursorColor);
                p->drawRoundedRect(QRectF(cursorRect.x(), cursorRect.bottom() - t, cursorRect.width(), t), t / 2, t / 2);
            } else {
                p->setPen(Qt::NoPen);
                p->setBrush(m_cursorColor);
                p->drawRoundedRect(QRectF(cursorRect.x(), cursorRect.y(), t, cursorRect.height()), t / 2, t / 2);
            }
            p->setRenderHint(QPainter::Antialiasing, false);
        }
    }
}
