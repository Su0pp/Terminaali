// Text coming in from outside: pasting, dropping files, and asking before a shell would
// run what's pasted.
#include "terminalview.h"
#include "ptyprocess.h"

#include <QClipboard>
#include <QDropEvent>
#include <QGuiApplication>
#include <QMimeData>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QUrl>

// As text to paste: line breaks are \n, and control characters are gone. Those could end a
// bracketed paste early, and then the rest would run.
static QString cleaned(QString text)
{
    text.replace(QLatin1String("\r\n"), QLatin1String("\n"));
    text.replace(QLatin1Char('\r'), QLatin1Char('\n'));
    text.removeIf([](QChar ch) {
        const ushort u = ch.unicode();
        return (u < 0x20 && u != '\n' && u != '\t') || (u >= 0x7f && u < 0xa0);
    });
    return text;
}

// Quoted for any shell, if it needs to be
QString shellQuoted(const QString &path)
{
    static const QRegularExpression plain(QStringLiteral(R"(^[\w@%+=:,./-]+$)"),
                                          QRegularExpression::UseUnicodePropertiesOption);
    if (!path.isEmpty() && plain.match(path).hasMatch())
        return path;
    QString q = path;
    // Backslashes go outside the quotes: fish reads them inside too, bash doesn't
    q.replace(QLatin1Char('\\'), QLatin1String("\x01"));
    q.replace(QLatin1Char('\''), QLatin1String("'\\''"));
    q.replace(QLatin1String("\x01"), QLatin1String("'\\\\'"));
    return QLatin1Char('\'') + q + QLatin1Char('\'');
}

void TerminalView::pasteBrackets(QByteArray &start, QByteArray &end)
{
    m_captured = &start;
    vterm_keyboard_start_paste(m_vt);
    m_captured = &end;
    vterm_keyboard_end_paste(m_vt);
    m_captured = nullptr;
}

// Whether a line break pasted now runs what's before it, instead of being put at the prompt
bool TerminalView::pasteRuns()
{
    if (m_altScreen)
        return false; // an editor or the like
    QByteArray start, end;
    pasteBrackets(start, end);
    if (!start.isEmpty())
        return false;
    refreshProcessInfo();
    if (!m_busy)
        return true;
    // Something else is in front: it matters if that runs commands too (cat, say, doesn't)
    static const QStringList runners = {
        QStringLiteral("sh"), QStringLiteral("bash"), QStringLiteral("dash"), QStringLiteral("zsh"),
        QStringLiteral("fish"), QStringLiteral("ksh"), QStringLiteral("ash"), QStringLiteral("nu"),
        QStringLiteral("ssh"), QStringLiteral("mosh"), QStringLiteral("mosh-client"), QStringLiteral("telnet"),
        QStringLiteral("sudo"), QStringLiteral("su"), QStringLiteral("doas"), QStringLiteral("docker"),
        QStringLiteral("podman"), QStringLiteral("distrobox"), QStringLiteral("nsenter"), QStringLiteral("chroot")};
    return runners.contains(m_fgProcess);
}

void TerminalView::pasteText(const QString &raw)
{
    const QString text = cleaned(raw);
    if (text.isEmpty() || !m_pty)
        return;
    static const QRegularExpression sudoRe(QStringLiteral(R"((?:^|[\s;&|(`])(?:sudo|doas|pkexec|run0)\s)"));
    const bool severalLines = text.contains(QLatin1Char('\n'));
    const bool root = sudoRe.match(text).hasMatch();
    bool ask = false, runs = false;
    if (severalLines && m_pasteWarning != QLatin1String("off")) {
        runs = pasteRuns();
        ask = runs;
    }
    if (m_pasteWarning == QLatin1String("always") && !m_altScreen)
        ask = ask || root || text.trimmed().contains(QLatin1Char('\n'));
    if (ask)
        emit pasteQuestion(text, runs, root);
    else
        sendPaste(text);
}

void TerminalView::sendPaste(const QString &raw)
{
    QString text = cleaned(raw);
    if (text.isEmpty() || !m_pty)
        return;
    snapToBottom();
    text.replace(QLatin1Char('\n'), QLatin1Char('\r'));
    QByteArray start, end;
    pasteBrackets(start, end); // if the program asked for them
    const QByteArray bytes = start + text.toUtf8() + end;
    m_pty->write(bytes.constData(), size_t(bytes.size()));
}

void TerminalView::paste()
{
    pasteText(QGuiApplication::clipboard()->text());
}

void TerminalView::pasteSelection()
{
    QClipboard *cb = QGuiApplication::clipboard();
    if (cb->supportsSelection())
        pasteText(cb->text(QClipboard::Selection));
}

// ---------------------------------------------------------------- drag and drop

void TerminalView::setDropHover(bool on)
{
    if (on == m_dropHover)
        return;
    m_dropHover = on;
    emit dropHoverChanged();
}

void TerminalView::dragEnterEvent(QDragEnterEvent *e)
{
    if (!m_acceptDrops || (!e->mimeData()->hasUrls() && !e->mimeData()->hasText())) {
        e->ignore();
        return;
    }
    // Always a copy: moving would have the file manager remove what was dropped
    e->setDropAction(Qt::CopyAction);
    e->accept();
    setDropHover(true);
}

void TerminalView::dragMoveEvent(QDragMoveEvent *e)
{
    e->setDropAction(Qt::CopyAction);
    e->accept();
}

void TerminalView::dragLeaveEvent(QDragLeaveEvent *e)
{
    setDropHover(false);
    e->accept();
}

void TerminalView::dropEvent(QDropEvent *e)
{
    setDropHover(false);
    e->setDropAction(Qt::CopyAction);
    e->accept();
    forceActiveFocus(Qt::MouseFocusReason);
    if (window())
        window()->requestActivate();

    if (!e->mimeData()->hasUrls()) {
        pasteText(e->mimeData()->text());
        return;
    }
    QStringList words;
    int skipped = 0;
    for (const QUrl &url : e->mimeData()->urls()) {
        const QString word = url.isLocalFile() ? url.toLocalFile() : url.toString(QUrl::FullyEncoded);
        if (word.isEmpty() || cleaned(word) != word || word.contains(QLatin1Char('\n')))
            ++skipped; // a line break in a file's name could run something
        else
            words += shellQuoted(word);
    }
    if (!words.isEmpty())
        sendPaste(words.join(QLatin1Char(' ')) + QLatin1Char(' '));
    if (skipped > 0)
        emit hintUsed(QStringLiteral("Left out %1 with control characters in the name").arg(skipped));
}
