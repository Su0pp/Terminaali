#pragma once

#include <QColor>
#include <QFont>
#include <QQuickPaintedItem>
#include <QTimer>
#include <QVariantList>

extern "C" {
#include <vterm.h>
}

class Pty;

// One terminal: a program on a pseudo-terminal, libvterm keeping track of the
// screen, and our own drawing of it.
class TerminalView : public QQuickPaintedItem
{
    Q_OBJECT
    QML_ELEMENT

    // What to run. Leave program empty for the user's shell.
    Q_PROPERTY(QString program MEMBER m_program NOTIFY programChanged)
    Q_PROPERTY(QStringList arguments MEMBER m_arguments NOTIFY programChanged)
    Q_PROPERTY(QString workingDirectory MEMBER m_workDir NOTIFY programChanged)

    // Look
    Q_PROPERTY(QStringList fontFamilies READ fontFamilies WRITE setFontFamilies NOTIFY fontChanged)
    Q_PROPERTY(qreal fontSize READ fontSize WRITE setFontSize NOTIFY fontChanged)
    Q_PROPERTY(qreal lineHeight READ lineHeight WRITE setLineHeight NOTIFY fontChanged)
    Q_PROPERTY(QColor foreground READ foreground WRITE setForeground NOTIFY colorsChanged)
    Q_PROPERTY(QColor background READ background WRITE setBackground NOTIFY colorsChanged)
    Q_PROPERTY(QColor cursorColor MEMBER m_cursorColor NOTIFY colorsChanged)
    Q_PROPERTY(QColor cursorTextColor MEMBER m_cursorTextColor NOTIFY colorsChanged)
    Q_PROPERTY(QVariantList ansiColors READ ansiColors WRITE setAnsiColors NOTIFY colorsChanged)

    // State
    Q_PROPERTY(QString title READ title NOTIFY titleChanged)
    Q_PROPERTY(bool running READ running NOTIFY runningChanged)
    Q_PROPERTY(int columns READ columns NOTIFY gridChanged)
    Q_PROPERTY(int rows READ rows NOTIFY gridChanged)
    Q_PROPERTY(qreal cellWidth READ cellWidth NOTIFY gridChanged)
    Q_PROPERTY(qreal cellHeight READ cellHeight NOTIFY gridChanged)

public:
    explicit TerminalView(QQuickItem *parent = nullptr);
    ~TerminalView() override;

    void paint(QPainter *painter) override;

    QStringList fontFamilies() const { return m_fontFamilies; }
    void setFontFamilies(const QStringList &families);
    qreal fontSize() const { return m_fontSize; }
    void setFontSize(qreal size);
    qreal lineHeight() const { return m_lineHeight; }
    void setLineHeight(qreal factor);
    QColor foreground() const { return m_fg; }
    void setForeground(const QColor &c);
    QColor background() const { return m_bg; }
    void setBackground(const QColor &c);
    QVariantList ansiColors() const;
    void setAnsiColors(const QVariantList &colors);

    QString title() const { return m_title; }
    bool running() const;
    int columns() const { return m_cols; }
    int rows() const { return m_rows; }
    qreal cellWidth() const { return m_cellW; }
    qreal cellHeight() const { return m_cellH; }

    Q_INVOKABLE void paste();
    Q_INVOKABLE void sendText(const QString &text);
    Q_INVOKABLE void zoom(int steps);

signals:
    void programChanged();
    void fontChanged();
    void colorsChanged();
    void titleChanged();
    void runningChanged();
    void gridChanged();
    void finished(int exitCode);
    void bell();

protected:
    void componentComplete() override;
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;
    void keyPressEvent(QKeyEvent *event) override;
    void focusInEvent(QFocusEvent *event) override;
    void focusOutEvent(QFocusEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void hoverMoveEvent(QHoverEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    bool event(QEvent *e) override;

private:
    // libvterm callbacks
    static int cbDamage(VTermRect rect, void *user);
    static int cbMoveCursor(VTermPos pos, VTermPos oldpos, int visible, void *user);
    static int cbSetTermProp(VTermProp prop, VTermValue *val, void *user);
    static int cbBell(void *user);
    static void cbOutput(const char *s, size_t len, void *user);

    void startIfReady();
    void updateFontMetrics();
    void updateGrid();
    void applyColors();
    void onReceived(const QByteArray &data);
    void scheduleRepaint();
    void restartBlink();
    VTermModifier modifiers(Qt::KeyboardModifiers mods) const;
    bool mouseReporting() const { return m_mouseMode != VTERM_PROP_MOUSE_NONE; }
    VTermPos cellAt(const QPointF &p) const;
    QColor toQColor(VTermColor c) const;
    bool drawBlockElement(QPainter *p, uint32_t ch, const QRectF &r, const QColor &fg);

    VTerm *m_vt = nullptr;
    VTermScreen *m_screen = nullptr;
    VTermState *m_state = nullptr;
    Pty *m_pty = nullptr;
    bool m_started = false;
    bool m_complete = false;

    QString m_program;
    QStringList m_arguments;
    QString m_workDir;

    QStringList m_fontFamilies;
    qreal m_fontSize = 11.5;
    qreal m_lineHeight = 1.0;
    QFont m_fonts[4]; // regular, bold, italic, bold italic
    qreal m_cellW = 8;
    qreal m_cellH = 16;
    qreal m_ascent = 12;

    QColor m_fg{0xc0, 0xca, 0xf5};
    QColor m_bg{0x1a, 0x1b, 0x26};
    QColor m_cursorColor{0xc0, 0xca, 0xf5};
    QColor m_cursorTextColor{0x1a, 0x1b, 0x26};
    QList<QColor> m_ansi;

    int m_cols = 80;
    int m_rows = 24;
    VTermPos m_cursor{0, 0};
    bool m_cursorVisible = true;
    bool m_cursorBlinkEnabled = true;
    bool m_blinkOn = true;
    int m_cursorShape = VTERM_PROP_CURSORSHAPE_BLOCK;
    int m_mouseMode = VTERM_PROP_MOUSE_NONE;
    bool m_altScreen = false;
    bool m_focusReport = false;
    bool m_reverseScreen = false;
    int m_mouseButtons = 0;
    qreal m_wheelAccum = 0;

    QString m_title;
    QByteArray m_titleBuf;
    QTimer m_blinkTimer;
};
