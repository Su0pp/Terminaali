#include <QCommandLineParser>
#include <QDir>
#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QSGRendererInterface>
#include <QSettings>
#include <QTimer>

#include "colorscheme.h"
#include "config.h"
#include "filepicker.h"
#include "instance.h"
#include "quickpanel.h"
#include "shortcuts.h"
#include "terminalview.h"

#include <QFile>
#include <QFileInfo>
#include <QSocketNotifier>
#include <QStandardPaths>

#include <csignal>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>

// --help and --version answer without opening a window, so they also work over SSH
static bool onlyAskingForInfo(int argc, char *argv[])
{
    for (int i = 1; i < argc; ++i) {
        const QByteArray a(argv[i]);
        if (a == "-e")
            return false; // the rest belongs to the command
        if (a == "-h" || a == "--help" || a == "-?" || a == "-v" || a == "--version")
            return true;
    }
    return false;
}

// Write the shell integration scripts where shells can find them:
//   ~/.local/share/terminaali/shell-integration/fish/vendor_conf.d/terminaali.fish
//     (fish loads this by itself, since every shell started in Terminaali gets this folder
//     on XDG_DATA_DIRS)
//   ~/.local/share/terminaali/shell-integration/terminaali.bash, terminaali.zsh
//     (bash and zsh users source these from their rc file)
static QString installShellIntegration()
{
    const QString base = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)
                         + QStringLiteral("/terminaali/shell-integration");
    const struct { const char *from; const char *to; } files[] = {
        {":/data/shell-integration/terminaali.fish", "/fish/vendor_conf.d/terminaali.fish"},
        {":/data/shell-integration/terminaali.bash", "/terminaali.bash"},
        {":/data/shell-integration/terminaali.zsh", "/terminaali.zsh"},
    };
    for (const auto &f : files) {
        QFile in(QString::fromLatin1(f.from));
        if (!in.open(QIODevice::ReadOnly))
            return QString();
        const QByteArray content = in.readAll();
        const QString path = base + QString::fromLatin1(f.to);
        QFile existing(path);
        if (existing.open(QIODevice::ReadOnly) && existing.readAll() == content)
            continue; // already up to date
        existing.close();
        QDir().mkpath(QFileInfo(path).absolutePath());
        QFile out(path);
        if (!out.open(QIODevice::WriteOnly | QIODevice::Truncate) || out.write(content) != content.size())
            return QString();
    }
    return base;
}

// The folder and command a launch asks for, read straight from argv so a second launch
// can hand them to the running Terminaali before starting any GUI.
struct Request
{
    QString directory;
    QStringList command; // after -e
    bool newProcess = false;
    bool quick = false; // --quick: show or hide the drop-down quick terminal
    QString layout; // --layout: a saved set of tabs and panes to open
    bool plain = true; // no folder or command given: a start that may restore the last session
};

static Request readRequest(int argc, char *argv[])
{
    Request r;
    for (int i = 1; i < argc; ++i) {
        const QString a = QString::fromLocal8Bit(argv[i]);
        if (a == QLatin1String("-e")) {
            for (int j = i + 1; j < argc; ++j)
                r.command << QString::fromLocal8Bit(argv[j]);
            break;
        }
        if (a == QLatin1String("--new-process")) {
            r.newProcess = true;
            continue;
        }
        if (a == QLatin1String("--quick")) {
            r.quick = true;
            r.plain = false;
            continue;
        }
        if ((a == QLatin1String("-d") || a == QLatin1String("--working-directory")) && i + 1 < argc)
            r.directory = QString::fromLocal8Bit(argv[++i]);
        else if (a.startsWith(QLatin1String("--working-directory=")))
            r.directory = a.mid(20);
        else if (a == QLatin1String("--layout") && i + 1 < argc)
            r.layout = QString::fromLocal8Bit(argv[++i]);
        else if (a.startsWith(QLatin1String("--layout=")))
            r.layout = a.mid(9);
        else
            continue;
        r.plain = false; // a folder was asked for
    }
    if (!r.command.isEmpty())
        r.plain = false;
    if (r.directory.isEmpty()) {
        // Launched from another terminal or a file manager: start where we were started.
        // Launched from the desktop (cwd is /): start at home.
        const QString cwd = QDir::currentPath();
        r.directory = (cwd == QStringLiteral("/")) ? QDir::homePath() : cwd;
    }
    r.directory = QDir(r.directory).absolutePath();
    return r;
}

