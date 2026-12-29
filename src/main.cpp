#include "highlighter.h"
#include "keybindings.h"
#include "notestore.h"
#include "settings.h"
#include "singleinstance.h"

#include <QCommandLineParser>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QWindow>

int main(int argc, char *argv[]) {
    // Fast-path forwarding to an already-running instance before initializing
    // QGuiApplication / X11 / Wayland / platform themes when no CLI flags are present.
    bool hasFlag = false;
    for (int i = 1; i < argc; ++i) {
        if (argv[i][0] == '-') {
            hasFlag = true;
            break;
        }
    }
    if (!hasFlag) {
        QStringList fastFiles;
        fastFiles.reserve(argc - 1);
        for (int i = 1; i < argc; ++i) {
            const QFileInfo fi(QString::fromLocal8Bit(argv[i]));
            fastFiles.append(QDir::cleanPath(fi.absoluteFilePath()));
        }
        SingleInstance probe;
        if (probe.sendToRunningInstance(fastFiles)) {
            return 0;
        }
    }

    QGuiApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("DeskMD"));
    QCoreApplication::setApplicationVersion(QStringLiteral(DESKMD_VERSION));
    QCoreApplication::setOrganizationName(QStringLiteral("deskmd"));
    QGuiApplication::setDesktopFileName(QStringLiteral("deskmd"));

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("DeskMD — Lightweight live Markdown editor"));
    parser.addHelpOption();
    parser.addVersionOption();
    QCommandLineOption newWindowOpt(QStringLiteral("new-window"), QStringLiteral("Start a separate window instead of forwarding to an existing instance"));
    parser.addOption(newWindowOpt);
    parser.addPositionalArgument(QStringLiteral("files"), QStringLiteral("Markdown files to open"), QStringLiteral("[files...]"));
    parser.process(app);

    QStringList initialFiles;
    for (const auto &arg : parser.positionalArguments()) {
        const QFileInfo fi(arg);
        initialFiles.append(QDir::cleanPath(fi.absoluteFilePath()));
    }

    SingleInstance singleInstance;
    if (!parser.isSet(newWindowOpt)) {
        if (hasFlag && singleInstance.sendToRunningInstance(initialFiles)) {
            return 0;
        }
        singleInstance.listen();
    }

    app.setWindowIcon(QIcon(QStringLiteral(":/assets/deskmd.svg")));

    if (qEnvironmentVariableIsEmpty("QT_QUICK_CONTROLS_STYLE")) {
        QQuickStyle::setStyle(QStringLiteral("Fusion"));
    }

    AppSettings settings;
    NoteStore notes;
    Keybindings keybindings;

    notes.initialize(settings.notesDirectory(), initialFiles);
    QObject::connect(&settings, &AppSettings::notesDirectoryChanged, &notes, [&notes, &settings] {
        notes.setNotesDirectory(settings.notesDirectory());
    });

    qmlRegisterType<MarkdownHighlighter>("DeskMD", 1, 0, "MarkdownHighlighter");
    Q_INIT_RESOURCE(qmlcache_deskmd_qml);

    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("Settings"), &settings);
    engine.rootContext()->setContextProperty(QStringLiteral("Notes"), &notes);
    engine.rootContext()->setContextProperty(QStringLiteral("Keybindings"), &keybindings);
    engine.rootContext()->setContextProperty(QStringLiteral("AppVersion"), QStringLiteral(DESKMD_VERSION));

    const QUrl url(QStringLiteral("qrc:/qml/Main.qml"));
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreated, &app,
        [url](QObject *obj, const QUrl &objUrl) {
            if (!obj && url == objUrl) QCoreApplication::exit(-1);
        }, Qt::QueuedConnection);

    engine.load(url);
    if (engine.rootObjects().isEmpty()) return -1;

    QObject::connect(&singleInstance, &SingleInstance::activateRequested, &app, [&notes, &engine](const QStringList &files) {
        for (const auto &file : files) {
            notes.openFile(file);
        }
        for (auto *obj : engine.rootObjects()) {
            if (auto *win = qobject_cast<QWindow *>(obj)) {
                win->show();
                win->raise();
                win->requestActivate();
            }
        }
    });

    return app.exec();
}
