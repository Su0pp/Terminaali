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

public:
    explicit Config(QObject *parent = nullptr);

    Q_INVOKABLE QVariant value(const QString &key, const QVariant &fallback) const;
    Q_INVOKABLE void setValue(const QString &key, const QVariant &value);
    Q_INVOKABLE void reset();
    // Installed fonts where every character is the same width
    Q_INVOKABLE QStringList monospaceFamilies() const;
    Q_INVOKABLE QString userShell() const;
    // Give freed memory back to the system
    Q_INVOKABLE void trimMemory();

    QString path() const { return m_settings.fileName(); }
    QString qtVersion() const;
    QString version() const;

signals:
    void wasReset();

private:
    QSettings m_settings;
};