static void addOptions(QCommandLineParser &parser)
{
    parser.setApplicationDescription(QStringLiteral("A Tokyo Night terminal"));
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addOption(QCommandLineOption({QStringLiteral("d"), QStringLiteral("working-directory")},
                                        QStringLiteral("Start in <dir>."), QStringLiteral("dir")));
    parser.addOption(QCommandLineOption(QStringLiteral("e"),
                                        QStringLiteral("Run <command...> instead of the shell.")));
    parser.addOption(QCommandLineOption(QStringLiteral("layout"),
                                        QStringLiteral("Open the saved layout <name>."), QStringLiteral("name")));
    parser.addOption(QCommandLineOption(QStringLiteral("quick"),
                                        QStringLiteral("Show or hide the drop-down quick terminal (bind this to a key).")));
    parser.addOption(QCommandLineOption(QStringLiteral("new-process"),
                                        QStringLiteral("Open in a process of its own, not in the running Terminaali.")));
}

int main(int argc, char *argv[])
{
    if (onlyAskingForInfo(argc, argv)) {
        QCoreApplication app(argc, argv);
        app.setApplicationName(QStringLiteral("terminaali"));
        app.setApplicationVersion(QStringLiteral(PROJECT_VERSION_STRING));
        QCommandLineParser parser;
        addOptions(parser);
        parser.process(app); // prints and exits
        return 0;
    }

    const Request request = readRequest(argc, argv);
    const QSettings prefs(QStringLiteral("terminaali"), QStringLiteral("terminaali"));

    // One process for all windows: if a Terminaali is running, it opens the window.
    const bool single = prefs.value(QStringLiteral("singleInstance"), true).toBool()
                        && !request.newProcess && qEnvironmentVariableIsEmpty("TERMINAALI_SNAPSHOT");
    if (single && Instance::forward(request.directory, request.command, request.quick, request.layout))
        return 0;

    // See-through backgrounds (Settings → Background opacity) need an alpha channel
    QQuickWindow::setDefaultAlphaBuffer(true);
    // Settings → Drawing: the CPU renderer skips loading the GPU driver, which saves about
    // 100 MB; a terminal redraws rarely, so it costs little. (QT_QUICK_BACKEND still wins.)
    if (prefs.value(QStringLiteral("renderer")).toString() == QLatin1String("software")
        && qEnvironmentVariableIsEmpty("QT_QUICK_BACKEND"))
        QQuickWindow::setGraphicsApi(QSGRendererInterface::Software);

    // Where the build says parts of Qt are; the first folder named ends up first
    auto folders = [](const char *list) {
        QStringList l = QString::fromUtf8(list).split(QLatin1Char(':'), Qt::SkipEmptyParts);
        std::reverse(l.begin(), l.end()); // each one added goes in front of the others
        return l;
    };
    for (const QString &folder : folders(TERMINAALI_QT_PLUGINS))
        QCoreApplication::addLibraryPath(folder);

    QGuiApplication app(argc, argv);
    // App.qml decides when to quit: the quick terminal keeps Terminaali running while
    // hidden, even with no other windows open
    app.setQuitOnLastWindowClosed(false);
    app.setApplicationName(QStringLiteral("terminaali"));
    app.setApplicationDisplayName(QStringLiteral("Terminaali"));
    app.setApplicationVersion(QStringLiteral(PROJECT_VERSION_STRING));
    app.setDesktopFileName(QStringLiteral("terminaali"));
    // The installed icon if the theme has it, else the built-in copy (needs qt6-svg)
    app.setWindowIcon(QIcon::fromTheme(QStringLiteral("terminaali"),
                                       QIcon(QStringLiteral(":/data/terminaali.svg"))));

    // Check the options properly (unknown ones get a message)
    {
        QStringList args = app.arguments();
        if (const int i = args.indexOf(QStringLiteral("-e")); i > 0)
            args = args.mid(0, i);
        QCommandLineParser parser;
        addOptions(parser);
        parser.process(args);
    }

    TerminalView::setShellIntegrationDir(installShellIntegration());

    // Later launches talk to this one. The one that does also owns the saved session;
    // a --new-process Terminaali leaves it alone.
    Instance instance;
    const bool primary = single ? instance.listen() : !request.newProcess;

    // Shared with the theme and settings; their own module so Theme.qml needn't import Terminaali
    ColorScheme scheme; // wallpaper colours, the same engine as Kansio, Kuva, Mittari and Muistio
    Config config;
    qmlRegisterSingletonInstance("TerminaaliCore", 1, 0, "ColorScheme", &scheme);
    qmlRegisterSingletonInstance("TerminaaliCore", 1, 0, "Config", &config);
    Shortcuts shortcuts(&config);
    qmlRegisterSingletonInstance("TerminaaliCore", 1, 0, "Shortcuts", &shortcuts);
    qmlRegisterSingletonInstance("TerminaaliCore", 1, 0, "Instance", &instance);
    FilePicker filePicker;
    qmlRegisterSingletonInstance("TerminaaliCore", 1, 0, "FilePicker", &filePicker);
    QuickPanel quickPanel;
    qmlRegisterSingletonInstance("TerminaaliCore", 1, 0, "QuickPanel", &quickPanel);

    QQmlApplicationEngine engine;
    // Interface files live inside the binary; make sure Qt looks there once installed.
    for (const QString &folder : folders(TERMINAALI_QML_MODULES))
        engine.addImportPath(folder);
    engine.addImportPath(QStringLiteral("qrc:/"));
    engine.setInitialProperties({
        {QStringLiteral("startProgram"), request.command.value(0)},
        {QStringLiteral("startArguments"), request.command.mid(1)},
        {QStringLiteral("startDirectory"), request.directory},
        {QStringLiteral("homeDirectory"), QDir::homePath()},
        {QStringLiteral("primary"), primary},
        {QStringLiteral("plainStart"), request.plain},
        {QStringLiteral("startQuick"), request.quick},
        {QStringLiteral("startLayout"), request.layout},
    });

    // Logout, shutdown or `kill`: save the session, then go
    static int signalPipe[2];
    if (::socketpair(AF_UNIX, SOCK_STREAM, 0, signalPipe) == 0) {
        struct sigaction sa{};
        sa.sa_handler = [](int) { char c = 1; (void)!::write(signalPipe[0], &c, 1); };
        ::sigemptyset(&sa.sa_mask);
        ::sigaction(SIGTERM, &sa, nullptr);
        ::sigaction(SIGHUP, &sa, nullptr);
        auto *notifier = new QSocketNotifier(signalPipe[1], QSocketNotifier::Read, &app);
        QObject::connect(notifier, &QSocketNotifier::activated, &app, [&config] {
            char c;
            (void)!::read(signalPipe[1], &c, 1);
            emit config.terminating(); // App.qml saves here, before we leave
            QCoreApplication::exit(0);
        });
    }
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app,
                     [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    engine.loadFromModule("Terminaali", "App");
#else
    engine.load(QUrl(QStringLiteral("qrc:/Terminaali/qml/App.qml")));
#endif

    // For testing: TERMINAALI_SNAPSHOT=file.png saves a picture of the first window and quits.
    // With TERMINAALI_SNAPSHOT_PAGE=settings (or history) it opens that first.
    const QString snapshot = qEnvironmentVariable("TERMINAALI_SNAPSHOT");
    if (!snapshot.isEmpty()) {
        const int delay = qEnvironmentVariableIntValue("TERMINAALI_SNAPSHOT_DELAY");
        if (qEnvironmentVariableIsSet("TERMINAALI_SNAPSHOT_PAGE"))
            QTimer::singleShot(500, &app, [] {
                for (QWindow *w : QGuiApplication::topLevelWindows())
                    if (w->isVisible() && QMetaObject::invokeMethod(w, "showPage", Q_ARG(QString, qEnvironmentVariable("TERMINAALI_SNAPSHOT_PAGE"))))
                        break;
            });
        QTimer::singleShot(delay > 0 ? delay : 2500, &app, [snapshot] {
            for (QWindow *w : QGuiApplication::topLevelWindows())
                if (auto *qw = qobject_cast<QQuickWindow *>(w); qw && qw->isVisible()) {
                    qw->grabWindow().save(snapshot);
                    break;
                }
            QCoreApplication::exit(0); // not quit(): that would ask the windows, which may say no
        });
    }
    return app.exec();
}
