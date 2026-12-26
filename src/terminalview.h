#pragma once

#include <QColor>
#include <QFont>
#include <QHash>
#include <QImage>
#include <QSet>
#include <QQuickPaintedItem>
#include <QCache>
#include <QGlyphRun>
#include <QTimer>
#include <QVariantList>

#include <climits>
#include <functional>
#include <deque>
#include <map>
#include <memory>
#include <vector>

extern "C" {
#include "packedline.h"

#include <vterm.h>
}

class Pty;
namespace graphics {
class SixelDecoder;
struct KittyCommand;
}

// One terminal: a program on a pseudo-terminal, libvterm keeping track of the
// screen, and our own drawing of it.
QString shellQuoted(const QString &text); // for any shell, if it needs to be (terminalview_paste.cpp)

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
    // The size Ctrl+0 goes back to; setting it also sets fontSize
    Q_PROPERTY(qreal defaultFontSize READ defaultFontSize WRITE setDefaultFontSize NOTIFY fontChanged)
    Q_PROPERTY(qreal lineHeight READ lineHeight WRITE setLineHeight NOTIFY fontChanged)
    Q_PROPERTY(QColor foreground READ foreground WRITE setForeground NOTIFY colorsChanged)
    Q_PROPERTY(QColor background READ background WRITE setBackground NOTIFY colorsChanged)
    Q_PROPERTY(QColor cursorColor MEMBER m_cursorColor NOTIFY colorsChanged)
    Q_PROPERTY(QColor cursorTextColor MEMBER m_cursorTextColor NOTIFY colorsChanged)
    Q_PROPERTY(QVariantList ansiColors READ ansiColors WRITE setAnsiColors NOTIFY colorsChanged)

    // Your cursor: 0 block, 1 underline, 2 bar. Programs can still change it while they run.
    Q_PROPERTY(int cursorStyle READ cursorStyle WRITE setCursorStyle NOTIFY cursorChanged)
    Q_PROPERTY(bool cursorBlink READ cursorBlink WRITE setCursorBlink NOTIFY cursorChanged)
    Q_PROPERTY(qreal wheelLines MEMBER m_wheelLines NOTIFY scrollChanged)

    // State
    Q_PROPERTY(QString title READ title NOTIFY titleChanged)
    Q_PROPERTY(bool running READ running NOTIFY runningChanged)
    Q_PROPERTY(int columns READ columns NOTIFY gridChanged)
    Q_PROPERTY(int rows READ rows NOTIFY gridChanged)
    Q_PROPERTY(qreal cellWidth READ cellWidth NOTIFY gridChanged)
    Q_PROPERTY(qreal cellHeight READ cellHeight NOTIFY gridChanged)
    Q_PROPERTY(QColor selectionColor MEMBER m_selColor NOTIFY colorsChanged)
    Q_PROPERTY(QColor linkColor MEMBER m_linkColor NOTIFY colorsChanged)

    // Scrollback. scrollPosition is how many lines back from the bottom we are (0 = live).
    Q_PROPERTY(int scrollbackLimit MEMBER m_sbLimit NOTIFY scrollChanged)
    Q_PROPERTY(int scrollbackSize READ scrollbackSize NOTIFY scrollChanged)
    Q_PROPERTY(qreal scrollPosition READ scrollPosition NOTIFY scrollChanged)
    Q_PROPERTY(bool altScreen READ altScreen NOTIFY scrollChanged)
    Q_PROPERTY(bool hasSelection READ hasSelection NOTIFY selectionChanged)
    Q_PROPERTY(QString hoveredLink READ hoveredLink NOTIFY hoveredLinkChanged)

    // What's going on inside: the program in front, the shell's folder, and
    // whether something other than the shell is running
    Q_PROPERTY(QString foregroundProcess READ foregroundProcess NOTIFY processInfoChanged)
    Q_PROPERTY(QString currentDirectory READ currentDirectory NOTIFY processInfoChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY processInfoChanged)

    // Search in the scrollback: how many matches, and which one is current (1-based, 0 = none)
    // Shell integration (OSC 133 marks from the shell): commands, their output and exit status
    Q_PROPERTY(bool shellIntegration MEMBER m_integrationEnabled NOTIFY programChanged) // set up fish automatically
    Q_PROPERTY(bool hasShellIntegration READ hasShellIntegration NOTIFY commandsChanged)
    // The command whose output fills the top of the view while its own line is scrolled out
    // of sight: { id, text, status, exitCode, seconds }, or empty
    Q_PROPERTY(QVariantMap stickyCommand READ stickyCommand NOTIFY stickyCommandChanged)
    Q_PROPERTY(QVariantList markers READ markers NOTIFY markersChanged) // prompts on screen: { y, status, index }

    // Text from a saved session, shown before the shell starts (set once, at creation)
    Q_PROPERTY(QString restoredContent MEMBER m_restoredContent NOTIFY programChanged)

    // A command to run once the shell is ready for it (set once, at creation)
    Q_PROPERTY(QString startCommand MEMBER m_startCommand NOTIFY programChanged)

    // How far along the program says it is (OSC 9;4): 0 = it doesn't, 1 = progressValue
    // percent, 2 = failed, 3 = working but can't tell how far, 4 = paused
    Q_PROPERTY(int progressState READ progressState NOTIFY progressChanged)
    Q_PROPERTY(int progressValue READ progressValue NOTIFY progressChanged)

    // Hint mode (Ctrl+Shift+H): letters on every link, path and hash on screen
    Q_PROPERTY(bool hintMode READ hintMode NOTIFY hintModeChanged)
    Q_PROPERTY(int hintCount READ hintCount NOTIFY hintModeChanged)
    Q_PROPERTY(QColor hintColor MEMBER m_hintColor NOTIFY colorsChanged)

    Q_PROPERTY(bool images MEMBER m_imagesEnabled NOTIFY imagesChanged) // kitty graphics and sixel
    // Programs setting and reading the clipboard (OSC 52)
    Q_PROPERTY(bool clipboardWrite MEMBER m_clipboardWrite NOTIFY clipboardAccessChanged)
    Q_PROPERTY(bool clipboardRead MEMBER m_clipboardRead NOTIFY clipboardAccessChanged)
    // The background a program set with OSC 11; transparent if none did
    Q_PROPERTY(QColor programBackground READ programBackground NOTIFY colorsChanged)
    Q_PROPERTY(bool escapeHides MEMBER m_escapeHides NOTIFY escapeHidesChanged) // the quick terminal
    Q_PROPERTY(int searchCount READ searchCount NOTIFY searchChanged)
    Q_PROPERTY(int searchIndex READ searchIndex NOTIFY searchChanged)
    Q_PROPERTY(bool searchValid READ searchValid NOTIFY searchChanged)      // false: a broken regular expression
    Q_PROPERTY(bool searchCut READ searchCut NOTIFY searchChanged)          // took too long, so not all were found
    Q_PROPERTY(QVariantList searchMarks READ searchMarks NOTIFY searchChanged) // where the matches are, 0 to 1
    Q_PROPERTY(qreal searchMark READ searchMark NOTIFY searchChanged)       // ...and the current one, or -1

    // Pasting: "run" asks when the shell would run it straight away, "always" for anything
    // with several lines or sudo, "off" never does
    Q_PROPERTY(QString pasteWarning MEMBER m_pasteWarning NOTIFY pasteWarningChanged)
    Q_PROPERTY(bool dropHover READ dropHover NOTIFY dropHoverChanged) // something is being dragged over it
    Q_PROPERTY(bool acceptDrops MEMBER m_acceptDrops NOTIFY dropHoverChanged)
    // What opens files at a line (see opener.h); empty = the first known editor installed
    Q_PROPERTY(QString editorCommand MEMBER m_editorCommand NOTIFY editorCommandChanged)

