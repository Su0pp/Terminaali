#include "instance.h"

#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalSocket>
#include <QStandardPaths>

#include <cerrno>
#include <cstring>
#include <poll.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

Instance::Instance(QObject *parent)
    : QObject(parent)
{
    connect(&m_server, &QLocalServer::newConnection, this, &Instance::onConnection);
}

QString Instance::socketPath()
{
    QString dir = qEnvironmentVariable("XDG_RUNTIME_DIR");
    if (dir.isEmpty())
        dir = QDir::tempPath();
    // One per Wayland/X display, so separate sessions don't share windows
    QString display = qEnvironmentVariable("WAYLAND_DISPLAY");
    if (display.isEmpty())
        display = qEnvironmentVariable("DISPLAY");
    display.replace(QLatin1Char('/'), QLatin1Char('_'));
    return dir + QStringLiteral("/terminaali-") + (display.isEmpty() ? QStringLiteral("0") : display)
           + QStringLiteral(".sock");
}

bool Instance::forward(const QString &directory, const QStringList &command, bool quick, const QString &layout)
{
    const QByteArray path = socketPath().toLocal8Bit();
    sockaddr_un addr{};
    if (size_t(path.size()) >= sizeof addr.sun_path)
        return false;
    addr.sun_family = AF_UNIX;
    std::memcpy(addr.sun_path, path.constData(), size_t(path.size()));

    const int fd = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (fd < 0)
        return false;
    if (::connect(fd, reinterpret_cast<sockaddr *>(&addr), sizeof addr) != 0) {
        ::close(fd); // nobody listening (or a stale socket): we'll be the first
        return false;
    }

    QJsonObject msg;
    msg.insert(QStringLiteral("dir"), directory);
    msg.insert(QStringLiteral("command"), QJsonArray::fromStringList(command));
    if (quick)
        msg.insert(QStringLiteral("quick"), true);
    if (!layout.isEmpty())
        msg.insert(QStringLiteral("layout"), layout);
    // Lets the compositor give the new window focus (Wayland xdg-activation)
    const QString token = qEnvironmentVariable("XDG_ACTIVATION_TOKEN");
    if (!token.isEmpty())
        msg.insert(QStringLiteral("token"), token);
    const QByteArray line = QJsonDocument(msg).toJson(QJsonDocument::Compact) + '\n';

    bool ok = ::write(fd, line.constData(), size_t(line.size())) == line.size();
    if (ok) {
        // Wait (briefly) for "ok", so we only exit once the window is on its way
        pollfd p{fd, POLLIN, 0};
        char reply[8] = {};
        ok = ::poll(&p, 1, 3000) > 0 && ::read(fd, reply, sizeof reply - 1) > 0
             && std::strncmp(reply, "ok", 2) == 0;
    }
    ::close(fd);
    return ok;
}

bool Instance::listen()
{
    const QString path = socketPath();
    m_server.setSocketOptions(QLocalServer::UserAccessOption);
    if (m_server.listen(path))
        return true;
    // A socket left behind by a Terminaali that crashed: forward() couldn't connect to it,
    // so it's safe to replace.
    QLocalServer::removeServer(path);
    return m_server.listen(path);
}

void Instance::onConnection()
{
    while (QLocalSocket *socket = m_server.nextPendingConnection()) {
        connect(socket, &QLocalSocket::disconnected, socket, &QObject::deleteLater);
        connect(socket, &QLocalSocket::readyRead, this, [this, socket] {
            if (!socket->canReadLine())
                return;
            const QJsonObject msg = QJsonDocument::fromJson(socket->readLine()).object();
            const QStringList command = msg.value(QStringLiteral("command")).toVariant().toStringList();
            const QString token = msg.value(QStringLiteral("token")).toString();
            if (!token.isEmpty())
                qputenv("XDG_ACTIVATION_TOKEN", token.toUtf8());
            if (msg.value(QStringLiteral("quick")).toBool())
                emit quickToggleRequested(msg.value(QStringLiteral("dir")).toString());
            else if (const QString layout = msg.value(QStringLiteral("layout")).toString(); !layout.isEmpty())
                emit layoutRequested(layout, msg.value(QStringLiteral("dir")).toString());
            else
                emit windowRequested(msg.value(QStringLiteral("dir")).toString(), command.value(0), command.mid(1));
            socket->write("ok\n");
            socket->flush();
            socket->disconnectFromServer();
        });
    }
}
