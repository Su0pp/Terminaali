#pragma once

#include <QString>

// Opening files in an editor, at the line an error message named
namespace opener {

struct Place
{
    QString path;
    int line = 0; // 1-based; 0 = none
    int column = 0;
};

// "/src/main.cpp:42:7" -> path, 42, 7. Also main.cpp(42,7) and Python's  main.py", line 42
Place parse(const QString &text);
// The ways a line number is written after a path, for a regular expression
extern const char *const kLineSuffix;

// Opens place.path at its line. command is the user's: a program ("kate"), or a command line
// with {file}, {line} and {column}. Empty = the first known editor that's installed.
// Returns the name of what it was opened with, or "" if there was no way to open it.
QString openAt(const Place &place, const QString &command);

// The editor openAt() uses when none was chosen, or ""
QString defaultEditor();

} // namespace opener
