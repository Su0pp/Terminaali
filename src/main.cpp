#include <QCommandLineParser>
#include <QDir>
#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QTimer>

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("terminaali"));
    app.setApplicationDisplayName(QStringLiteral("Terminaali"));
    app.setApplicationVersion(QStringLiteral(PROJECT_VERSION_STRING));
    app.setDesktopFileName(QStringLiteral("terminaali"));
    // The installed icon if the theme has it, else the built-in copy (needs qt6-svg)
    app.setWindowIcon(QIcon::fromTheme(QStringLiteral("terminaali"),
                                       QIcon(QStringLiteral(":/data/terminaali.svg"))));

    // Everything after -e is the command to run instead of the shell.
    QStringList args = app.arguments();
    QStringList command;
    if (const int i = args.indexOf(QStringLiteral("-e")); i > 0) {
        command = args.mid(i + 1);
        args = args.mid(0, i);
    }

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("A Tokyo Night terminal"));
    parser.addHelpOption();
    parser.addVersionOption();
    QCommandLineOption workDir({QStringLiteral("d"), QStringLiteral("working-directory")},
                               QStringLiteral("Start in <dir>."), QStringLiteral("dir"));
    parser.addOption(workDir);
    parser.addOption(QCommandLineOption(QStringLiteral("e"),
                                       QStringLiteral("Run <command...> instead of the shell.")));
    parser.process(args);

    QString dir = parser.value(workDir);
    if (dir.isEmpty()) {
        // Launched from another terminal or a file manager: start where we were started.
        // Launched from the desktop (cwd is / or home): start at home.
        const QString cwd = QDir::currentPath();
        dir = (cwd == QStringLiteral("/")) ? QDir::homePath() : cwd;
    }

    QQmlApplicationEngine engine;
    // Interface files live inside the binary; make sure Qt looks there once installed.
    engine.addImportPath(QStringLiteral("qrc:/"));
    engine.setInitialProperties({
        {QStringLiteral("startProgram"), command.value(0)},
        {QStringLiteral("startArguments"), command.mid(1)},
        {QStringLiteral("startDirectory"), QDir(dir).absolutePath()},
        {QStringLiteral("homeDirectory"), QDir::homePath()},
    });
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app,
                     [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    engine.loadFromModule("Terminaali", "Main");
#else
    engine.load(QUrl(QStringLiteral("qrc:/Terminaali/qml/Main.qml")));
#endif

    // For testing: TERMINAALI_SNAPSHOT=file.png saves a picture of the window and quits.
    const QString snapshot = qEnvironmentVariable("TERMINAALI_SNAPSHOT");
    if (!snapshot.isEmpty() && !engine.rootObjects().isEmpty()) {
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        const int delay = qEnvironmentVariableIntValue("TERMINAALI_SNAPSHOT_DELAY");
        QTimer::singleShot(delay > 0 ? delay : 2500, window, [window, snapshot] {
            window->grabWindow().save(snapshot);
            QCoreApplication::quit();
        });
    }
    return app.exec();
}
