#pragma once

#include <QHash>
#include <QObject>
#include <QQmlEngine>

// Desktop notifications through the freedesktop D-Bus service (mako, dunst,
// swaync and friends all speak it).
class Notifier : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

public:
    explicit Notifier(QObject *parent = nullptr);

    // tag comes back in activated() when the notification is clicked
    Q_INVOKABLE void notify(const QString &summary, const QString &body, const QString &tag);

signals:
    void activated(const QString &tag);

private slots:
    void onActionInvoked(uint id, const QString &action);
    void onClosed(uint id, uint reason);

private:
    QHash<uint, QString> m_tags;
};
