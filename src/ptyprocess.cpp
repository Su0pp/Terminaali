#include "ptyprocess.h"

#include <QDir>
#include <QFileInfo>
#include <QSocketNotifier>
#include <QTimer>

#include <cerrno>
#include <csignal>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <pty.h>
#include <pwd.h>
#include <sys/ioctl.h>
#include <sys/wait.h>
#include <unistd.h>

Pty::Pty(QObject *parent)
    : QObject(parent)
{
}

Pty::~Pty()
{
    if (m_pid > 0 && !m_exited) {
        // Same as closing a real terminal: the session gets a hangup.
        ::kill(-m_pid, SIGHUP);
        ::kill(m_pid, SIGHUP);
    }
    if (m_fd >= 0)
        ::close(m_fd);
    if (m_pid > 0 && !m_exited)
        ::waitpid(m_pid, nullptr, WNOHANG);
}

QString Pty::userShell()
{
    const QByteArray env = qgetenv("SHELL");
    if (!env.isEmpty() && QFileInfo(QString::fromLocal8Bit(env)).isExecutable())
        return QString::fromLocal8Bit(env);
    if (const passwd *pw = ::getpwuid(::getuid()); pw && pw->pw_shell && *pw->pw_shell)
        return QString::fromLocal8Bit(pw->pw_shell);
    return QStringLiteral("/bin/sh");
}

bool Pty::start(const QString &program, const QStringList &args, const QString &workDir,
                int cols, int rows, const QList<QPair<QByteArray, QByteArray>> &extraEnv)
{
    const QString prog = program.isEmpty() ? userShell() : program;

    // Build everything the child needs before forking.
    QList<QByteArray> argBytes;
    argBytes << (program.isEmpty() ? QFileInfo(prog).fileName().toLocal8Bit()
                                   : prog.toLocal8Bit());
    for (const QString &a : args)
        argBytes << a.toLocal8Bit();
    std::vector<char *> argv;
    for (QByteArray &a : argBytes)
        argv.push_back(a.data());
    argv.push_back(nullptr);
    const QByteArray progBytes = prog.toLocal8Bit();
    const QByteArray dir = (workDir.isEmpty() ? QDir::homePath() : workDir).toLocal8Bit();

    winsize ws{};
    ws.ws_col = ushort(cols);
    ws.ws_row = ushort(rows);

    int fd = -1;
    const pid_t pid = ::forkpty(&fd, nullptr, nullptr, &ws);
    if (pid < 0)
        return false;

    if (pid == 0) {
        // Child: only async-signal-safe-ish work from here on.
        ::setenv("TERM", "xterm-256color", 1);
        ::setenv("COLORTERM", "truecolor", 1);
        ::setenv("TERM_PROGRAM", "Terminaali", 1);
        ::setenv("TERM_PROGRAM_VERSION", PROJECT_VERSION_STRING, 1);
        for (const auto &kv : extraEnv)
            ::setenv(kv.first.constData(), kv.second.constData(), 1);
        ::unsetenv("COLUMNS");
        ::unsetenv("LINES");
        if (::chdir(dir.constData()) != 0 && ::chdir("/") != 0)
            ::_exit(127);
        ::signal(SIGINT, SIG_DFL);
        ::signal(SIGQUIT, SIG_DFL);
        ::signal(SIGCHLD, SIG_DFL);
        ::signal(SIGPIPE, SIG_DFL);
        ::execvp(progBytes.constData(), argv.data());
        const char msg[] = "terminaali: could not start the program\r\n";
        (void)!::write(STDERR_FILENO, msg, sizeof msg - 1);
        ::_exit(127);
    }

    m_fd = fd;
    m_pid = pid;
    ::fcntl(m_fd, F_SETFD, FD_CLOEXEC);
    ::fcntl(m_fd, F_SETFL, ::fcntl(m_fd, F_GETFL) | O_NONBLOCK);

    m_readNotifier = new QSocketNotifier(m_fd, QSocketNotifier::Read, this);
    connect(m_readNotifier, &QSocketNotifier::activated, this, &Pty::onReadable);
    m_writeNotifier = new QSocketNotifier(m_fd, QSocketNotifier::Write, this);
    m_writeNotifier->setEnabled(false);
    connect(m_writeNotifier, &QSocketNotifier::activated, this, &Pty::onWritable);
    return true;
}

void Pty::onReadable()
{
    char buf[65536];
    // Read a few chunks per wakeup so a flood of output doesn't starve painting.
    for (int i = 0; i < 4; ++i) {
        const ssize_t n = ::read(m_fd, buf, sizeof buf);
        if (n > 0) {
            emit received(QByteArray(buf, int(n)));
            if (n < ssize_t(sizeof buf))
                return;
            continue;
        }
        if (n < 0 && (errno == EAGAIN || errno == EINTR))
            return;
        // EOF or EIO: every process on the terminal has let go of it.
        m_readNotifier->setEnabled(false);
        m_writeNotifier->setEnabled(false);
        reap();
        return;
    }
}

void Pty::reap()
{
    int status = 0;
    const pid_t r = ::waitpid(m_pid, &status, WNOHANG);
    if (r == 0) {
        // The shell closed the terminal but hasn't quite exited yet.
        QTimer::singleShot(20, this, &Pty::reap);
        return;
    }
    m_exited = true;
    int code = 0;
    if (r == m_pid) {
        if (WIFEXITED(status))
            code = WEXITSTATUS(status);
        else if (WIFSIGNALED(status))
            code = 128 + WTERMSIG(status);
    }
    emit finished(code);
}

void Pty::write(const char *data, size_t len)
{
    if (m_fd < 0 || m_exited || len == 0)
        return;
    if (!m_pending.isEmpty()) {
        m_pending.append(data, qsizetype(len));
        return;
    }
    const ssize_t n = ::write(m_fd, data, len);
    const size_t done = n > 0 ? size_t(n) : 0;
    if (done < len) {
        m_pending.append(data + done, qsizetype(len - done));
        m_writeNotifier->setEnabled(true);
    }
}

void Pty::onWritable()
{
    const ssize_t n = ::write(m_fd, m_pending.constData(), size_t(m_pending.size()));
    if (n > 0)
        m_pending.remove(0, qsizetype(n));
    if (m_pending.isEmpty())
        m_writeNotifier->setEnabled(false);
}

pid_t Pty::foregroundProcessGroup() const
{
    return m_fd >= 0 ? ::tcgetpgrp(m_fd) : -1;
}

void Pty::resize(int cols, int rows, int pixelWidth, int pixelHeight)
{
    if (m_fd < 0)
        return;
    winsize ws{};
    ws.ws_col = ushort(cols);
    ws.ws_row = ushort(rows);
    ws.ws_xpixel = ushort(pixelWidth);
    ws.ws_ypixel = ushort(pixelHeight);
    ::ioctl(m_fd, TIOCSWINSZ, &ws);
}
