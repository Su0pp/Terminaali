#pragma once

#include <QObject>
#include <QStringList>
#include <sys/types.h>

class QSocketNotifier;

// Runs a program (the shell by default) on a pseudo-terminal and moves bytes
// between it and the terminal view.
class Pty : public QObject
{
    Q_OBJECT

public:
    explicit Pty(QObject *parent = nullptr);
    ~Pty() override;

    // program empty = the user's shell. Returns false if the fork failed.
    bool start(const QString &program, const QStringList &args, const QString &workDir,
               int cols, int rows, const QList<QPair<QByteArray, QByteArray>> &extraEnv = {});
    void write(const char *data, size_t len);
    void resize(int cols, int rows, int pixelWidth, int pixelHeight);
    bool isRunning() const { return m_pid > 0 && !m_exited; }
    pid_t pid() const { return m_pid; }
    pid_t foregroundProcessGroup() const;

    static QString userShell();

signals:
    void received(const QByteArray &data);
    void finished(int exitCode);

private:
    void onReadable();
    void onWritable();
    void reap();

    int m_fd = -1;
    pid_t m_pid = -1;
    bool m_exited = false;
    QSocketNotifier *m_readNotifier = nullptr;
    QSocketNotifier *m_writeNotifier = nullptr;
    QByteArray m_pending; // bytes the shell hasn't taken yet
};
