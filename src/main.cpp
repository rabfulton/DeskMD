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
    QGuiApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("DeskMD"));
    QCoreApplication::setApplicationVersion(QStringLiteral(DESKMD_VERSION));
    QCoreApplication::setOrganizationName(QStringLiteral("deskmd"));
    QGuiApplication::setDesktopFileName(QStringLiteral("deskmd"));
    app.setWindowIcon(QIcon(QStringLiteral(":/assets/deskmd.svg")));

    if (qEnvironmentVariableIsEmpty("QT_QUICK_CONTROLS_STYLE")) {
        QQuickStyle::setStyle(QStringLiteral("Fusion"));
    }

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
    if (!parser.isSet(newWindowOpt) && singleInstance.sendToRunningInstance(initialFiles)) {
        return 0;
    }
    if (!parser.isSet(newWindowOpt)) {
        singleInstance.listen();
    }

    AppSettings settings;
    NoteStore notes;
    Keybindings keybindings;

    notes.initialize(settings.notesDirectory());
    QObject::connect(&settings, &AppSettings::notesDirectoryChanged, &notes, [&notes, &settings] {
        notes.setNotesDirectory(settings.notesDirectory());
    });
    for (const auto &file : initialFiles) {
        notes.openFile(file);
    }

    qmlRegisterType<MarkdownHighlighter>("DeskMD", 1, 0, "MarkdownHighlighter");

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
