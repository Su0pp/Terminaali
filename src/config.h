#pragma once

#include <QObject>
#include <QQmlEngine>
#include <QSettings>
#include <QStringList>
#include <QVariant>

// Settings, kept in ~/.config/terminaali/terminaali.conf
class Config : public QObject
{
    Q_OBJECT

    Q_PROPERTY(QString path READ path CONSTANT)
    Q_PROPERTY(QString qtVersion READ qtVersion CONSTANT)
    Q_PROPERTY(QString version READ version CONSTANT)
    Q_PROPERTY(QString layoutsFile READ layoutsPath CONSTANT)
    Q_PROPERTY(QString sessionFile READ sessionPath CONSTANT)

public:
    explicit Config(QObject *parent = nullptr);

    Q_INVOKABLE QVariant value(const QString &key, const QVariant &fallback) const;
    Q_INVOKABLE void setValue(const QString &key, const QVariant &value);
    void remove(const QString &key) { m_settings.remove(key); } // back to the default
    Q_INVOKABLE void reset();
    // Installed fonts where every character is the same width
    Q_INVOKABLE QStringList monospaceFamilies() const;
    Q_INVOKABLE QString findShell(const QString &program) const; // where it is now, or "" if it's gone
    Q_INVOKABLE QString userShell() const;
    Q_INVOKABLE QString defaultEditor() const; // what opens files at a line when none was chosen
    // Give freed memory back to the system
    Q_INVOKABLE void trimMemory();

    // The saved session (windows, tabs, panes) in ~/.local/state/terminaali/session.json
    Q_INVOKABLE bool saveSession(const QString &json);
    Q_INVOKABLE QString loadSession() const;
    Q_INVOKABLE bool dirExists(const QString &path) const;
    QString sessionPath() const;
    // Writes a text file wherever you chose; returns what went wrong, or ""
    Q_INVOKABLE QString writeText(const QString &path, const QString &text) const;
    Q_INVOKABLE bool fileExists(const QString &path) const;
    // Saved layouts (Layouts.qml) in ~/.config/terminaali/layouts.json
    Q_INVOKABLE bool saveLayouts(const QString &json);
    Q_INVOKABLE QString loadLayouts() const;
    QString layoutsPath() const;

    QString path() const { return m_settings.fileName(); }
    QString qtVersion() const;
    QString version() const;

signals:
    void wasReset();
    // The system asked Terminaali to quit (logout, shutdown, kill): save what's open now
    void terminating();

private:
    QSettings m_settings;
};
