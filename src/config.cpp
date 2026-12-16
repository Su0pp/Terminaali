#include "config.h"
#include "ptyprocess.h"

#include <QCoreApplication>
#include <QFontDatabase>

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

QString Config::userShell() const { return Pty::userShell(); }
QString Config::qtVersion() const { return QString::fromLatin1(qVersion()); }
QString Config::version() const { return QCoreApplication::applicationVersion(); }
