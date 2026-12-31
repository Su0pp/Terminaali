#include "config.h"
#include "opener.h"
#include "ptyprocess.h"

#include <QJsonDocument>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFontDatabase>
#include <QSaveFile>
#include <QStandardPaths>

#ifdef __GLIBC__
#include <malloc.h>
#endif

Config::Config(QObject *parent)
    : QObject(parent)
    , m_settings(QStringLiteral("terminaali"), QStringLiteral("terminaali")) // ~/.config/terminaali/terminaali.conf
{
}

QVariant Config::value(const QString &key, const QVariant &fallback) const
{
    const QVariant v = m_settings.value(key, fallback);
    // INI files give everything back as text; match the type of the default
    if (fallback.isValid() && v.metaType() != fallback.metaType()) {
        QVariant c = v;
        if (fallback.typeId() == QMetaType::Bool)
            return v.toString() == QLatin1String("true");
        if (c.convert(fallback.metaType()))
            return c;
    }
    return v;
}

void Config::setValue(const QString &key, const QVariant &value)
{
    m_settings.setValue(key, value);
}

void Config::reset()
{
    m_settings.clear();
    m_settings.sync();
    emit wasReset();
}

QStringList Config::monospaceFamilies() const
{
    QStringList out;
    const QStringList families = QFontDatabase::families();
    for (const QString &f : families)
        if (QFontDatabase::isFixedPitch(f) && !QFontDatabase::isPrivateFamily(f))
            out << f;
    return out;
}

void Config::trimMemory()
{
#ifdef __GLIBC__
    malloc_trim(0);
#endif
}

QString Config::sessionPath() const
{
    QString state = qEnvironmentVariable("XDG_STATE_HOME");
    if (state.isEmpty())
        state = QDir::homePath() + QStringLiteral("/.local/state");
    return state + QStringLiteral("/terminaali/session.json");
}

// Written to a temporary file and renamed, so a crash mid-write can't leave half a file.
// Only you can read it: it may hold what was on screen.
static bool writeFile(const QString &path, const QString &text)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly))
        return false;
    file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    file.write(text.toUtf8());
    return file.commit();
}

static QString readFile(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
}

bool Config::saveSession(const QString &json) { return writeFile(sessionPath(), json); }
QString Config::loadSession() const { return readFile(sessionPath()); }

QString Config::layoutsPath() const
{
    return QFileInfo(m_settings.fileName()).absolutePath() + QStringLiteral("/layouts.json");
}

bool Config::saveLayouts(const QString &json)
{
    // One edited by hand into something unreadable is put aside, not written over
    const QString old = readFile(layoutsPath());
    if (!old.trimmed().isEmpty() && QJsonDocument::fromJson(old.toUtf8()).isNull()
        && !writeFile(layoutsPath() + QStringLiteral(".broken"), old))
        return false;
    return writeFile(layoutsPath(), json);
}

QString Config::loadLayouts() const { return readFile(layoutsPath()); }

bool Config::dirExists(const QString &path) const
{
    return !path.isEmpty() && QFileInfo(path).isDir();
}

QString Config::userShell() const { return Pty::userShell(); }
// Settings may come from another system: /usr/bin/fish is somewhere else on NixOS
QString Config::findShell(const QString &program) const
{
    const QString found = QStandardPaths::findExecutable(program);
    return found.isEmpty() ? QStandardPaths::findExecutable(QFileInfo(program).fileName()) : found;
}

QString Config::qtVersion() const { return QString::fromLatin1(qVersion()); }
QString Config::version() const { return QCoreApplication::applicationVersion(); }

QString Config::defaultEditor() const
{
    return opener::defaultEditor();
}

static QString expanded(const QString &path)
{
    return path.startsWith(QLatin1String("~/")) ? QDir::homePath() + path.mid(1) : path;
}

QString Config::writeText(const QString &path, const QString &text) const
{
    QSaveFile file(expanded(path));
    if (!file.open(QIODevice::WriteOnly))
        return file.errorString();
    file.write(text.toUtf8());
    return file.commit() ? QString() : file.errorString();
}

bool Config::fileExists(const QString &path) const
{
    return QFileInfo(expanded(path)).isFile();
}
