#include "notifier.h"

#ifdef TERMINAALI_HAVE_DBUS
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#endif

namespace {
const char *const kService = "org.freedesktop.Notifications";
const char *const kPath = "/org/freedesktop/Notifications";
}

Notifier::Notifier(QObject *parent)
    : QObject(parent)
{
#ifdef TERMINAALI_HAVE_DBUS
    QDBusConnection bus = QDBusConnection::sessionBus();
    bus.connect(QString::fromLatin1(kService), QString::fromLatin1(kPath), QString::fromLatin1(kService),
                QStringLiteral("ActionInvoked"), this, SLOT(onActionInvoked(uint, QString)));
    bus.connect(QString::fromLatin1(kService), QString::fromLatin1(kPath), QString::fromLatin1(kService),
                QStringLiteral("NotificationClosed"), this, SLOT(onClosed(uint, uint)));
#endif
}

void Notifier::notify(const QString &summary, const QString &body, const QString &tag)
{
#ifdef TERMINAALI_HAVE_DBUS
    QVariantMap hints;
    hints.insert(QStringLiteral("desktop-entry"), QStringLiteral("terminaali"));
    hints.insert(QStringLiteral("urgency"), QVariant::fromValue(uchar(1)));
    // A plain method call: works even if the notification daemon starts on demand
    QDBusMessage msg = QDBusMessage::createMethodCall(QString::fromLatin1(kService), QString::fromLatin1(kPath),
                                                      QString::fromLatin1(kService), QStringLiteral("Notify"));
    msg << QStringLiteral("Terminaali") << uint(0) << QStringLiteral("terminaali") << summary << body
        << QStringList{QStringLiteral("default"), QStringLiteral("Show")} << hints << int(-1);
    const QDBusPendingCall call = QDBusConnection::sessionBus().asyncCall(msg);
    auto *watcher = new QDBusPendingCallWatcher(call, this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, tag](QDBusPendingCallWatcher *w) {
        const QDBusPendingReply<uint> reply = *w;
        if (reply.isValid())
            m_tags.insert(reply.value(), tag);
        w->deleteLater();
    });
#else
    Q_UNUSED(summary);
    Q_UNUSED(body);
    Q_UNUSED(tag);
#endif
}

void Notifier::onActionInvoked(uint id, const QString &action)
{
    Q_UNUSED(action); // "default" (clicking it) or our "Show" button: both bring the tab up
    const auto it = m_tags.constFind(id);
    if (it != m_tags.cend())
        emit activated(*it);
}

void Notifier::onClosed(uint id, uint reason)
{
    Q_UNUSED(reason);
    m_tags.remove(id);
}