public:
    explicit TerminalView(QQuickItem *parent = nullptr);
    ~TerminalView() override;

    QSGNode *updatePaintNode(QSGNode *old, UpdatePaintNodeData *data) override;
    void itemChange(ItemChange change, const ItemChangeData &value) override;
    void paint(QPainter *painter) override;

    QStringList fontFamilies() const { return m_fontFamilies; }
    void setFontFamilies(const QStringList &families);
    qreal fontSize() const { return m_fontSize; }
    qreal defaultFontSize() const { return m_defaultFontSize; }
    void setDefaultFontSize(qreal size);
    int cursorStyle() const { return m_userCursorStyle; }
    void setCursorStyle(int style);
    bool cursorBlink() const { return m_userCursorBlink; }
    void setCursorBlink(bool blink);
    void setFontSize(qreal size);
    qreal lineHeight() const { return m_lineHeight; }
    void setLineHeight(qreal factor);
    QColor foreground() const { return m_fg; }
    void setForeground(const QColor &c);
    QColor background() const { return m_bg; }
    void setBackground(const QColor &c);
    QColor programBackground() const { return m_programColors.value(257, QColor(Qt::transparent)); }
    QVariantList ansiColors() const;
    void setAnsiColors(const QVariantList &colors);

    QString title() const { return m_title; }
    bool running() const;
    int columns() const { return m_cols; }
    int rows() const { return m_rows; }
    qreal cellWidth() const { return m_cellW; }
    qreal cellHeight() const { return m_cellH; }

    int scrollbackSize() const { return int(m_sb.size()); }
    qreal scrollPosition() const { return m_scrollPos; }
    bool altScreen() const { return m_altScreen; }
    bool hasSelection() const { return m_selActive && m_selStart != m_selEnd; }
    QString hoveredLink() const { return m_link.url; }
    QString foregroundProcess() const { return m_fgProcess; }
    QString currentDirectory() const { return m_cwd; }
    bool busy() const { return m_busy; }
    int searchCount() const { return int(m_matches.size()); }
    bool hasShellIntegration() const { return !m_commands.empty(); }
    bool hintMode() const { return m_hintMode; }
    int hintCount() const { return int(m_hints.size()); }
    QVariantList markers() const { return m_markers; }
    QVariantMap stickyCommand() const { return m_sticky; }
    // Where the shell integration scripts are (written at start-up by main)
    static void setShellIntegrationDir(const QString &dir) { s_integrationDir = dir; }
    bool searchValid() const { return m_searchValid; }
    bool searchCut() const { return m_searchCut; }
    QVariantList searchMarks() const { return m_searchMarks; }
    qreal searchMark() const;
    int progressState() const { return m_progressState; }
    int progressValue() const { return m_progressValue; }
    bool dropHover() const { return m_dropHover; }
    int searchIndex() const { return m_current >= 0 ? m_current + 1 : 0; }

    Q_INVOKABLE void paste();
    Q_INVOKABLE void pasteSelection(); // middle-click: the primary selection
    Q_INVOKABLE void sendPaste(const QString &text); // without asking
    Q_INVOKABLE void copy();
    Q_INVOKABLE void copyText(const QString &text);
    Q_INVOKABLE void selectAll();
    Q_INVOKABLE void clearSelection();
    Q_INVOKABLE QString selectedText() const;
    Q_INVOKABLE void clearScrollback();
    Q_INVOKABLE void scrollTo(qreal linesBack, bool animate = false);
    Q_INVOKABLE void scrollBy(qreal lines); // positive = back in history
    Q_INVOKABLE void scrollToBottom() { scrollTo(0, true); }
    Q_INVOKABLE void resetZoom();
    Q_INVOKABLE QString liveDirectory(); // the shell's folder right now
    Q_INVOKABLE bool liveBusy();         // is a program other than the shell running, right now

    // The last maxLines lines (scrollback and screen) as text with colour codes, for saving
    Q_INVOKABLE QString saveContent(int maxLines) const;

    Q_INVOKABLE void startHints();
    Q_INVOKABLE void cancelHints();
    Q_INVOKABLE void openLink(const QString &url); // a URL, www. address or file path

    Q_INVOKABLE void jumpToPrompt(int direction); // -1 = the one above, +1 = the one below
    Q_INVOKABLE int commandAt(qreal y) const;      // the command whose prompt or output is at y, or -1
    Q_INVOKABLE int lastFinishedCommand() const;
    Q_INVOKABLE QString commandText(int index) const;
    Q_INVOKABLE QString outputOf(int id) const; // the same for one in commandHistory()
    Q_INVOKABLE QString allText() const;        // the scrollback and the screen
    Q_INVOKABLE QString runningCommand(); // what's running now, as it was typed if that's known, or ""
    Q_INVOKABLE bool runShortcut(const QString &id); // an action with Terminal scope
    Q_INVOKABLE QString commandOutput(int index) const;
    Q_INVOKABLE bool selectCommandOutput(int index); // also goes to the middle-click clipboard

    // Every command run in this pane, newest first: { id, text, status, exitCode, seconds
    // (-1 unknown), started (ms since 1970), directory, reachable (still in the scrollback) }
    Q_INVOKABLE QVariantList commandHistory() const;
    Q_INVOKABLE bool jumpToCommand(qint64 id);
    Q_INVOKABLE bool copyOutputOf(qint64 id); // false if there's none, or it's gone
    // Types a command at the prompt and, with run, presses Enter. Returns why it can't,
    // or an empty string
    Q_INVOKABLE QString enterCommand(const QString &text, bool run);

    Q_INVOKABLE void search(const QString &text, bool caseSensitive, bool regex);
    Q_INVOKABLE void searchStep(int direction); // +1 = older (up), -1 = newer (down)
    Q_INVOKABLE void clearSearch();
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
    void scrollChanged();
    void selectionChanged();
    void hoveredLinkChanged();
    void contextMenuRequested(qreal x, qreal y);
    void zoomed();
    void cursorChanged();
    // Ctrl+Shift+drag: move this pane (window coordinates)
    void paneDragMoved(qreal x, qreal y);
    void paneDragEnded();
    void activity(); // new output arrived
    void processInfoChanged();
    void searchChanged();
    void pasteWarningChanged();
    void pasteQuestion(const QString &text, bool runs, bool root); // sendPaste() it if the answer is yes
    void dropHoverChanged();
    void progressChanged();
    void editorCommandChanged();
    void commandsChanged();
    void hintModeChanged();
    void hintUsed(const QString &message); // "Copied …", "Opening …"
    void markersChanged();
    void stickyCommandChanged();
    void historyChanged();
    void commandStarted(const QString &command);
    void commandFinished(const QString &command, int exitCode, qreal seconds);
    void imagesChanged();
    void clipboardAccessChanged();
    void escapeHidesChanged();
    void escapeHideRequested(); // Esc at an empty prompt, with escapeHides on

