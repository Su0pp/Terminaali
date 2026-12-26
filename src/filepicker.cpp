#include "filepicker.h"

#include <QCoreApplication>
#include <QFile>
#include <QUrl>
#ifdef TERMINAALI_HAVE_DBUS
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#endif

FilePicker::FilePicker(QObject *parent)
    : QObject(parent)
{
}

#ifdef TERMINAALI_HAVE_DBUS
static QString service() { return QStringLiteral("org.freedesktop.portal.Desktop"); }
static QString requestInterface() { return QStringLiteral("org.freedesktop.portal.Request"); }

void FilePicker::listen(const QString &path)
{
    if (path == m_request)
        return;
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!m_request.isEmpty())
        bus.disconnect(service(), m_request, requestInterface(), QStringLiteral("Response"), this,
                       SLOT(onResponse(uint, QVariantMap)));
    m_request = path;
    if (!path.isEmpty())
        bus.connect(service(), path, requestInterface(), QStringLiteral("Response"), this,
                    SLOT(onResponse(uint, QVariantMap)));
}

int FilePicker::save(const QString &title, const QString &folder, const QString &name)
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (m_waiting) { // only one at a time: the new one takes over
        bus.asyncCall(QDBusMessage::createMethodCall(service(), m_request, requestInterface(), QStringLiteral("Close")));
        m_waiting = false;
        emit cancelled(m_serial);
    }
    const int serial = ++m_serial;
    if (!bus.isConnected()) {
        QMetaObject::invokeMethod(this, [this, serial] { emit unavailable(serial); }, Qt::QueuedConnection);
        return serial;
    }

    // The answer is a signal on a path both sides can work out beforehand, so listening can
    // start before asking
    const QString token = QStringLiteral("terminaali%1_%2").arg(QCoreApplication::applicationPid()).arg(serial);
    QString sender = bus.baseService().mid(1);
    sender.replace(QLatin1Char('.'), QLatin1Char('_'));
    m_waiting = true;
    listen(QStringLiteral("/org/freedesktop/portal/desktop/request/%1/%2").arg(sender, token));

    QVariantMap options{{QStringLiteral("handle_token"), token}, {QStringLiteral("current_name"), name}};
    if (!folder.isEmpty())
        options.insert(QStringLiteral("current_folder"), QByteArray(QFile::encodeName(folder) + '\0'));
    QDBusMessage call = QDBusMessage::createMethodCall(service(), QStringLiteral("/org/freedesktop/portal/desktop"),
                                                       QStringLiteral("org.freedesktop.portal.FileChooser"),
                                                       QStringLiteral("SaveFile"));
    call << QString() << title << options;
    auto *watcher = new QDBusPendingCallWatcher(bus.asyncCall(call), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, serial](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        if (serial != m_serial || !m_waiting)
            return; // replaced, or answered already
        const QDBusPendingReply<QDBusObjectPath> reply = *w;
        if (reply.isError()) {
            m_waiting = false;
            listen(QString());
            emit unavailable(serial);
            return;
        }
        listen(reply.value().path()); // old portals choose their own path
    });
    return serial;
}

void FilePicker::onResponse(uint code, const QVariantMap &results)
{
    if (!m_waiting)
        return;
    m_waiting = false;
    listen(QString());
    const QUrl url(results.value(QStringLiteral("uris")).toStringList().value(0));
    if (code == 0 && url.isLocalFile())
        emit picked(m_serial, url.toLocalFile());
    else if (code <= 1)
        emit cancelled(m_serial);
    else
        emit unavailable(m_serial); // the picker broke down
}
#else
int FilePicker::save(const QString &, const QString &, const QString &)
{
    const int serial = ++m_serial;
    QMetaObject::invokeMethod(this, [this, serial] { emit unavailable(serial); }, Qt::QueuedConnection);
    return serial;
}
void FilePicker::listen(const QString &) {}
void FilePicker::onResponse(uint, const QVariantMap &) {}
#endif
