#include "opener.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>

namespace opener {

const char *const kLineSuffix = R"((?::\d+(?::\d+)?|\(\d+(?:, ?\d+)?\)|", line \d+))";

namespace {

struct Editor
{
    const char *program;
    const char *arguments;
    bool inTerminal; // needs a terminal to run in
};

// In the order they're looked for
const Editor kEditors[] = {
    // Editori ignored everything after the file before it knew --line, so this is safe with any version
    {"editori", "{file} --line {line}:{column}", false},
    {"code", "--goto {file}:{line}:{column}", false},
    {"codium", "--goto {file}:{line}:{column}", false},
    {"code-oss", "--goto {file}:{line}:{column}", false},
    {"cursor", "--goto {file}:{line}:{column}", false},
    {"zeditor", "{file}:{line}:{column}", false},
    {"zed", "{file}:{line}:{column}", false},
    {"subl", "{file}:{line}:{column}", false},
    {"kate", "--line {line} --column {column} {file}", false},
    {"kwrite", "--line {line} --column {column} {file}", false},
    {"gedit", "+{line}:{column} {file}", false},
    {"geany", "--line {line} --column {column} {file}", false},
    {"nvim", "+{line} {file}", true},
    {"vim", "+{line} {file}", true},
    {"vi", "+{line} {file}", true},
    {"hx", "{file}:{line}:{column}", true},
    {"helix", "{file}:{line}:{column}", true},
    {"micro", "+{line}:{column} {file}", true},
    {"nano", "+{line},{column} {file}", true},
};

const Editor *known(const QString &program)
{
    const QString name = QFileInfo(program).fileName();
    for (const Editor &e : kEditors)
        if (name == QLatin1String(e.program))
            return &e;
    return nullptr;
}

} // namespace

Place parse(const QString &text)
{
    Place place;
    static const QRegularExpression re(
        QStringLiteral(R"(^(.*?)(?::(\d+)(?::(\d+))?:?|\((\d+)(?:, ?(\d+))?\)|", line (\d+))$)"));
    const auto m = re.match(text);
    if (!m.hasMatch() || m.captured(1).isEmpty() || QFileInfo::exists(text)) {
        place.path = text; // no line, or a file that's really called that
        return place;
    }
    place.path = m.captured(1);
    for (const int group : {2, 4, 6})
        if (m.hasCaptured(group))
            place.line = m.captured(group).toInt();
    for (const int group : {3, 5})
        if (m.hasCaptured(group))
            place.column = m.captured(group).toInt();
    return place;
}

QString defaultEditor()
{
    for (const Editor &e : kEditors)
        if (!e.inTerminal && !QStandardPaths::findExecutable(QLatin1String(e.program)).isEmpty())
            return QLatin1String(e.program);
    // No graphical one: the one you use in the shell
    for (const char *variable : {"VISUAL", "EDITOR"}) {
        const QString own = qEnvironmentVariable(variable).trimmed();
        if (!own.isEmpty())
            return own;
    }
    return QString();
}

QString openAt(const Place &place, const QString &command)
{
    QStringList parts = QProcess::splitCommand(command.trimmed().isEmpty() ? defaultEditor() : command.trimmed());
    if (parts.isEmpty())
        return QString();
    QString program = parts.takeFirst();
    const Editor *editor = known(program);
    if (!parts.join(QLatin1Char(' ')).contains(QLatin1String("{file}"))) {
        if (editor)
            parts += QString::fromLatin1(editor->arguments).split(QLatin1Char(' '));
        else
            parts += QStringLiteral("{file}");
    }
    for (QString &part : parts) {
        // The file last: its name may have anything in it
        part.replace(QLatin1String("{line}"), QString::number(qMax(1, place.line)));
        part.replace(QLatin1String("{column}"), QString::number(qMax(1, place.column)));
        part.replace(QLatin1String("{file}"), place.path);
    }
    const QString name = QFileInfo(program).fileName();
    if (QStandardPaths::findExecutable(program).isEmpty())
        return QString();
    if (editor && editor->inTerminal) { // in a window of ours
        parts.prepend(program);
        parts.prepend(QStringLiteral("-e"));
        program = QCoreApplication::applicationFilePath();
    }
    return QProcess::startDetached(program, parts, QFileInfo(place.path).absolutePath()) ? name : QString();
}

} // namespace opener