protected:
    void componentComplete() override;
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;
    void keyPressEvent(QKeyEvent *event) override;
    void keyReleaseEvent(QKeyEvent *e) override;
    void focusInEvent(QFocusEvent *event) override;
    void focusOutEvent(QFocusEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseUngrabEvent() override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void hoverMoveEvent(QHoverEvent *event) override;
    void hoverLeaveEvent(QHoverEvent *event) override;
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dragMoveEvent(QDragMoveEvent *event) override;
    void dragLeaveEvent(QDragLeaveEvent *event) override;
    void dropEvent(QDropEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    bool event(QEvent *e) override;

private:
    // libvterm callbacks
    static int cbDamage(VTermRect rect, void *user);
    static int cbMoveCursor(VTermPos pos, VTermPos oldpos, int visible, void *user);
    static int cbSetTermProp(VTermProp prop, VTermValue *val, void *user);
    static int cbBell(void *user);
    static void cbOutput(const char *s, size_t len, void *user);
    static int cbPushLine(int cols, const VTermScreenCell *cells, void *user);
    static int cbPopLine(int cols, VTermScreenCell *cells, void *user);
    static int cbClearScrollback(void *user);
    static int cbApc(VTermStringFragment frag, void *user);
    static int cbDcs(const char *command, size_t commandlen, VTermStringFragment frag, void *user);
    static int cbCsi(const char *leader, const long args[], int argc, const char *intermed, char command,
                     void *user);

public:
    using SbCell = LineCell;
    using SbLine = Line;
    // A position between cells: line counts from the very first line ever kept
    struct Pos
    {
        qint64 line = 0;
        int col = 0;
        bool operator<(const Pos &o) const { return line < o.line || (line == o.line && col < o.col); }
        bool operator==(const Pos &o) const { return line == o.line && col == o.col; }
        bool operator!=(const Pos &o) const { return !(*this == o); }
        bool operator<=(const Pos &o) const { return !(o < *this); }
    };

private:
    // Lines: "virtual" index 0 = oldest scrollback line, sb.size() = top screen row
    qint64 toAbs(int virt) const { return m_dropped + virt; }
    int toVirt(qint64 abs) const { return int(abs - m_dropped); }
    int totalLines() const { return int(m_sb.size()) + m_rows; }
    qreal topVirtual() const { return m_sb.size() - m_scrollPos; }
    void readCell(int virt, int col, VTermScreenCell &out) const;
    bool lineContinues(int virt) const; // is virt a wrapped continuation of virt-1
    QString lineText(int virt, std::vector<int> *colOfChar = nullptr) const;
    Pos posAt(const QPointF &p, bool roundToBoundary) const;
    void wordBounds(qint64 absLine, int col, Pos &start, Pos &end) const;
    void updateSelection(const Pos &head);
    bool isSelected(qint64 abs, int col) const;
    void copyTo(int mode);
    void setScrollPos(qreal pos);
    void stepScroll();
    void updateLink(const QPointF &p, bool ctrl = false);
    void snapToBottom();
    void refreshProcessInfo();
    void findMatches();
    void searchOutdated();
    void refreshSearch();
    void searchDone();
    // Pasting and dropping (terminalview_paste.cpp)
    void pasteText(const QString &text);
    void pasteBrackets(QByteArray &start, QByteArray &end);
    bool pasteRuns();
    void setDropHover(bool on);
    static int cbOsc(int command, VTermStringFragment frag, void *user);
    void handleOsc(int command, const QByteArray &data);
    void updateMarkers();
    void forgetCommandsFrom(qint64 line);
    bool outputRange(int index, Pos &start, Pos &end) const;
    QString textRange(const Pos &start, const Pos &end) const;
    void findHints();
    void useHint(int index, bool copy);
    QString resolvePath(const QString &text) const; // an existing file for a path on screen (with its line), or ""
    void revealMatch();

    void startIfReady();
    void updateFontMetrics();
    void updateGrid(bool force = false);

    // Resizing and rewrapping (terminalview_reflow.cpp)
    int m_layoutCols = 80;    // the width everything is wrapped to
    bool m_resizing = false;  // libvterm's scrollback calls are part of a resize
    std::vector<SbLine> m_handOver; // rows for libvterm to take, last first
    std::vector<SbLine> m_normalScreen; // while a full-screen program is up
    VTermPos m_normalCursor{0, 0};
    bool m_normalStale = false; // the size changed since
    bool m_inString = false;  // in the middle of an OSC, DCS or APC
    bool m_gridWaiting = false;
    QByteArray penSgr() const;
    static QByteArray cellSgr(const VTermScreenCellAttrs &attrs, const VTermColor &fg, const VTermColor &bg);
    static SbLine packLine(const VTermScreenCell *cells, int cols);
    void unpackLine(const SbLine &line, VTermScreenCell *cells, int cols) const;
    std::vector<SbLine> screenLines() const;
    void enteringAltScreen();
    void leftAltScreen();
    void resizeScreen(int rows, int cols);
    void relayout(std::vector<SbLine> &&screen, VTermPos cursor, int rows, int cols);
    void trimScrollback();
    void applyColors();
    void onReceived(const QByteArray &data);
    void scheduleRepaint();
    // update(), unless a synchronized frame is still arriving
    void requestPaint();        // the whole view
    void requestPaintChanged(); // only the rows that look different now
    void takeRowPrints(std::vector<quint64> &rows, quint64 &all) const;
    void drawRun(QPainter *p, const QPointF &baseline, const QString &text, int font);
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

    // Scrollback
    std::deque<PackedLine> m_sb;
    qint64 m_dropped = 0; // lines thrown away off the top of a full scrollback
    int m_sbLimit = 10000;
    qreal m_scrollPos = 0;
    qreal m_scrollTarget = 0;
    QTimer m_scrollTimer;

    // Selection
    enum SelMode { SelChars, SelWords, SelLines };
    bool m_selActive = false;
    bool m_selecting = false;
    SelMode m_selMode = SelChars;
    Pos m_anchorStart, m_anchorEnd; // what the first click covered
    Pos m_selStart, m_selEnd;
    QPointF m_pressPos;
    QPointF m_lastMouse;
    qint64 m_lastClickTime = 0;
    int m_clickCount = 0;
    QTimer m_autoScroll;
    QColor m_selColor{0x33, 0x46, 0x7c};

    // Link under the mouse
    struct Link
    {
        QString url;
        Pos start, end;
    } m_link;
    bool m_ctrlHeld = false;
    bool m_hovered = false; // the mouse is over the terminal
    QString m_editorCommand;
    QString m_pasteWarning = QStringLiteral("run");
    bool m_dropHover = false;
    // What each row looked like when it was last painted (see requestPaintChanged)
    std::vector<quint64> m_rowPrints;
    quint64 m_viewPrint = 0;
    quint64 m_paletteChanges = 0;
    bool m_receiving = false; // output is being read: painting waits for all of it
    bool m_scrolled = false; // scrollChanged is due
    QCache<QString, QList<QGlyphRun>> m_shaped{3000}; // text that's been laid out, by font and text
    bool m_acceptDrops = true;
    QColor m_linkColor{0x7a, 0xa2, 0xf7};
    qreal m_defaultFontSize = 11.5;
    int m_userCursorStyle = 0;
    bool m_userCursorBlink = true;
    bool m_appCursorShape = false; // the running program picked the shape or blinking
    bool m_appCursorBlink = false;
    qreal m_wheelLines = 5;
    bool m_paneDragPress = false;
    bool m_paneDragging = false;

    // Hyperlinks programs printed (OSC 8): the text they cover, checked again before use
    // because the screen may since have been redrawn
    struct Hyperlink
    {
        Pos start, end;
        QString url;
        QString text;
    };
    std::vector<Hyperlink> m_hyperlinks;
    bool m_hyperlinkOpen = false;
    Pos m_hyperlinkStart;
    QString m_hyperlinkUrl;
    Pos cursorPos() const;

    // Hint mode
    enum HintKind { HintUrl, HintPath, HintHash };
    struct Hint
    {
        Pos start, end;
        QString text;   // as on screen
        QString target; // what to open: URL, or absolute path
        HintKind kind;
        QString label;
    };
    QString m_restoredContent;
    QString m_startCommand;
    void setProgress(int state, int value);
    int m_progressState = 0;
    int m_progressValue = 0;
    void runStartCommand();
    bool m_hintMode = false;
    std::vector<Hint> m_hints;
    QString m_hintTyped;
    QColor m_hintColor{0xe0, 0xaf, 0x68};

    // Shell integration
    struct Command
    {
        qint64 id = 0; // the same as its HistoryEntry's
        qint64 promptLine = -1;
        Pos inputStart{-1, 0};   // where the typed command starts (OSC 133;B)
        qint64 outputStart = -1; // first line of output (OSC 133;C)
        Pos outputEnd{-1, 0};    // where the next prompt began (OSC 133;D)
        int exitCode = INT_MIN;  // INT_MIN: still running or never run
        qint64 startedMs = 0;
        QString text;
    };
    std::vector<Command> m_commands; // oldest first
    // Outlives the scrollback: clearing the screen forgets where commands were, not that
    // they ran
    struct HistoryEntry
    {
        qint64 id = 0;
        QString text;
        QString directory;
        qint64 startedMs = 0;
        qint64 endedMs = -1;
        int exitCode = INT_MIN;
    };
    std::deque<HistoryEntry> m_history; // oldest first
    qint64 m_nextCommandId = 1;
    QVariantMap m_sticky;
    void updateSticky();
    int commandIndex(qint64 id) const;
    void noteCommand(const Command &c, const QString &exact);
    QByteArray *m_captured = nullptr; // while set, what libvterm sends goes here instead
    QVariantList m_markers;
    QByteArray m_oscBuf;
    QString m_oscCwd; // from OSC 7
    bool m_integrationEnabled = true;
    static QString s_integrationDir;

    // Search
    struct Match
    {
        Pos start, end;
    };
    QString m_searchText;
    bool m_searchCase = false;
    bool m_searchRegex = false;
    bool m_searchValid = true;
    bool m_searchCut = false;
    bool m_searchStale = false;
    QTimer m_searchTimer; // finds again after new output
    QVariantList m_searchMarks;
    std::vector<Match> m_matches; // oldest first
    int m_current = -1;
    QColor m_matchColor{0xe0, 0xaf, 0x68, 90};
    QColor m_currentMatchColor{0xff, 0x9e, 0x64};

    // Synchronized output (ESC[?2026h … ESC[?2026l): programs like btop ask us to hold the
    // picture until a whole frame has arrived, so a half-drawn screen never shows.
    bool m_syncHold = false;
    bool m_paintPending = false;
    QTimer m_syncTimeout;     // don't wait forever if a program forgets to finish
    QByteArray m_syncTail;    // the end of the last chunk, for sequences split across reads
    QTimer m_repaintDelay;    // gathers output that arrives in pieces into one repaint
    void handleSync(QByteArray &data);

    // Kitty keyboard protocol: what programs asked for, separately for each screen. The
    // last entry is in effect.
    std::vector<int> m_keyModes[2];
    QSet<quint32> m_keysDown; // keys whose press the program got, so it gets the release too
    int keyFlags() const { const auto &m = m_keyModes[m_altScreen]; return m.empty() ? 0 : m.back(); }
    void keyModeCommand(char leader, int first, int second);
    bool sendKittyKey(QKeyEvent *e, bool release);
    // Sequences libvterm throws away, taken out of the output before it sees them
    QByteArray m_heldCsi; // the start of one, split across two reads
    size_t interceptCsi(const char *s, size_t n);

    // Colours programs set (OSC 4, 10, 11, 12) over the theme's: 0–15 the palette,
    // 256 text, 257 background, 258 cursor
    QHash<int, QColor> m_programColors;
    void colorCommand(int command, const QByteArray &data);
    QColor currentColor(int which) const;

    // OSC 52
    bool m_clipboardWrite = true, m_clipboardRead = false;
    QByteArray m_clipboardIn;
    char m_selectionBuffer[4096];
    static int cbSetClipboard(VTermSelectionMask mask, VTermStringFragment frag, void *user);
    static int cbQueryClipboard(VTermSelectionMask mask, void *user);
    QByteArray m_termcapBuf; // XTGETTCAP
    void termcapReply(const QByteArray &names);

    // Inline images: kitty graphics protocol and sixel. A picture sits on the grid at an
    // absolute line, like the hyperlinks; the blank cells under it get a hidden character
    // of its own, so when the screen moves or gets erased we can tell where it went.
    struct Image
    {
        quint32 imageId = 0; // kitty image number; 0 for a sixel picture
        quint32 placementId = 0;
        QImage pixels;
        qint64 line = 0; // top-left cell
        int col = 0;
        qreal offX = 0, offY = 0;   // inside that cell, in cells
        qreal wCells = 1, hCells = 1; // drawn size, in cells (follows the font size)
        int cols = 1, rows = 1;     // cells it covers
        int z = 0;                  // below the text if negative
        bool alt = false;           // on the full-screen apps' screen
        uint32_t marker = 0;        // the hidden character; 0 = none (no blank cells under it)
        int markRow = 0, markCol = 0, markLastRow = 0;
        qint64 serial = 0;
        QImage scaled; // cached at the drawn size
    };
    struct KittyImage
    {
        QImage pixels;
        quint32 number = 0; // the client's I=
        qint64 serial = 0;
    };
    struct VirtualPlacement // U=1: shown wherever the text has placeholder characters for it
    {
        quint32 imageId = 0;
        quint32 placementId = 0;
        int cols = 1, rows = 1;
        QImage scaled;
    };
    bool m_imagesEnabled = true;
    bool m_escapeHides = false;
    bool escapeIsFree();
    std::vector<Image> m_images; // in the order they were placed
    std::map<quint32, KittyImage> m_kittyImages;
    std::vector<VirtualPlacement> m_virtual;
    QByteArray m_apcBuf;
    bool m_apcTooBig = false;
    QHash<char, QByteArray> m_uploadKeys; // a chunked kitty transfer in progress (m=1)
    QByteArray m_uploadData;
    bool m_uploading = false;
    std::unique_ptr<graphics::SixelDecoder> m_sixel;
    QByteArray m_afterSequence; // cursor moves to feed libvterm once the current sequence ends
    bool m_screenTouched = false;
    uint32_t m_nextMarker = 0;
    quint32 m_nextImageId = 0x7f000000;
    qint64 m_imageSerial = 0;

    qreal deviceRatio() const;
    void feedInput(const char *s, size_t n);
    void handleKitty(const QByteArray &apc);
    void kittyCommand(const graphics::KittyCommand &cmd, const QByteArray &data);
    void kittyPut(const graphics::KittyCommand &cmd, quint32 id);
    void kittyDelete(const graphics::KittyCommand &cmd);
    void kittyReply(const graphics::KittyCommand &cmd, quint32 id, const QByteArray &message);
    void placeImage(Image img, int cursorMode); // 0 = kitty, 1 = leave the cursor, 2 = sixel
    void checkImages();
    void dropImages(const std::function<bool(const Image &)> &which);
    void trimImageMemory(quint32 keep = 0);
    void releaseImageMemory();
    QTimer *m_imageTrim = nullptr;
    void drawImages(QPainter *p, qreal y, qint64 abs, bool aboveText);
    void drawPlaceholder(QPainter *p, const QRectF &cell, quint32 imageId, int row, int col);

    QTimer m_infoTimer;
    bool m_infoAgain = false; // looking once more, a while after the last output
    QString m_fgProcess;
    QString m_cwd;
    bool m_busy = false;

    QString m_title;
    QByteArray m_titleBuf;
    QTimer m_blinkTimer;
};
