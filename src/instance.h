#pragma once

#include <QLocalServer>
#include <QObject>
#include <QStringList>

// One process for all windows. The first Terminaali listens on a socket in the runtime
// folder; later launches hand their request (folder, command) to it and exit, so every
// window shares one process and one set of libraries.
class Instance : public QObject
{
    Q_OBJECT

public:
    explicit Instance(QObject *parent = nullptr);

    static QString socketPath();
    // Ask a running Terminaali to open a window. True if it did; false if none is running.
    // Called before QGuiApplication exists, so it uses a plain socket.
    static bool forward(const QString &directory, const QStringList &command, bool quick = false,
                        const QString &layout = QString());

    // Become the Terminaali that later launches talk to
    bool listen();

signals:
    void windowRequested(const QString &directory, const QString &program, const QStringList &arguments);
    void layoutRequested(const QString &name, const QString &directory); // terminaali --layout
    void quickToggleRequested(const QString &directory); // terminaali --quick

private:
    void onConnection();
    QLocalServer m_server;
};
