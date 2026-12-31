#include "highlighter.h"
#include "keybindings.h"
#include "noteeditor.h"
#include "notestore.h"
#include "settings.h"

#include <QAbstractTextDocumentLayout>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QMetaProperty>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickTextDocument>
#include <QQuickWindow>
#include <QSaveFile>
#include <QScreen>
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextLayout>

class BackendTest : public QObject {
    Q_OBJECT
    QTemporaryDir m_settingsDir;

    static void write(const QString &path, const QByteArray &bytes) {
        QVERIFY(QDir().mkpath(QFileInfo(path).absolutePath()));
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(bytes), bytes.size());
    }
    static void writeTestPng(const QString &path, int w = 240, int h = 120) {
        QVERIFY(QDir().mkpath(QFileInfo(path).absolutePath()));
        QImage img(w, h, QImage::Format_ARGB32);
        img.fill(Qt::blue);
        QVERIFY(img.save(path, "PNG"));
    }
    static void replaceText(NoteStore &store, const QString &text) {
        QVERIFY(store.document());
        QTextCursor cursor(store.document());
        cursor.select(QTextCursor::Document);
        cursor.insertText(text);
    }
    static QByteArray read(const QString &path) {
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly)) return {};
        return file.readAll();
    }
    static QTextCharFormat styleAt(const QTextDocument &document, int position) {
        const auto block = document.findBlock(position);
        for (const auto &range : block.layout()->formats())
            if (position - block.position() >= range.start && position - block.position() < range.start + range.length)
                return range.format;
        return {};
    }
    static QString visibleText(const QTextDocument &document) {
        const auto text = document.toPlainText();
        QString visible;
        for (int i = 0; i < text.size(); ++i) {
            const auto style = styleAt(document, i);
            if (!style.hasProperty(QTextFormat::ForegroundBrush) || style.foreground().color().alpha() != 0)
                visible += text[i];
        }
        return visible;
    }

private slots:
    void initTestCase() {
        qmlRegisterType<MarkdownHighlighter>("DeskMD", 1, 0, "MarkdownHighlighter");
        Q_INIT_RESOURCE(qmlcache_deskmd_qml);
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, m_settingsDir.path());
    }

    void init() {
        // Clear session/settings between tests so each test starts clean.
        QDir dir(m_settingsDir.path() + "/deskmd");
        if (dir.exists()) dir.removeRecursively();
    }

    void defaultNotesDirectoryUsesDocumentsDeskMD() {
        AppSettings settings;
        QVERIFY(settings.defaultNotesDirectory().endsWith("/DeskMD"));
        QVERIFY(!settings.defaultNotesDirectory().contains("/.local/"));
        QCOMPARE(settings.notesDirectory(), settings.defaultNotesDirectory());
        QVERIFY(!settings.loadRemoteImages());
        QVERIFY(settings.sidebarVisible());
    }

    void windowRestoresNormalSizeAndMaximizedState() {
        const QSize size(641, 475);
        {
            AppSettings settings;
            QWindow window;
            settings.restoreWindow(&window);
            window.resize(size);
            settings.saveWindow(&window);
        }
        {
            AppSettings settings;
            QWindow window;
            settings.restoreWindow(&window);
            QCOMPARE(window.size(), size);
            window.setWindowState(Qt::WindowMaximized);
            window.resize(window.screen()->availableSize());
            settings.saveWindow(&window);
        }
        AppSettings settings;
        QWindow window;
        settings.restoreWindow(&window);
        QCOMPARE(window.windowState(), Qt::WindowMaximized);
        QCOMPARE(window.size(), size);
    }

    void windowFitsCurrentScreenAfterMonitorChange() {
        QSettings stored(QSettings::IniFormat, QSettings::UserScope, "deskmd", "settings");
        stored.setValue("windowWidth", 30000);
        stored.setValue("windowHeight", 20000);
        const QPoint disconnected(32000, 32000);
        stored.setValue("windowFramePosition", disconnected);
        stored.setValue("windowFrameExtra", QSize(2, 25));
        AppSettings settings;
        QWindow window;
        window.setMinimumSize(QSize(560, 400));
        settings.restoreWindow(&window);
        QVERIFY(window.size().width() <= window.screen()->availableSize().width());
        QVERIFY(window.size().height() <= window.screen()->availableSize().height());
        QVERIFY(window.framePosition() != disconnected);

        stored.setValue("windowWidth", 1);
        stored.setValue("windowHeight", -1);
        QWindow small;
        small.setMinimumSize(window.minimumSize());
        settings.restoreWindow(&small);
        QCOMPARE(small.size(), small.minimumSize());
    }

    void remembersOpenExternalFilesAcrossRestartsUntilClosed() {
        QTemporaryDir dir;
        const QString notesDir = dir.filePath("Notes");
        const QString projA = dir.filePath("projectA/README.md");
        const QString projB = dir.filePath("projectB/docs/guide.md");
        write(projA, "# Project A\n\nDetails for A");
        write(projB, "# Guide B\n\nDetails for B");

        {
            NoteStore store;
            QVERIFY(store.initialize(notesDir));
            QCOMPARE(store.notes().size(), 1);
            QCOMPARE(store.openFiles().size(), 0);

            QVERIFY(store.openFile(projA));
            QVERIFY(store.currentIsExternal());
            QCOMPARE(store.currentTitle(), "Project A");
            QVERIFY(store.openFile(projB));
            QCOMPARE(store.openFiles().size(), 2);
            QCOMPARE(store.currentPath(), projB);
            replaceText(store, "# Guide B\n\nEdited externally tracked");
            QVERIFY(store.save());
        }

        // Reopen in fresh instance: both unclosed external files remain in sidebar and active file is restored.
        {
            NoteStore reopened;
            QVERIFY(reopened.initialize(notesDir));
            QCOMPARE(reopened.openFiles().size(), 2);
            QCOMPARE(reopened.currentPath(), projB);
            QCOMPARE(reopened.text(), "# Guide B\n\nEdited externally tracked");
            // External files cannot be deleted via deleteNote.
            QVERIFY(!reopened.deleteNote(projB));
            QVERIFY(QFileInfo::exists(projB));
            // Explicitly closing removes it from session without deleting disk file.
            QVERIFY(reopened.closeOpenFile(projB));
            QCOMPARE(reopened.openFiles().size(), 1);
            QVERIFY(QFileInfo::exists(projB));
        }

        // Third launch confirms closed file stayed closed, while projA stayed open.
        {
            NoteStore third;
            QVERIFY(third.initialize(notesDir));
            QCOMPARE(third.openFiles().size(), 1);
            QCOMPARE(third.openFiles().first().toMap()["path"].toString(), projA);
        }
    }

    void switchingNotesDirectoryPreservesOpenExternalFiles() {
        QTemporaryDir dir;
        const QString dirA = dir.filePath("NotesA");
        const QString dirB = dir.filePath("NotesB");
        const QString ext = dir.filePath("repo/README.md");
        write(dirA + "/first.md", "# Note A");
        write(dirB + "/second.md", "# Note B");
        write(ext, "# Repo Readme");

        NoteStore store;
        QVERIFY(store.initialize(dirA));
        QVERIFY(store.openFile(ext));
        QCOMPARE(store.openFiles().size(), 1);
        QVERIFY(store.setNotesDirectory(dirB));
        QCOMPARE(store.directory(), dirB);
        QCOMPARE(store.openFiles().size(), 1);
        QCOMPARE(store.notes().size(), 1);
        // Untouched entries are identified by filename until opened.
        QCOMPARE(store.notes().first().toMap()["title"].toString(), "second");
        QVERIFY(store.selectPath(dirB + "/second.md"));
        QCOMPARE(store.notes().first().toMap()["title"].toString(), "Note B");
    }

    void renameDeleteAndFilterNotes() {
        QTemporaryDir dir;
        const QString notesDir = dir.filePath("DeskMD");
        NoteStore store;
        QVERIFY(store.initialize(notesDir));
        const QString firstPath = store.currentPath();
        replaceText(store, "# Architecture Ideas\n\nQt 6 desktop notes");
        QVERIFY(store.save());

        QVERIFY(store.renameNote(firstPath, "architecture"));
        QCOMPARE(store.currentName(), "architecture.md");
        QVERIFY(QFileInfo::exists(notesDir + "/architecture.md"));
        QVERIFY(!QFileInfo::exists(firstPath));

        QVERIFY(store.newNote("Shopping List"));
        QCOMPARE(store.notes().size(), 2);
        QCOMPARE(store.currentTitle(), "Shopping List");

        store.setFilterText("Architecture");
        QCOMPARE(store.notes().size(), 1);
        QCOMPARE(store.notes().first().toMap()["name"].toString(), "architecture.md");
        store.setFilterText("");
        QCOMPARE(store.notes().size(), 2);

        const QString toDelete = store.currentPath();
        QVERIFY(store.deleteNote(toDelete));
        QVERIFY(!QFileInfo::exists(toDelete));
        QVERIFY(QFileInfo::exists(notesDir + "/.trash/" + QFileInfo(toDelete).fileName()));
        QCOMPARE(store.notes().size(), 1);
    }

    void externalConflictCanReloadOrOverwrite() {
        QTemporaryDir dir;
        const QString path = dir.filePath("note.md");
        write(path, "original");
        NoteStore store;
        QVERIFY(store.initialize(dir.path()));
        replaceText(store, "local edit");
        write(path, "external edit");
        QVERIFY(!store.save());
        QVERIFY(store.hasConflict());
        QCOMPARE(read(path), "external edit");

        QVERIFY(store.overwriteConflict());
        QVERIFY(!store.hasConflict());
        QCOMPARE(read(path), "local edit");

        replaceText(store, "another local edit");
        write(path, "external wins");
        QVERIFY(!store.save());
        QVERIFY(store.hasConflict());
        QVERIFY(store.reloadConflict());
        QVERIFY(!store.hasConflict());
        QCOMPARE(store.text(), "external wins");
    }

    void invalidUtf8IsNeverRewritten() {
        QTemporaryDir dir;
        const QString path = dir.filePath("invalid.md");
        const QByteArray invalid("\xff\xfe\x80", 3);
        write(path, invalid);
        NoteStore store;
        QVERIFY(!store.initialize(dir.path()));
        QVERIFY(!store.ready());
        QCOMPARE(read(path), invalid);
    }

    void inlineImagesResolveReserveSpaceAndKeepUndoClean() {
        QTemporaryDir dir;
        writeTestPng(dir.filePath("assets/my pic.png"), 400, 200);

        QTextDocument doc;
        doc.setTextWidth(600);
        const QString source = "# Title\n\n![Demo](assets/my%20pic.png)\n\nAfter image";
        doc.setPlainText(source);

        MarkdownHighlighter renderer;
        renderer.setDocument(&doc);
        renderer.setDocumentDirectory(dir.path());
        renderer.setEditorWidth(600);
        // Put cursor on line 0 so the image line is inactive (rendered as image).
        renderer.setCursorPosition(0);
        renderer.rehighlight();

        QCOMPARE(doc.toPlainText(), source);
        QVERIFY(!doc.isUndoAvailable());

        const auto decos = renderer.decorations();
        QCOMPARE(decos.size(), 1);
        const auto img = decos.first().toMap();
        QCOMPARE(img["kind"].toString(), "image");
        QCOMPARE(img["alt"].toString(), "Demo");
        QCOMPARE(img["displayWidth"].toInt(), 400);
        QCOMPARE(img["displayHeight"].toInt(), 200);
        QVERIFY(!img["missing"].toBool());
        QVERIFY(!img["blocked"].toBool());
        QVERIFY(img["url"].toString().startsWith("file://"));

        // Moving cursor onto the image line reveals raw syntax for live editing.
        renderer.setCursorPosition(source.indexOf("![Demo]"));
        QCOMPARE(renderer.decorations().size(), 0);
        QVERIFY(visibleText(doc).contains("![Demo](assets/my%20pic.png)"));

        // Remote images are blocked by default until enabled.
        doc.setPlainText("![Remote](https://example.com/pic.png)\n\nText");
        renderer.setCursorPosition(doc.toPlainText().size());
        renderer.rehighlight();
        QCOMPARE(renderer.decorations().size(), 1);
        QVERIFY(renderer.decorations().first().toMap()["blocked"].toBool());
    }

    void importImageCopiesExternalAndLinksRelativeInsideDocDir() {
        QTemporaryDir dir;
        const QString notesDir = dir.filePath("DeskMD");
        const QString externalImg = dir.filePath("downloads/photo.png");
        writeTestPng(externalImg, 100, 100);

        NoteStore store;
        QVERIFY(store.initialize(notesDir));

        const QString md1 = store.importImage(externalImg);
        QCOMPARE(md1, "![photo](assets/photo.png)");
        QVERIFY(QFileInfo::exists(notesDir + "/assets/photo.png"));

        // Importing an image already inside the doc folder links it directly without duplicating.
        const QString md2 = store.importImage(notesDir + "/assets/photo.png");
        QCOMPARE(md2, "![photo](assets/photo.png)");
        QVERIFY(!QFileInfo::exists(notesDir + "/assets/photo_2.png"));
    }

    void formattingActionsAreUndoableInOneStep() {
        QTextDocument doc;
        doc.setPlainText("hello world");
        MarkdownHighlighter renderer;
        renderer.setDocument(&doc);

        const auto bold = renderer.toggleWrap(0, 5, "**");
        QCOMPARE(doc.toPlainText(), "**hello** world");
        QCOMPARE(bold["start"].toInt(), 2);
        QCOMPARE(bold["end"].toInt(), 7);
        // Toggling again unwraps cleanly.
        renderer.toggleWrap(bold["start"].toInt(), bold["end"].toInt(), "**");
        QCOMPARE(doc.toPlainText(), "hello world");
        doc.undo();
        QCOMPARE(doc.toPlainText(), "**hello** world");
        doc.undo();
        QCOMPARE(doc.toPlainText(), "hello world");

        const int pos = renderer.cycleHeading(0);
        QCOMPARE(doc.toPlainText(), "# hello world");
        QCOMPARE(pos, 2);
        renderer.cycleHeading(pos);
        QCOMPARE(doc.toPlainText(), "## hello world");
        renderer.setHeadingLevel(pos, 0);
        QCOMPARE(doc.toPlainText(), "hello world");

        renderer.toggleLinePrefix(0, 5, "- [ ] ");
        QCOMPARE(doc.toPlainText(), "- [ ] hello world");
        renderer.toggleLinePrefix(0, 5, "- [ ] ");
        QCOMPARE(doc.toPlainText(), "hello world");

        const auto link = renderer.insertLink(0, 5);
        QCOMPARE(doc.toPlainText(), "[hello](https://) world");
        QCOMPARE(link["start"].toInt(), 8);
        QCOMPARE(link["end"].toInt(), 16);
    }

    void findAndReplaceWorksCleanly() {
        QTextDocument doc;
        doc.setPlainText("Alpha beta alpha ALPHA");
        MarkdownHighlighter renderer;
        renderer.setDocument(&doc);
        renderer.setSearchQuery("alpha");
        QCOMPARE(renderer.searchMatchCount(), 3);

        const auto first = renderer.findNext(0);
        QVERIFY(first["found"].toBool());
        QCOMPARE(first["start"].toInt(), 0);
        const auto second = renderer.findNext(-1);
        QCOMPARE(second["start"].toInt(), 11);

        renderer.replaceCurrent("gamma");
        QCOMPARE(doc.toPlainText(), "Alpha beta gamma ALPHA");

        renderer.setSearchCaseSensitive(true);
        renderer.setSearchQuery("Alpha");
        QCOMPARE(renderer.searchMatchCount(), 1);
        QCOMPARE(renderer.replaceAll("Delta"), 1);
        QCOMPARE(doc.toPlainText(), "Delta beta gamma ALPHA");
        doc.undo();
        QCOMPARE(doc.toPlainText(), "Alpha beta gamma ALPHA");
    }

    void codeScannerWorksWithoutGLibAndHandlesUnicode() {
        QTextDocument doc;
        const QString source = "```c\n/*\nint ignored;\n*/\nint value; // return\n\"📝\"; int unicode;\n```\n";
        doc.setPlainText(source);
        MarkdownHighlighter renderer;
        renderer.setDocument(&doc);
        renderer.rehighlight();
        QCOMPARE(styleAt(doc, source.indexOf("int ignored")).fontWeight(), int(QFont::Normal));
        QCOMPARE(styleAt(doc, source.indexOf("int value")).fontWeight(), int(QFont::Bold));
        QCOMPARE(styleAt(doc, source.indexOf("return")).fontWeight(), int(QFont::Normal));
        QCOMPARE(styleAt(doc, source.indexOf("int unicode")).fontWeight(), int(QFont::Bold));
    }

    void tasksAndListsContinueAndToggle() {
        QTextDocument doc;
        const QString source = "- [ ] Buy milk\n- [x] Done task";
        doc.setPlainText(source);
        MarkdownHighlighter renderer;
        renderer.setDocument(&doc);
        renderer.rehighlight();
        QCOMPARE(renderer.decorations().size(), 2);
        QVERIFY(renderer.toggleTask(0));
        QVERIFY(doc.toPlainText().startsWith("- [x] Buy milk"));
        doc.undo();
        QCOMPARE(doc.toPlainText(), source);
    }

    void keybindingsCreateDefaultsAndValidate() {
        QTemporaryDir dir;
        const QString path = dir.filePath("shortcuts.ini");
        Keybindings keys(path);
        QVERIFY(QFile::exists(path));
        QVERIFY(keys.error().isEmpty());
        QVERIFY(keys.matches("bold", Qt::Key_B, Qt::ControlModifier));
        QVERIFY(keys.matches("find", Qt::Key_F, Qt::ControlModifier));
        QVERIFY(keys.matches("toggle_sidebar", Qt::Key_Backslash, Qt::ControlModifier));
    }

    void liveQmlTypingPreservesOrderAndStylesMarkdown() {
        QTemporaryDir dir;
        AppSettings settings;
        settings.setNotesDirectory(dir.filePath("DeskMD"));
        NoteStore notes;
        QVERIFY(notes.initialize(settings.notesDirectory()));
        Keybindings keybindings(dir.filePath("shortcuts.ini"));

        QQmlApplicationEngine engine;
        engine.rootContext()->setContextProperty("Settings", &settings);
        engine.rootContext()->setContextProperty("Notes", &notes);
        engine.rootContext()->setContextProperty("Keybindings", &keybindings);
        engine.rootContext()->setContextProperty("AppVersion", "test");
        engine.load(QUrl("qrc:/qml/Main.qml"));
        QVERIFY(!engine.rootObjects().isEmpty());

        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QVERIFY(window != nullptr);
        window->requestActivate();
        QCoreApplication::processEvents();

        auto *editor = window->findChild<QQuickItem *>("noteEditor");
        QVERIFY(editor != nullptr);
        editor->forceActiveFocus();
        QCoreApplication::processEvents();

        auto sendText = [window](const QString &str) {
            for (const QChar ch : str) {
                const int key = ch == QLatin1Char('\n') ? int(Qt::Key_Return) : int(ch.toUpper().unicode());
                const QString text = ch == QLatin1Char('\n') ? QStringLiteral("\r") : QString(ch);
                QKeyEvent press(QEvent::KeyPress, key, Qt::NoModifier, text);
                QKeyEvent release(QEvent::KeyRelease, key, Qt::NoModifier, text);
                QCoreApplication::sendEvent(window, &press);
                QCoreApplication::sendEvent(window, &release);
                QCoreApplication::processEvents();
            }
        };

        sendText("# test");

        QCOMPARE(editor->property("text").toString(), QString("# test"));
        QCOMPARE(editor->property("cursorPosition").toInt(), 6);
        QCOMPARE(notes.text(), QString("# test"));

        auto *quickDoc = editor->property("textDocument").value<QQuickTextDocument *>();
        QVERIFY(quickDoc != nullptr);
        QTextDocument *doc = quickDoc->textDocument();
        QVERIFY(doc != nullptr);

        // Verify "# " is hidden and "test" is bold + enlarged heading style with zero phantom indent!
        QCOMPARE(visibleText(*doc), QString("test"));
        const auto headingStyle = styleAt(*doc, 2);
        QCOMPARE(headingStyle.fontWeight(), int(QFont::Bold));
        QVERIFY(headingStyle.property(QTextFormat::FontPixelSize).toDouble() > settings.fontSize());
        doc->documentLayout()->documentSize();
        const auto line0 = doc->firstBlock().layout()->lineAt(0);
        QVERIFY(line0.isValid());
        QVERIFY2(qAbs(line0.cursorToX(2) - line0.cursorToX(0)) < 0.5,
            qPrintable(QStringLiteral("Heading still indented by %1px").arg(line0.cursorToX(2) - line0.cursorToX(0))));

        sendText("\n**bold**");

        QCOMPARE(editor->property("text").toString(), QString("# test\n**bold**"));
        QCOMPARE(notes.text(), QString("# test\n**bold**"));
        QCOMPARE(styleAt(*doc, 9).fontWeight(), int(QFont::Bold));
        QCOMPARE(visibleText(*doc), QString("test\nbold"));
    }

    void markdownTablesRenderImagesAndCoalesceDecorations() {
        QTemporaryDir dir;
        writeTestPng(dir.filePath("video/showcase.jpg"), 1280, 720);
        writeTestPng(dir.filePath("video/showcase2.png"), 1152, 720);
        writeTestPng(dir.filePath("screenshots/a.png"), 1440, 900);
        writeTestPng(dir.filePath("screenshots/b.png"), 1440, 900);

        const QString source =
            "# Gallery\n\n"
            "| [![Video 1](video/showcase.jpg)](https://youtu.be/1) | [![Video 2](video/showcase2.png)](https://youtu.be/2) |\n"
            "| :---: | :---: |\n\n"
            "| One | Two |\n"
            "| :---: | :---: |\n"
            "| ![A](screenshots/a.png) | ![B](screenshots/b.png) |\n";

        QTextDocument doc;
        MarkdownHighlighter renderer;
        QSignalSpy spy(&renderer, &MarkdownHighlighter::decorationsChanged);
        renderer.setDocument(&doc);
        renderer.setDocumentDirectory(dir.path());
        renderer.setEditorWidth(800);
        renderer.setCursorPosition(0);

        QElapsedTimer timer;
        timer.start();
        doc.setPlainText(source);
        renderer.rehighlight();
        QCoreApplication::processEvents();
        QVERIFY2(timer.elapsed() < 200, qPrintable(QStringLiteral("Highlighting took %1ms").arg(timer.elapsed())));
        // Coalesced: should emit decorationsChanged at most once for the whole document, not once per line!
        QVERIFY2(spy.count() == 1, qPrintable(QStringLiteral("decorationsChanged fired %1 times").arg(spy.count())));

        const auto decos = renderer.decorations();
        // Table 1 has 1 visible row (2 linked images), Table 2 has 2 visible rows (header + 2 images).
        QCOMPARE(decos.size(), 3);
        const auto row0 = decos[0].toMap();
        QCOMPARE(row0["kind"].toString(), QString("tableRow"));
        const auto row0Cells = row0["cells"].toList();
        QCOMPARE(row0Cells.size(), 2);
        QCOMPARE(row0Cells[0].toMap()["kind"].toString(), QString("image"));
        QCOMPARE(row0Cells[0].toMap()["href"].toString(), QString("https://youtu.be/1"));
        QVERIFY(!row0Cells[0].toMap()["missing"].toBool());
        QVERIFY(row0Cells[0].toMap()["displayWidth"].toInt() > 100);
        QCOMPARE(row0Cells[1].toMap()["href"].toString(), QString("https://youtu.be/2"));
        QVERIFY(!row0Cells[1].toMap()["missing"].toBool());

        const auto galleryImgRow = decos[2].toMap();
        const auto galleryCells = galleryImgRow["cells"].toList();
        QCOMPARE(galleryCells.size(), 2);
        QCOMPARE(galleryCells[0].toMap()["kind"].toString(), QString("image"));
        QCOMPARE(galleryCells[1].toMap()["kind"].toString(), QString("image"));
        QVERIFY(!galleryCells[0].toMap()["missing"].toBool());
        QVERIFY(!galleryCells[1].toMap()["missing"].toBool());

        // Moving cursor onto a table row switches that table into editable raw Markdown.
        renderer.setCursorPosition(source.indexOf("| [![Video 1]"));
        QCoreApplication::processEvents();
        QCOMPARE(renderer.decorations().size(), 2); // Only Table 2 remains rendered; Table 1 is raw editable.
    }

    void largeReadmeHighlightsFastWithSingleDecorationFlush() {
        QTemporaryDir dir;
        writeTestPng(dir.filePath("screenshots/shot.png"), 1412, 802);
        QString source = "# Big README\n\n![Shot](screenshots/shot.png)\n\n";
        for (int i = 0; i < 180; ++i) {
            source += QStringLiteral("- Bullet item %1 with **bold** and `code` and [link](https://example.com)\n").arg(i);
        }

        QTextDocument doc;
        MarkdownHighlighter renderer;
        QSignalSpy spy(&renderer, &MarkdownHighlighter::decorationsChanged);
        renderer.setDocument(&doc);
        renderer.setDocumentDirectory(dir.path());
        renderer.setEditorWidth(800);
        renderer.setCursorPosition(0);

        QElapsedTimer timer;
        timer.start();
        doc.setPlainText(source);
        renderer.rehighlight();
        QCoreApplication::processEvents();
        const qint64 elapsed = timer.elapsed();
        QVERIFY2(elapsed < 150, qPrintable(QStringLiteral("200-line README took %1ms").arg(elapsed)));
        QVERIFY2(spy.count() == 1, qPrintable(QStringLiteral("Expected 1 decorationsChanged, got %1").arg(spy.count())));
        // Moving cursor between plain lines must not trigger decorationsChanged at all!
        spy.clear();
        renderer.setCursorPosition(source.indexOf("Bullet item 10"));
        QCoreApplication::processEvents();
        renderer.setCursorPosition(source.indexOf("Bullet item 20"));
        QCoreApplication::processEvents();
        QCOMPARE(spy.count(), 0);
    }

    void softWrappedParagraphsReflowWithoutMutatingUntouchedSource() {
        const QString raw =
            "# Title\n\n"
            "First line of a\n"
            "hard-wrapped paragraph\n"
            "that should reflow.\n\n"
            "Line with hard break  \n"
            "stays on next line.\n\n"
            "- Bullet one\n"
            "- Bullet two\n\n"
            "```c\n"
            "int a = 1;\n"
            "int b = 2;\n"
            "```\n";

        const QString folded = NoteEditor::foldSoftBreaks(raw);
        QCOMPARE(folded.size(), raw.size());
        QVERIFY(folded.contains("First line of a hard-wrapped paragraph that should reflow.\n\n"));
        QVERIFY(folded.contains("Line with hard break  \nstays on next line."));
        QVERIFY(folded.contains("- Bullet one\n- Bullet two"));
        QVERIFY(folded.contains("int a = 1;\nint b = 2;"));

        // Verify live QML editor shows reflowed paragraph while preserving disk newlines on untouched lines.
        QTemporaryDir dir;
        const QString filePath = dir.filePath("wrapped.md");
        write(filePath, raw.toUtf8());

        AppSettings settings;
        settings.setNotesDirectory(dir.filePath("Notes"));
        NoteStore notes;
        QVERIFY(notes.initialize(settings.notesDirectory()));
        QVERIFY(notes.openFile(filePath));
        Keybindings keybindings(dir.filePath("shortcuts.ini"));

        QQmlApplicationEngine engine;
        engine.rootContext()->setContextProperty("Settings", &settings);
        engine.rootContext()->setContextProperty("Notes", &notes);
        engine.rootContext()->setContextProperty("Keybindings", &keybindings);
        engine.rootContext()->setContextProperty("AppVersion", "test");
        engine.load(QUrl("qrc:/qml/Main.qml"));
        QVERIFY(!engine.rootObjects().isEmpty());

        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        auto *editor = window->findChild<QQuickItem *>("noteEditor");
        QVERIFY(editor != nullptr);
        QCoreApplication::processEvents();

        // View shows reflowed paragraph, document is still clean (not dirty).
        QVERIFY(editor->property("text").toString().contains("First line of a hard-wrapped paragraph that should reflow."));
        QVERIFY(!notes.dirty());

        // Edit the title in the view: untouched soft-wrap newlines remain preserved on disk!
        editor->forceActiveFocus();
        editor->setProperty("cursorPosition", 7); // after "# Title"
        QKeyEvent press(QEvent::KeyPress, Qt::Key_Exclam, Qt::NoModifier, "!");
        QKeyEvent release(QEvent::KeyRelease, Qt::Key_Exclam, Qt::NoModifier, "!");
        QCoreApplication::sendEvent(window, &press);
        QCoreApplication::sendEvent(window, &release);
        QCoreApplication::processEvents();

        QVERIFY(notes.save());
        const QString saved = QString::fromUtf8(read(filePath));
        QVERIFY(saved.startsWith("# Title!\n\n"));
        QVERIFY(saved.contains("First line of a\nhard-wrapped paragraph\nthat should reflow."));
    }

    void listItemsRetainHangingIndentAcrossWrappedLines() {
        QTextDocument doc;
        QFont f = doc.defaultFont();
        f.setPixelSize(15);
        doc.setDefaultFont(f);
        doc.setTextWidth(240);
        doc.setPlainText(
            "- A bullet list item that is long enough to wrap onto a second line cleanly\n"
            "  - A nested bullet item that is indented further and wraps cleanly too\n"
            "- [ ] A task list item that is also long enough to wrap onto a second line\n"
            "1. A numbered list item that is long enough to wrap onto a second line cleanly"
        );

        MarkdownHighlighter renderer;
        renderer.setDocument(&doc);
        renderer.setFontSize(15);
        renderer.rehighlight();
        QCoreApplication::processEvents();

        QVERIFY(!doc.isUndoAvailable());
        doc.documentLayout()->documentSize();

        // Block 0: top-level bullet
        const auto b0 = doc.findBlockByNumber(0);
        QVERIFY(b0.blockFormat().leftMargin() >= 18.0);
        QVERIFY(b0.layout()->lineCount() >= 2);
        QVERIFY(qAbs(b0.layout()->lineAt(1).x() - b0.layout()->lineAt(0).x()) < 0.5);

        // Block 1: nested bullet has larger indent than top-level bullet
        const auto b1 = doc.findBlockByNumber(1);
        QVERIFY(b1.blockFormat().leftMargin() > b0.blockFormat().leftMargin());
        QVERIFY(b1.layout()->lineCount() >= 2);
        QVERIFY(qAbs(b1.layout()->lineAt(1).x() - b1.layout()->lineAt(0).x()) < 0.5);

        // Block 2: task item has room for checkbox and aligns wrapped lines
        const auto b2 = doc.findBlockByNumber(2);
        QVERIFY(b2.blockFormat().leftMargin() >= 22.0);
        QVERIFY(b2.layout()->lineCount() >= 2);
        QVERIFY(qAbs(b2.layout()->lineAt(1).x() - b2.layout()->lineAt(0).x()) < 0.5);

        // Block 3: numbered list aligns wrapped line 1 under text after "1. "
        const auto b3 = doc.findBlockByNumber(3);
        QVERIFY(b3.blockFormat().leftMargin() > 10.0);
        QVERIFY(qAbs(b3.blockFormat().textIndent() + b3.blockFormat().leftMargin()) < 0.5);
        QVERIFY(b3.layout()->lineCount() >= 2);
        const qreal numTextX = b3.layout()->lineAt(0).x() + b3.layout()->lineAt(0).cursorToX(3);
        QVERIFY(qAbs(b3.layout()->lineAt(1).x() - numTextX) < 1.0);
    }

    void nestedListsIndentOutdentAndRenderLevels() {
        QTextDocument doc;
        QFont f = doc.defaultFont();
        f.setPixelSize(15);
        doc.setDefaultFont(f);
        doc.setTextWidth(320);
        doc.setPlainText(
            "- Level 0\n"
            "  * Level 1\n"
            "    + Level 2\n"
            "  - [ ] Nested task\n"
            "  1. Nested numbered item"
        );

        MarkdownHighlighter renderer;
        renderer.setDocument(&doc);
        renderer.setFontSize(15);
        renderer.rehighlight();
        QCoreApplication::processEvents();

        const auto bullets = renderer.bullets();
        QCOMPARE(bullets.size(), 3);
        QCOMPARE(bullets[0].toMap()["level"].toInt(), 0);
        QCOMPARE(bullets[1].toMap()["level"].toInt(), 1);
        QCOMPARE(bullets[2].toMap()["level"].toInt(), 2);
        QVERIFY(bullets[1].toMap()["indent"].toDouble() >= 18.0);
        QVERIFY(bullets[2].toMap()["indent"].toDouble() > bullets[1].toMap()["indent"].toDouble());

        const auto b0 = doc.findBlockByNumber(0);
        const auto b1 = doc.findBlockByNumber(1);
        const auto b2 = doc.findBlockByNumber(2);
        const auto b3 = doc.findBlockByNumber(3);
        const auto b4 = doc.findBlockByNumber(4);
        QVERIFY(b1.blockFormat().leftMargin() >= b0.blockFormat().leftMargin() + 18.0);
        QVERIFY(b2.blockFormat().leftMargin() >= b1.blockFormat().leftMargin() + 18.0);
        QVERIFY(b3.blockFormat().leftMargin() >= 40.0);
        QVERIFY(b4.blockFormat().leftMargin() >= 30.0);

        // Tab indents a list item by 2 spaces; Shift+Tab outdents it back.
        const int line0Pos = b0.position() + 4;
        const int afterTab = renderer.editKey(line0Pos, line0Pos, line0Pos, Qt::Key_Tab, Qt::NoModifier);
        QCOMPARE(afterTab, line0Pos + 2);
        QVERIFY(doc.findBlockByNumber(0).text().startsWith("  - Level 0"));

        const int afterBacktab = renderer.editKey(afterTab, afterTab, afterTab, Qt::Key_Backtab, Qt::ShiftModifier);
        QCOMPARE(afterBacktab, line0Pos);
        QVERIFY(doc.findBlockByNumber(0).text().startsWith("- Level 0"));

        // Enter on an empty nested bullet outdents by one level instead of deleting everything.
        QTextDocument listDoc;
        listDoc.setPlainText("  - ");
        MarkdownHighlighter listHl;
        listHl.setDocument(&listDoc);
        listHl.rehighlight();
        const int p = listHl.editKey(4, 4, 4, Qt::Key_Return, Qt::NoModifier);
        QCOMPARE(listDoc.toPlainText(), QString("- "));
        QCOMPARE(p, 2);
        // Second Enter at level 0 clears the list marker.
        listHl.rehighlight();
        listHl.editKey(2, 2, 2, Qt::Key_Return, Qt::NoModifier);
        QCOMPARE(listDoc.toPlainText(), QString(""));
    }

    void internalAnchorsAndRelativeMarkdownLinksResolve() {
        QTemporaryDir dir;
        const QString readme = dir.filePath("README.md");
        const QString docFile = dir.filePath("docs/My Guide.md");
        const QString imgFile = dir.filePath("assets/pic.png");
        write(readme, "# Project\n\nSee [Guide](docs/My%20Guide.md#deep-dive)\n");
        write(docFile, "# Guide\n\n## Deep Dive\n\nDetails\n");
        writeTestPng(imgFile, 100, 100);

        NoteStore store;
        QVERIFY(store.initialize(dir.filePath("Notes")));
        QVERIFY(store.openFile(readme));

        // Same-document anchor
        const auto anchor = store.resolveLink("#build-on-linux");
        QCOMPARE(anchor["kind"].toString(), QString("anchor"));
        QCOMPARE(anchor["fragment"].toString(), QString("build-on-linux"));

        // Relative Markdown link with %20 and #fragment
        const auto relMd = store.resolveLink("docs/My%20Guide.md#deep-dive");
        QCOMPARE(relMd["kind"].toString(), QString("markdown"));
        QCOMPARE(relMd["path"].toString(), docFile);
        QCOMPARE(relMd["fragment"].toString(), QString("deep-dive"));

        // Relative non-Markdown file opens via file:// externally
        const auto relImg = store.resolveLink("assets/pic.png");
        QCOMPARE(relImg["kind"].toString(), QString("external"));
        QVERIFY(relImg["url"].toString().startsWith("file://"));

        // External web links
        const auto web = store.resolveLink("https://example.com/docs");
        QCOMPARE(web["kind"].toString(), QString("external"));
        QCOMPARE(web["url"].toString(), QString("https://example.com/docs"));

        // Heading slug matching (including duplicates, punctuation, and ignoring fenced code blocks)
        QTextDocument doc;
        doc.setPlainText(
            "# Build on Linux\n\n"
            "```md\n# Fake Heading\n```\n\n"
            "## **Setup** & Usage\n\n"
            "## Notes\n\n"
            "## Notes\n"
        );
        MarkdownHighlighter hl;
        hl.setDocument(&doc);
        hl.rehighlight();
        QCOMPARE(hl.anchorPosition("#build-on-linux"), 0);
        QCOMPARE(hl.anchorPosition("fake-heading"), -1);
        QCOMPARE(hl.anchorPosition("setup--usage"), doc.toPlainText().indexOf("## **Setup**"));
        const int firstNotes = doc.toPlainText().indexOf("## Notes");
        const int secondNotes = doc.toPlainText().lastIndexOf("## Notes");
        QCOMPARE(hl.anchorPosition("notes"), firstNotes);
        QCOMPARE(hl.anchorPosition("notes-1"), secondNotes);
        QCOMPARE(hl.anchorPosition("#"), 0);
    }

    void multipleInlineLinksAndMidLineUrlsRenderCleanly() {
        QTextDocument doc;
        const QString line1 = "[Soundscapes](docs/SOUNDSCAPES.md) · [CLI, Remote Control API & Screensavers](docs/CLI_AND_API.md)";
        const QString line2 = "See [packaging](packaging/README.md) and https://example.com and digital_fish_tank with _italic_";
        doc.setPlainText(line1 + "\n" + line2);

        MarkdownHighlighter hl;
        hl.setDocument(&doc);
        hl.rehighlight();

        QCOMPARE(visibleText(doc),
            QString("Soundscapes · CLI, Remote Control API & Screensavers\n"
                    "See packaging and https://example.com and digital_fish_tank with italic"));
        QCOMPARE(hl.linkAt(line1.indexOf("Soundscapes")), QString("docs/SOUNDSCAPES.md"));
        QCOMPARE(hl.linkAt(line1.indexOf("CLI, Remote")), QString("docs/CLI_AND_API.md"));
        const int line2Start = line1.size() + 1;
        QCOMPARE(hl.linkAt(line2Start + line2.indexOf("packaging")), QString("packaging/README.md"));
        QCOMPARE(hl.linkAt(line2Start + line2.indexOf("https://example.com")), QString("https://example.com"));
        // Intraword underscores must not italicize "fish"
        QVERIFY(!styleAt(doc, line2Start + line2.indexOf("fish")).fontItalic());
        QVERIFY(styleAt(doc, line2Start + line2.indexOf("italic")).fontItalic());
    }

    void missingExternalFilesCloseCleanlyAndClearError() {
        QTemporaryDir dir;
        const QString notesDir = dir.filePath("Notes");
        const QString oldRepoReadme = dir.filePath("old-folder/README.md");
        const QString otherMissing = dir.filePath("other-old/README.md");
        write(oldRepoReadme, "# Old Repo");
        write(otherMissing, "# Other Old");

        {
            NoteStore store;
            QVERIFY(store.initialize(notesDir));
            QVERIFY(store.openFile(oldRepoReadme));
            QVERIFY(store.openFile(otherMissing));
            QCOMPARE(store.openFiles().size(), 2);
        }

        // Simulate renaming/deleting both external folders before next launch.
        QVERIFY(QDir(dir.filePath("old-folder")).removeRecursively());
        QVERIFY(QDir(dir.filePath("other-old")).removeRecursively());

        NoteStore reopened;
        QVERIFY(reopened.initialize(notesDir));
        QCOMPARE(reopened.openFiles().size(), 2);
        QVERIFY(reopened.openFiles()[0].toMap()["missing"].toBool());
        QVERIFY(reopened.openFiles()[1].toMap()["missing"].toBool());

        // Clicking a missing entry reports an error, then closing it removes it cleanly and clears the error.
        QVERIFY(!reopened.selectPath(oldRepoReadme));
        QVERIFY(!reopened.error().isEmpty());
        QVERIFY(reopened.closeOpenFile(oldRepoReadme, true));
        QVERIFY(reopened.error().isEmpty());
        QCOMPARE(reopened.openFiles().size(), 1);
        QVERIFY(reopened.closeOpenFile(otherMissing, true));
        QCOMPARE(reopened.openFiles().size(), 0);
        QVERIFY(reopened.ready());
    }

    void perFileRawModeShowsPlainTextAndPersistsWhileTracked() {
        QTemporaryDir dir;
        const QString notesDir = dir.filePath("Notes");
        const QString extFile = dir.filePath("repo/README.md");
        const QString rawContent = "# Heading\n\nFirst line\nsecond line\n\n- **Bullet**\n";
        write(extFile, rawContent.toUtf8());

        {
            AppSettings settings;
            settings.setNotesDirectory(notesDir);
            NoteStore notes;
            QVERIFY(notes.initialize(notesDir));
            QVERIFY(notes.openFile(extFile));
            Keybindings keybindings(dir.filePath("shortcuts.ini"));

            QQmlApplicationEngine engine;
            engine.rootContext()->setContextProperty("Settings", &settings);
            engine.rootContext()->setContextProperty("Notes", &notes);
            engine.rootContext()->setContextProperty("Keybindings", &keybindings);
            engine.rootContext()->setContextProperty("AppVersion", "test");
            engine.load(QUrl("qrc:/qml/Main.qml"));
            QVERIFY(!engine.rootObjects().isEmpty());

            auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
            auto *editor = window->findChild<QQuickItem *>("noteEditor");
            QVERIFY(editor != nullptr);
            QCoreApplication::processEvents();

            // Rendered mode by default: soft-breaks folded and heading styled/hidden.
            QVERIFY(!notes.currentRawMode());
            QVERIFY(editor->property("text").toString().contains("First line second line"));
            auto *qdoc = editor->property("textDocument").value<QQuickTextDocument *>();
            QCOMPARE(visibleText(*qdoc->textDocument()).left(7), QString("Heading"));

            // Switch this file to Raw mode: literal plain text, unfolded newlines, no hidden markers, not dirty.
            QVERIFY(notes.toggleCurrentRawMode());
            QCoreApplication::processEvents();
            QCOMPARE(editor->property("text").toString(), rawContent);
            QCOMPARE(visibleText(*qdoc->textDocument()), rawContent);
            QCOMPARE(qdoc->textDocument()->findBlockByNumber(5).blockFormat().leftMargin(), 0.0);
            QVERIFY(!notes.dirty());
        }

        // Reopen in fresh instance: raw mode persisted while file is tracked in sidebar.
        {
            NoteStore reopened;
            QVERIFY(reopened.initialize(notesDir));
            QCOMPARE(reopened.currentPath(), extFile);
            QVERIFY(reopened.currentRawMode());

            // Switching to a note in the notes folder uses that note's own (rendered) mode.
            const QString notePath = reopened.notes().first().toMap()["path"].toString();
            QVERIFY(reopened.selectPath(notePath));
            QVERIFY(!reopened.currentRawMode());

            // Switching back restores raw mode for extFile; closing extFile clears its tracked raw flag.
            QVERIFY(reopened.selectPath(extFile));
            QVERIFY(reopened.currentRawMode());
            QVERIFY(reopened.closeOpenFile(extFile));
            QVERIFY(!reopened.isRawMode(extFile));
        }

        // Re-opening extFile after explicitly closing starts fresh in default Rendered mode.
        {
            NoteStore third;
            QVERIFY(third.initialize(notesDir));
            QVERIFY(third.openFile(extFile));
            QVERIFY(!third.currentRawMode());
        }
    }

    void atomicExternalEditsReloadRepeatedly() {
        QTemporaryDir dir;
        const QString notesDir = dir.filePath("Notes");
        const QString extFile = dir.filePath("repo/README.md");
        write(extFile, "# V1\n");

        NoteStore store;
        QVERIFY(store.initialize(notesDir));
        QVERIFY(store.openFile(extFile));
        QCOMPARE(store.text(), QString("# V1\n"));

        // Simulate atomic replace (vim/VSCode/git), followed by an in-place overwrite.
        {
            QSaveFile sf(extFile);
            QVERIFY(sf.open(QIODevice::WriteOnly));
            QCOMPARE(sf.write("# V2 atomic\n"), 12);
            QVERIFY(sf.commit());
        }
        QTRY_COMPARE_WITH_TIMEOUT(store.text(), QString("# V2 atomic\n"), 1500);
        QVERIFY(!store.dirty());

        // Subsequent in-place write must still be detected because watchFiles re-attached to the new inode.
        write(extFile, "# V3 inplace\n");
        QTRY_COMPARE_WITH_TIMEOUT(store.text(), QString("# V3 inplace\n"), 1500);
        QVERIFY(!store.dirty());
    }

    void expandedCodeLanguagesHighlightAndExposeLanguage() {
        QTextDocument doc;
        const QString source =
            "```bash\nif [ -f \"$HOME/test\" ]; then echo \"ok\"; fi\n```\n\n"
            "```rust\npub fn main() -> bool { true }\n```\n\n"
            "```sql\nSELECT name FROM notes WHERE id = 1;\n```\n";
        doc.setPlainText(source);
        MarkdownHighlighter hl;
        hl.setDocument(&doc);
        hl.rehighlight();
        QCoreApplication::processEvents();

        const auto blocks = hl.codeBlocks();
        QCOMPARE(blocks.size(), 3);
        QCOMPARE(blocks[0].toMap()["language"].toString(), QString("bash"));
        QCOMPARE(blocks[1].toMap()["language"].toString(), QString("rust"));
        QCOMPARE(blocks[2].toMap()["language"].toString(), QString("sql"));

        QCOMPARE(styleAt(doc, source.indexOf("if [")).fontWeight(), int(QFont::Bold));
        QCOMPARE(styleAt(doc, source.indexOf("pub fn")).fontWeight(), int(QFont::Bold));
        QCOMPARE(styleAt(doc, source.indexOf("SELECT")).fontWeight(), int(QFont::Bold));
    }

    void githubCalloutsAndNestedQuotesRender() {
        QTextDocument doc;
        const QString source =
            "> [!WARNING]\n"
            "> Careful with **this** setting.\n\n"
            "> Simple quote\n"
            "> > Nested quote\n";
        doc.setPlainText(source);
        MarkdownHighlighter hl;
        hl.setDocument(&doc);
        hl.setCursorPosition(source.size());
        hl.rehighlight();
        QCoreApplication::processEvents();

        const auto quotes = hl.quotes();
        QCOMPARE(quotes.size(), 2);
        QCOMPARE(quotes[0].toMap()["alertKind"].toString(), QString("warning"));
        QCOMPARE(quotes[1].toMap()["alertKind"].toString(), QString(""));
        QVERIFY(visibleText(doc).startsWith("WARNING\nCareful with this setting."));
        QVERIFY(doc.findBlockByNumber(4).blockFormat().leftMargin() > doc.findBlockByNumber(3).blockFormat().leftMargin());
    }

    void backslashEscapesPreventFormattingAndHideSlash() {
        QTextDocument doc;
        const QString source = R"(\# Not heading and \*not italic\* and \[literal\] and \`not code\`)";
        doc.setPlainText(source);
        MarkdownHighlighter hl;
        hl.setDocument(&doc);
        hl.rehighlight();

        QCOMPARE(visibleText(doc), QString("# Not heading and *not italic* and [literal] and `not code`"));
        QVERIFY(!styleAt(doc, source.indexOf("not italic")).fontItalic());
        QCOMPARE(styleAt(doc, source.indexOf("Not heading")).fontWeight(), int(QFont::Normal));
    }

    void yamlFrontMatterStyledCleanlyAndSkippedForTitle() {
        const QString source =
            "---\n"
            "title: \"My Spec\"\n"
            "tags: [qt, markdown]\n"
            "---\n\n"
            "Body paragraph line one\n"
            "line two.\n";

        // Front matter lines are never soft-break folded; body lines still reflow.
        const QString folded = NoteEditor::foldSoftBreaks(source);
        QVERIFY(folded.contains("title: \"My Spec\"\ntags: [qt, markdown]\n---"));
        QVERIFY(folded.contains("Body paragraph line one line two."));

        QTextDocument doc;
        doc.setPlainText(source);
        MarkdownHighlighter hl;
        hl.setDocument(&doc);
        hl.setCursorPosition(source.size());
        hl.rehighlight();
        QCoreApplication::processEvents();

        // Closing --- must NOT become a horizontal rule!
        QCOMPARE(hl.rules().size(), 0);
        // Front matter card emitted in quotes bucket.
        QCOMPARE(hl.quotes().size(), 1);
        QVERIFY(hl.quotes().first().toMap()["frontMatter"].toBool());

        // Sidebar title picks up YAML title field.
        QTemporaryDir dir;
        const QString notePath = dir.filePath("spec.md");
        write(notePath, source.toUtf8());
        NoteStore store;
        QVERIFY(store.initialize(dir.path()));
        QCOMPARE(store.currentTitle(), QString("My Spec"));
    }

    void unopenedNotesStayLazyAcrossSessions() {
        QTemporaryDir dir;
        const QString folder = dir.filePath("Notes");
        const QString dormant = folder + "/dormant.md";
        const QString first = dir.filePath("first.md");
        const QString active = dir.filePath("active.md");
        write(dormant, "# Hidden title\n\nUnopened text");
        write(first, "# First project");
        write(active, "# Active project");
        {
            NoteStore store;
            QVERIFY(store.initialize(folder, {first, active}));
            QCOMPARE(store.currentPath(), active);
            QCOMPARE(store.openFiles().size(), 2);
            QCOMPARE(store.notes().first().toMap()["title"].toString(), "dormant");
            QVERIFY(store.notes().first().toMap()["preview"].toString().isEmpty());
            store.setFilterText("Unopened");
            QVERIFY(store.notes().isEmpty());
            QCOMPARE(store.findChildren<NoteDocument *>().size(), 1);
            QVERIFY(store.selectPath(dormant));
            QCOMPARE(store.notes().first().toMap()["title"].toString(), "Hidden title");
            QVERIFY(store.selectPath(first));
            QVERIFY(store.selectPath(active));
        }
        // Changed on disk while DeskMD was closed. The last known titles
        // remain searchable until each file is actually selected.
        write(dormant, "# New title");
        write(first, "---\ntitle: Updated project\n---\nBody");
        {
            NoteStore store;
            QVERIFY(store.initialize(folder));
            QCOMPARE(store.currentPath(), active);
            store.setFilterText("hidden title");
            QCOMPARE(store.notes().size(), 1);
            QCOMPARE(store.notes().first().toMap()["title"].toString(), "Hidden title");
            QVERIFY(store.notes().first().toMap()["preview"].toString().isEmpty());
            store.setFilterText("First project");
            QCOMPARE(store.openFiles().size(), 1);
            QCOMPARE(store.openFiles().first().toMap()["path"].toString(), first);
            QCOMPARE(store.findChildren<NoteDocument *>().size(), 1);
            store.setFilterText("");
            QVERIFY(store.selectPath(dormant));
            QCOMPARE(store.currentTitle(), "New title");
            QVERIFY(store.selectPath(first));
            QCOMPARE(store.currentTitle(), "Updated project");
            QVERIFY(store.selectPath(active));
        }
        NoteStore reopened;
        QVERIFY(reopened.initialize(folder));
        QCOMPARE(reopened.notes().first().toMap()["title"].toString(), "New title");
        reopened.setFilterText("Updated project");
        QCOMPARE(reopened.openFiles().size(), 1);
        QCOMPARE(reopened.findChildren<NoteDocument *>().size(), 1);
    }

    void cachedTitlesFollowSavedEditsAndSidebarMembership() {
        QTemporaryDir dir;
        const QString folder = dir.filePath("Notes");
        const QString note = folder + "/old.md";
        const QString renamed = folder + "/new.md";
        const QString external = dir.filePath("README.md");
        const QString active = dir.filePath("active.md");
        write(note, "# Original");
        write(external, "# Project");
        write(active, "# Active");
        {
            NoteStore store;
            QVERIFY(store.initialize(folder));
            replaceText(store, "# Edited title\n\nPrivate preview");
            QVERIFY(store.openFile(external));
            QVERIFY(store.openFile(active));
        }
        {
            NoteStore store;
            QVERIFY(store.initialize(folder));
            QVERIFY(store.renameNote(note, "new"));
            QCOMPARE(store.notes().first().toMap()["title"].toString(), "Edited title");
            QCOMPARE(store.findChildren<NoteDocument *>().size(), 1);
            QVERIFY(store.closeOpenFile(external));
            QVERIFY(store.deleteNote(renamed));
        }
        QSettings session(QSettings::IniFormat, QSettings::UserScope, "deskmd", "session");
        const auto titles = session.value("cachedTitles").toMap();
        QCOMPARE(titles.size(), 1);
        QCOMPARE(titles.value(active).toString(), "Active");
    }

    void readingPositionRestoresCaretAndIndependentScroll() {
        QTemporaryDir dir;
        const QString path = dir.filePath("long.md");
        const QByteArray body = QByteArray("An ordinary paragraph.\n\n").repeated(200);
        write(path, body);
        for (int pass = 0; pass < 2; ++pass) {
            AppSettings settings;
            settings.setNotesDirectory(dir.path());
            NoteStore notes;
            QVERIFY(notes.initialize(dir.path()));
            Keybindings keys(dir.filePath("shortcuts.ini"));
            QQmlApplicationEngine engine;
            engine.rootContext()->setContextProperty("Settings", &settings);
            engine.rootContext()->setContextProperty("Notes", &notes);
            engine.rootContext()->setContextProperty("Keybindings", &keys);
            engine.rootContext()->setContextProperty("AppVersion", "test");
            engine.load(QUrl("qrc:/qml/Main.qml"));
            QVERIFY(!engine.rootObjects().isEmpty());
            auto *window = engine.rootObjects().first();
            auto *editor = window->findChild<QQuickItem *>("noteEditor");
            auto *flick = window->findChild<QQuickItem *>("editorFlick");
            QVERIFY(editor && flick);
            QCoreApplication::processEvents();
            if (!pass) {
                editor->setProperty("cursorPosition", 5);
                flick->setProperty("contentY", 1250);
                QCOMPARE(notes.readingPosition(), QPoint(5, 1250));
                QVERIFY(notes.newNote("Another"));
                QCoreApplication::processEvents();
                QCOMPARE(editor->property("cursorPosition").toInt(), 0);
                QCOMPARE(flick->property("contentY").toInt(), 0);
                QVERIFY(notes.selectPath(path));
            }
            QTest::qWait(100); // Includes the editor's deferred resize and rehighlight.
            QCOMPARE(notes.currentPath(), path);
            QCOMPARE(editor->property("cursorPosition").toInt(), 5);
            QCOMPARE(flick->property("contentY").toInt(), 1250);
            QVERIFY(!notes.dirty());
        }
        QCOMPARE(read(path), body);
        NoteStore store;
        QVERIFY(store.initialize(dir.path()));
        QVERIFY(store.renameNote(path, "renamed"));
        QCOMPARE(store.readingPosition(), QPoint(5, 1250));
        QVERIFY(store.deleteCurrent());
        QCOMPARE(store.readingPosition(), QPoint());
    }

    void liveSidebarAndTableEditing() {
        QTemporaryDir dir;
        for (int i = 0; i < 100; ++i) write(dir.filePath(QString::number(i) + ".md"), "# Another note");
        const auto active = dir.filePath("table.md");
        const QByteArray table = "| A | B |\n| --- | --- |\n| C | D |";
        write(active, table);
        AppSettings settings;
        settings.setNotesDirectory(dir.path());
        NoteStore notes;
        Keybindings keys(dir.filePath("shortcuts.ini"));
        QElapsedTimer startup;
        startup.start();
        QVERIFY(notes.initialize(dir.path(), {active}));
        QQmlApplicationEngine engine;
        engine.rootContext()->setContextProperty("Settings", &settings);
        engine.rootContext()->setContextProperty("Notes", &notes);
        engine.rootContext()->setContextProperty("Keybindings", &keys);
        engine.rootContext()->setContextProperty("AppVersion", "test");
        engine.load(QUrl("qrc:/qml/Main.qml"));
        QVERIFY(!engine.rootObjects().isEmpty());
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QVERIFY(window);
        QSignalSpy frame(window, &QQuickWindow::frameSwapped);
        QVERIFY(frame.wait(5000));
        qInfo() << "101 notes, initialize to first frame (ms):" << startup.elapsed();
        auto *sidebar = window->findChild<QQuickItem *>("sidebarFlick");
        QVERIFY(sidebar);
        auto *rows = sidebar->findChild<QQuickItem *>("sidebarRows");
        QVERIFY(rows);
        auto cards = [&] {
            QList<QQuickItem *> items;
            for (auto *row : rows->childItems()) {
                if (row->property("active").toBool() && !row->childItems().isEmpty()) items.append(row);
            }
            return items;
        };
        QVERIFY(!cards().isEmpty());
        QVERIFY(cards().size() < 40);
        auto *first = cards().first();
        sidebar->setProperty("contentY", sidebar->property("contentHeight").toReal() - sidebar->height());
        QCoreApplication::processEvents();
        QVERIFY(!cards().isEmpty());
        QVERIFY(cards().size() < 40);
        QVERIFY(!cards().contains(first));
        QCOMPARE(notes.findChildren<NoteDocument *>().size(), 1);

        auto *editor = window->findChild<QQuickItem *>("noteEditor");
        QVERIFY(editor);
        editor->forceActiveFocus();
        editor->setProperty("cursorPosition", 2);
        QTest::keyClick(window, Qt::Key_Tab);
        QCOMPARE(editor->property("cursorPosition").toInt(), 6);
        QTest::keyClick(window, Qt::Key_Tab);
        QCOMPARE(editor->property("cursorPosition").toInt(), table.indexOf('C'));
        QTest::keyClick(window, Qt::Key_Return);
        QCOMPARE(notes.text(), QString::fromUtf8(table) + "\n|  |  |");
        QTest::keyClick(window, Qt::Key_Return);
        QCOMPARE(notes.text(), QString::fromUtf8(table) + "\n");
        auto *renderer = window->findChild<MarkdownHighlighter *>();
        QVERIFY(renderer);
        QTRY_COMPARE_WITH_TIMEOUT(renderer->tableRows().size(), 2, 500);
        const auto cells = renderer->tableRows().first().toMap()["cells"].toList();
        QCOMPARE(cells.at(1).toMap()["offset"].toInt(), 6);

        const QString numbered = "1. First\n1. Next\n1. Last";
        replaceText(notes, numbered);
        QCoreApplication::processEvents();
        editor->setProperty("cursorPosition", 4);
        QTest::keyClick(window, Qt::Key_R, Qt::ControlModifier | Qt::ShiftModifier);
        QCoreApplication::processEvents();
        QCOMPARE(notes.text(), "1. First\n2. Next\n3. Last");
        QTest::keyClick(window, Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(notes.text(), numbered);
    }

    void emptyMarkersReserveFullLineBeforeHeading() {
        for (const QString prefix : {QString("- "), QString("- [ ] "), QString("  * [ ] ")}) {
            QTextDocument doc;
            QFont font = doc.defaultFont();
            font.setPixelSize(18);
            doc.setDefaultFont(font);
            doc.setTextWidth(400);
            doc.setPlainText(prefix + "first\n# Heading\nFollowing text");
            MarkdownHighlighter hl;
            hl.setFontSize(18);
            hl.setDocument(&doc);
            hl.rehighlight();
            QCoreApplication::processEvents();
            const int end = doc.firstBlock().length() - 1;
            const int pos = hl.editKey(end, end, end, Qt::Key_Return);
            QCOMPARE(pos, end + 1 + prefix.size());
            QCoreApplication::processEvents();
            auto *layout = doc.documentLayout();
            auto rect = [&](int i) { return layout->blockBoundingRect(doc.findBlockByNumber(i)); };
            QVERIFY(rect(1).height() >= rect(0).height() - 1);
            const qreal headingY = rect(2).y();
            QVERIFY(headingY >= rect(1).bottom() - 1);
            QTextCursor cursor(&doc);
            cursor.setPosition(pos);
            cursor.insertText("a");
            QCoreApplication::processEvents();
            QVERIFY(qAbs(rect(2).y() - headingY) < 1);
        }
    }

    void tableKeysSkipSyntaxAndUndoRowEdits() {
        QTextDocument doc;
        const QString source = "| A | B |\n| --- | :---: |\n| a\\|b | `x|y` |\n# Below";
        doc.setPlainText(source);
        MarkdownHighlighter hl;
        hl.setDocument(&doc);
        hl.rehighlight();
        auto key = [&](int pos, int key) { return hl.editKey(pos, pos, pos, key); };
        const int second = source.indexOf("B");
        const int body = source.indexOf("a\\");
        const int code = source.indexOf("`x");
        QCOMPARE(key(2, Qt::Key_Tab), second);
        QCOMPARE(key(second, Qt::Key_Tab), body);
        QCOMPARE(key(body, Qt::Key_Backtab), second);
        QCOMPARE(key(body, Qt::Key_Tab), code);
        QCOMPARE(key(code, Qt::Key_Backtab), body);
        QCOMPARE(doc.toPlainText(), source);
        const int row = key(code, Qt::Key_Return);
        QCOMPARE(doc.findBlock(row).text(), "|  |  |");
        QCOMPARE(row, doc.findBlock(row).position() + 2);
        QCOMPARE(key(row, Qt::Key_Tab), row + 3);
        const int after = key(row, Qt::Key_Return);
        QCOMPARE(doc.findBlock(after).text(), "");
        QCOMPARE(doc.findBlock(after).next().text(), "# Below");
        doc.undo();
        QCOMPARE(doc.findBlock(row).text(), "|  |  |");
        doc.undo();
        QCOMPARE(doc.toPlainText(), source);
        const int middle = key(second, Qt::Key_Return);
        const int exit = key(middle, Qt::Key_Return);
        QCOMPARE(doc.findBlock(exit).text(), "");
        QCOMPARE(doc.toPlainText(), QString(source).replace("\n# Below", "\n\n# Below"));
        doc.undo();
        doc.undo();
        QCOMPARE(doc.toPlainText(), source);
        hl.setRawMode(true);
        QCOMPARE(key(2, Qt::Key_Tab), -1);
        QCOMPARE(key(2, Qt::Key_Return), -1);
    }

    void renumberRespectsNestedListsAndUndo() {
        QTextDocument doc;
        const QString source = "7. First\n  1. nested\n  4. keep\n24. Next\n1. End\n\n8. Separate\n```\n3. code\n1. code\n```";
        doc.setPlainText(source);
        MarkdownHighlighter hl;
        hl.setDocument(&doc);
        hl.rehighlight();
        const int pos = hl.renumberList(source.indexOf("End"));
        QCOMPARE(doc.toPlainText(), QString(source).replace("24. Next", "8. Next").replace("1. End", "9. End"));
        QCOMPARE(pos, doc.toPlainText().indexOf("End"));
        doc.undo();
        QCOMPARE(doc.toPlainText(), source);
        QCOMPARE(hl.renumberList(source.indexOf("3. code")), -1);
        hl.setRawMode(true);
        QCOMPARE(hl.renumberList(0), -1);
    }

    void footnotesJumpBothWaysAndLeaveSourceAlone() {
        QTextDocument doc;
        const QString text = "See [^1] and [^named].\n\n`[^named]` and \\[^named]\n\n[^1]: One\n[^named]: See **this**.";
        doc.setPlainText(text);
        MarkdownHighlighter hl;
        hl.setDocument(&doc);
        hl.rehighlight();
        const int ref = text.indexOf("named");
        const int definition = text.lastIndexOf("named");
        QCOMPARE(hl.linkAt(ref), "#fn-named");
        QCOMPARE(hl.anchorPosition(hl.linkAt(ref)), definition);
        QCOMPARE(hl.anchorPosition(hl.linkAt(definition)), ref);
        QCOMPARE(styleAt(doc, text.indexOf("1")).verticalAlignment(), QTextCharFormat::AlignSuperScript);
        QCOMPARE(styleAt(doc, text.indexOf("this")).fontWeight(), int(QFont::Bold));
        QVERIFY(hl.linkAt(text.indexOf("`[^") + 3).isEmpty());
        QVERIFY(hl.linkAt(text.indexOf("\\[^") + 3).isEmpty());
        QCOMPARE(doc.toPlainText(), text);
        QVERIFY(!doc.isUndoAvailable());
    }

    void referenceStyleLinksResolveAndRender() {
        QTextDocument doc;
        const QString source =
            "Check [DeskMD][repo] and [Guide][].\n\n"
            "[repo]: https://github.com/rabfulton/DeskMD\n"
            "[guide]: docs/guide.md\n";
        doc.setPlainText(source);
        MarkdownHighlighter hl;
        hl.setDocument(&doc);
        hl.rehighlight();

        QVERIFY(visibleText(doc).startsWith("Check DeskMD and Guide."));
        QCOMPARE(hl.linkAt(source.indexOf("DeskMD")), QString("https://github.com/rabfulton/DeskMD"));
        QCOMPARE(hl.linkAt(source.indexOf("Guide")), QString("docs/guide.md"));
    }

    void lazyDialogsFindBarAndMenusLoadOnDemand() {
        QTemporaryDir dir;
        AppSettings settings;
        settings.setNotesDirectory(dir.filePath("Notes"));
        NoteStore notes;
        QVERIFY(notes.initialize(settings.notesDirectory()));
        Keybindings keys(dir.filePath("shortcuts.ini"));

        QQmlApplicationEngine engine;
        engine.rootContext()->setContextProperty("Settings", &settings);
        engine.rootContext()->setContextProperty("Notes", &notes);
        engine.rootContext()->setContextProperty("Keybindings", &keys);
        engine.rootContext()->setContextProperty("AppVersion", "test");
        engine.load(QUrl("qrc:/qml/Main.qml"));
        QVERIFY(!engine.rootObjects().isEmpty());

        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QVERIFY(window != nullptr);
        QCoreApplication::processEvents();

        // Trigger lazy FindBar via Ctrl+F.
        QTest::keyClick(window, Qt::Key_F, Qt::ControlModifier);
        QCoreApplication::processEvents();
        QTest::keyClick(window, Qt::Key_Escape);
        QCoreApplication::processEvents();

        // Trigger lazy SettingsDialog, RenameDialog, ConfirmDialog, and FileDialogs via Main.qml helpers.
        QVERIFY(QMetaObject::invokeMethod(window, "openSettingsDialog"));
        QCoreApplication::processEvents();
        QVERIFY(QMetaObject::invokeMethod(window, "openRenameDialog",
            Q_ARG(QVariant, notes.currentPath()), Q_ARG(QVariant, notes.currentName())));
        QCoreApplication::processEvents();
        QVERIFY(QMetaObject::invokeMethod(window, "requestDelete",
            Q_ARG(QVariant, notes.currentPath()), Q_ARG(QVariant, notes.currentTitle())));
        QCoreApplication::processEvents();
        QVariant dialogs;
        QVERIFY(QMetaObject::invokeMethod(window, "ensureFileDialogs", Q_RETURN_ARG(QVariant, dialogs)));
        QVERIFY(dialogs.value<QObject *>() != nullptr);
    }

    void mermaidSettingDefaultsOffAndRendersWhenEnabled() {
        {
            AppSettings settings;
            QCOMPARE(settings.mermaidRenderer(), QString("off"));
            settings.setMermaidRenderer(QStringLiteral("mmdc"));
            QCOMPARE(settings.mermaidRenderer(), QString("mmdc"));
            settings.setMermaidRenderer(QStringLiteral("invalid"));
            QCOMPARE(settings.mermaidRenderer(), QString("off"));
            settings.setMermaidRenderer(QStringLiteral("mmdr"));
        }
        {
            AppSettings reloaded;
            QCOMPARE(reloaded.mermaidRenderer(), QString("mmdr"));
        }

        const QString source =
            "# Diagrams\n\n"
            "```mermaid\n"
            "flowchart LR\n"
            "  A[Start] --> B[End]\n"
            "```\n\n"
            "After diagram\n";

        QTextDocument doc;
        doc.setPlainText(source);
        MarkdownHighlighter hl;
        hl.setDocument(&doc);
        hl.setEditorWidth(700);
        hl.setCursorPosition(0);
        hl.setDarkTheme(true);
        hl.setEditorBackground(QColor("#171a2d"));
        hl.setSurfaceColor(QColor("#222742"));
        hl.setTextColor(QColor("#c2ccf5"));
        hl.setAccent(QColor("#7aa2f7"));
        hl.rehighlight();
        QCoreApplication::processEvents();

        // Disabled by default: renders as a regular fenced code block.
        QCOMPARE(hl.images().size(), 0);
        QCOMPARE(hl.codeBlocks().size(), 1);
        QCOMPARE(hl.codeBlocks().first().toMap()["language"].toString(), QString("mermaid"));

        // Verify mmdc renderer path end-to-end (temp input file, theme=base + strict security JSON, @2x PNG scaling).
        {
            QTemporaryDir binDir;
            const QString mockPng = binDir.filePath("sample_2x.png");
            writeTestPng(mockPng, 400, 200);
            const QString argsLog = binDir.filePath("args.txt");
            const QString cfgCopy = binDir.filePath("cfg.json");
            const QString mockMmdc = binDir.filePath("mmdc");
            const QByteArray script =
                "#!/bin/sh\n"
                "echo \"$@\" > \"" + argsLog.toUtf8() + "\"\n"
                "out=\"\"; cfg=\"\"\n"
                "while [ $# -gt 0 ]; do\n"
                "  case \"$1\" in\n"
                "    -o) out=\"$2\"; shift 2 ;;\n"
                "    -c) cfg=\"$2\"; shift 2 ;;\n"
                "    *) shift ;;\n"
                "  esac\n"
                "done\n"
                "[ -n \"$cfg\" ] && cp \"$cfg\" \"" + cfgCopy.toUtf8() + "\"\n"
                "cp \"" + mockPng.toUtf8() + "\" \"$out\"\n";
            write(mockMmdc, script);
            QVERIFY(QFile::setPermissions(mockMmdc,
                QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner));

            const QByteArray oldPath = qgetenv("PATH");
            qputenv("PATH", binDir.path().toUtf8() + ":" + oldPath);
            hl.setMermaidRenderer(QStringLiteral("mmdc"));
            QTRY_COMPARE_WITH_TIMEOUT(hl.images().size(), 1, 5000);
            qputenv("PATH", oldPath);

            const auto mmdcDiag = hl.images().first().toMap();
            QVERIFY(mmdcDiag["isDiagram"].toBool());
            // @2x 400x200 PNG scales to logical 200x100 display size.
            QCOMPARE(mmdcDiag["displayWidth"].toInt(), 200);
            QCOMPARE(mmdcDiag["displayHeight"].toInt(), 100);
            const QByteArray loggedArgs = read(argsLog);
            QVERIFY(loggedArgs.contains("-s 2"));
            QVERIFY(loggedArgs.contains("-b #171a2d"));
            const QByteArray cfgJson = read(cfgCopy);
            QVERIFY(cfgJson.contains("\"theme\":\"base\""));
            QVERIFY(cfgJson.contains("\"securityLevel\":\"strict\""));
            QVERIFY(cfgJson.contains("\"darkMode\":true"));
            QVERIFY(cfgJson.contains("#7aa2f7"));

            hl.setMermaidRenderer(QStringLiteral("off"));
            QCoreApplication::processEvents();
            QCOMPARE(hl.images().size(), 0);
        }

        if (MermaidHelper::findRendererExecutable(QStringLiteral("mmdr")).isEmpty()) {
            QSKIP("mmdr not installed; skipping live mmdr SVG render assertion");
        }

        // Enable mmdr rendering: cursor is on line 0 (outside block), so mmdr renders an SVG.
        hl.setMermaidRenderer(QStringLiteral("mmdr"));
        QTRY_COMPARE_WITH_TIMEOUT(hl.images().size(), 1, 5000);
        QCOMPARE(hl.codeBlocks().size(), 0);
        const auto diag = hl.images().first().toMap();
        QVERIFY(diag["isDiagram"].toBool());
        QVERIFY(diag["url"].toString().startsWith("file://"));
        QVERIFY(diag["displayWidth"].toInt() > 40);
        QVERIFY(diag["displayHeight"].toInt() > 20);
        QCOMPARE(doc.toPlainText(), source);
        QVERIFY(!doc.isUndoAvailable());

        // Verify generated SVG picked up the configured theme colors and flattened <tspan> for QtSvg.
        const QByteArray svgBytes = read(diag["localPath"].toString());
        QVERIFY(svgBytes.contains("<svg"));
        QVERIFY(!svgBytes.contains("<tspan"));
        QVERIFY(svgBytes.contains("#171a2d") || svgBytes.contains("#7aa2f7"));

        // Moving cursor inside the Mermaid block reveals raw editable source.
        hl.setCursorPosition(source.indexOf("flowchart LR"));
        QCoreApplication::processEvents();
        QCOMPARE(hl.images().size(), 0);
        QCOMPARE(hl.codeBlocks().size(), 1);

        // Moving cursor back outside restores the cached SVG immediately.
        hl.setCursorPosition(0);
        QCoreApplication::processEvents();
        QCOMPARE(hl.images().size(), 1);
        QCOMPARE(hl.images().first().toMap()["localPath"].toString(), diag["localPath"].toString());

        // Switching theme color produces a fresh themed SVG.
        hl.setDarkTheme(false);
        hl.setEditorBackground(QColor("#fdf6e3"));
        hl.setSurfaceColor(QColor("#e6dfc9"));
        hl.setTextColor(QColor("#3f535a"));
        hl.setAccent(QColor("#1e74b5"));
        QTRY_VERIFY_WITH_TIMEOUT(
            hl.images().size() == 1 && hl.images().first().toMap()["localPath"].toString() != diag["localPath"].toString(),
            5000);
        const QByteArray lightSvg = read(hl.images().first().toMap()["localPath"].toString());
        QVERIFY(lightSvg.contains("#fdf6e3") || lightSvg.contains("#1e74b5"));
    }

    void hardWrappedListItemsReflowWithHangingIndentAndNoExtraSpaces() {
        const QString raw =
            "## Using the file panes\n\n"
            "- Choose **Manage connections…** in either dropdown to add or edit a server.\n"
            "  Selecting **This computer** opens your home folder immediately. When you\n"
            "  restart LinFXP, local panes reopen their last folder.\n"
            "- Right-click a file list and toggle **Show hidden files** to see names that\n"
            "  start with a dot. Each pane remembers its setting.\n"
            "  - Nested bullet item\n"
            "    that wraps cleanly.\n"
            "1. Ordered item line one\n"
            "   and line two.\n"
            "- [ ] Task item line one\n"
            "      and line two.\n";

        QList<QPair<int, int>> indents;
        const QString folded = NoteEditor::foldSoftBreaks(raw, &indents);
        QCOMPARE(folded.size(), raw.size());
        QVERIFY(!indents.isEmpty());
        // Adjacent bullets and nested bullets stay separate blocks.
        QVERIFY(folded.contains("folder.\n- Right-click"));
        QVERIFY(folded.contains("setting.\n  - Nested bullet item"));
        QVERIFY(folded.contains("cleanly.\n1. Ordered item"));
        QVERIFY(folded.contains("two.\n- [ ] Task item"));
        // Continuation lines folded into their parent list item.
        QVERIFY(!folded.contains("server.\n  Selecting"));
        QVERIFY(!folded.contains("you\n  restart"));
        QVERIFY(!folded.contains("one\n   and line two."));
        QVERIFY(!folded.contains("one\n      and line two."));

        QTemporaryDir dir;
        const QString filePath = dir.filePath("wrapped_lists.md");
        write(filePath, raw.toUtf8());

        AppSettings settings;
        settings.setNotesDirectory(dir.filePath("Notes"));
        NoteStore notes;
        QVERIFY(notes.initialize(settings.notesDirectory()));
        QVERIFY(notes.openFile(filePath));
        Keybindings keys(dir.filePath("shortcuts.ini"));

        QQmlApplicationEngine engine;
        engine.rootContext()->setContextProperty("Settings", &settings);
        engine.rootContext()->setContextProperty("Notes", &notes);
        engine.rootContext()->setContextProperty("Keybindings", &keys);
        engine.rootContext()->setContextProperty("AppVersion", "test");
        engine.load(QUrl("qrc:/qml/Main.qml"));
        QVERIFY(!engine.rootObjects().isEmpty());

        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        auto *editor = window->findChild<QQuickItem *>("noteEditor");
        QVERIFY(editor != nullptr);
        QCoreApplication::processEvents();
        QTest::qWait(40);

        auto *quickDoc = editor->property("textDocument").value<QQuickTextDocument *>();
        QVERIFY(quickDoc != nullptr);
        QTextDocument *doc = quickDoc->textDocument();
        QVERIFY(doc != nullptr);

        // Visible text has zero double-spaces from continuation indents.
        const QString vis = visibleText(*doc);
        QVERIFY2(!vis.contains("  "), qPrintable(QStringLiteral("Unexpected double space in visible text:\n%1").arg(vis)));
        QVERIFY(vis.contains("server. Selecting This computer opens your home folder immediately. When you restart LinFXP"));
        QVERIFY(vis.contains("Nested bullet item that wraps cleanly."));
        QVERIFY(vis.contains("Ordered item line one and line two."));
        QVERIFY(vis.contains("Task item line one and line two."));

        // Block 2 (first bullet) is a single block whose wrapped lines all share the hanging leftMargin.
        doc->documentLayout()->documentSize();
        const auto bBullet = doc->findBlockByNumber(2);
        QVERIFY(bBullet.blockFormat().leftMargin() >= 18.0);
        QVERIFY(bBullet.layout()->lineCount() >= 2);
        QVERIFY(qAbs(bBullet.layout()->lineAt(1).x() - bBullet.layout()->lineAt(0).x()) < 0.5);

        // Editing the heading preserves untouched hard-wrapped list lines on disk!
        editor->forceActiveFocus();
        editor->setProperty("cursorPosition", 23); // end of "## Using the file panes"
        QKeyEvent press(QEvent::KeyPress, Qt::Key_Exclam, Qt::NoModifier, "!");
        QKeyEvent release(QEvent::KeyRelease, Qt::Key_Exclam, Qt::NoModifier, "!");
        QCoreApplication::sendEvent(window, &press);
        QCoreApplication::sendEvent(window, &release);
        QCoreApplication::processEvents();
        QVERIFY(notes.save());
        const QString saved = QString::fromUtf8(read(filePath));
        QVERIFY(saved.contains("server.\n  Selecting **This computer**"));
        QVERIFY(saved.contains("When you\n  restart LinFXP"));
    }

    void inlineImageSpacerMatchesRenderedImageHeightWithoutExtraGap() {
        QTemporaryDir dir;
        writeTestPng(dir.filePath("screenshots/tall.png"), 1200, 800);

        QTextDocument doc;
        doc.setTextWidth(760);
        const QString source = "# Title\n\n![Shot](screenshots/tall.png)\n\nNext paragraph";
        doc.setPlainText(source);

        MarkdownHighlighter hl;
        hl.setDocument(&doc);
        hl.setDocumentDirectory(dir.path());
        hl.setEditorWidth(760);
        hl.setCursorPosition(0);
        hl.rehighlight();
        QCoreApplication::processEvents();

        QCOMPARE(hl.images().size(), 1);
        const int dispH = hl.images().first().toMap()["displayHeight"].toInt();
        QVERIFY(dispH >= 400);

        const qreal blockH = doc.documentLayout()->blockBoundingRect(doc.findBlockByNumber(2)).height();
        // Laid-out block height must closely track displayHeight + 8 (not 1.36x taller due to font ascent+descent).
        QVERIFY2(blockH >= dispH + 4 && blockH <= dispH + 20,
            qPrintable(QStringLiteral("Image block height %1px did not match displayHeight %2px (+8px)").arg(blockH).arg(dispH)));
    }

    void externalImageEditsReloadLiveWithoutStaleCache() {
        QTemporaryDir dir;
        const QString md = dir.filePath("repo/README.md");
        const QString imgPath = dir.filePath("repo/shots/pic.png");
        auto writeColoredPng = [](const QString &path, QColor col) {
            QVERIFY(QDir().mkpath(QFileInfo(path).absolutePath()));
            QImage img(180, 90, QImage::Format_ARGB32);
            img.fill(col);
            QVERIFY(img.save(path, "PNG"));
        };
        writeColoredPng(imgPath, QColor("#ff0000"));
        write(md, "# Gallery\n\n![Pic](shots/pic.png)\n\nEnd\n");

        AppSettings settings;
        settings.setNotesDirectory(dir.filePath("Notes"));
        NoteStore notes;
        QVERIFY(notes.initialize(settings.notesDirectory(), {md}));
        Keybindings keys(dir.filePath("shortcuts.ini"));

        QQmlApplicationEngine engine;
        engine.rootContext()->setContextProperty("Settings", &settings);
        engine.rootContext()->setContextProperty("Notes", &notes);
        engine.rootContext()->setContextProperty("Keybindings", &keys);
        engine.rootContext()->setContextProperty("AppVersion", "test");
        engine.load(QUrl("qrc:/qml/Main.qml"));
        QVERIFY(!engine.rootObjects().isEmpty());

        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        auto *editor = window->findChild<QQuickItem *>("noteEditor");
        QVERIFY(window && editor);

        auto findInlineImage = [editor]() -> QQuickItem * {
            QQuickItem *found = nullptr;
            std::function<void(QQuickItem *)> walk = [&](QQuickItem *item) {
                for (auto *child : item->childItems()) {
                    if (QString::fromLatin1(child->metaObject()->className()).contains("QQuickImage") && child->isVisible()) {
                        found = child;
                        return;
                    }
                    walk(child);
                    if (found) return;
                }
            };
            walk(editor);
            return found;
        };

        auto sampleImageCenter = [&]() -> QColor {
            auto *imgItem = findInlineImage();
            if (!imgItem || imgItem->width() < 10 || imgItem->height() < 10) return {};
            const QImage grab = window->grabWindow();
            const QPoint pt = imgItem->mapToScene(QPointF(imgItem->width() / 2.0, imgItem->height() / 2.0)).toPoint();
            return grab.rect().contains(pt) ? grab.pixelColor(pt) : QColor();
        };

        QTRY_COMPARE_WITH_TIMEOUT(sampleImageCenter(), QColor("#ff0000"), 3000);

        // Overwrite the image file on disk (same filename, same dimensions, new color) while the doc stays open.
        QTest::qWait(50);
        writeColoredPng(imgPath, QColor("#00ff00"));
        QTRY_COMPARE_WITH_TIMEOUT(sampleImageCenter(), QColor("#00ff00"), 3000);

        // Also verify an external edit to the Markdown document + image update refreshes cleanly.
        QTest::qWait(50);
        writeColoredPng(imgPath, QColor("#0000ff"));
        write(md, "# Gallery Updated\n\n![Pic](shots/pic.png)\n\nEnd\n");
        QTRY_COMPARE_WITH_TIMEOUT(sampleImageCenter(), QColor("#0000ff"), 3000);
    }

    void cursorStaysVisibleAtBottomOfLongDocument() {
        QTemporaryDir dir;
        const QString md = dir.filePath("long_plan.md");
        QString body = "# Long Document\n\n";
        for (int i = 0; i < 160; ++i) {
            body += QStringLiteral("- **Item %1:** A realistic bullet paragraph with enough words to wrap across multiple lines in the editor column.\n").arg(i);
        }
        body += "\n- **Open question:** final line at the bottom of the document\n";
        write(md, body.toUtf8());

        AppSettings settings;
        settings.setNotesDirectory(dir.filePath("Notes"));
        settings.setThemeMode(QStringLiteral("dark"));
        settings.setFontSize(22);
        NoteStore notes;
        QVERIFY(notes.initialize(settings.notesDirectory(), {md}));
        Keybindings keys(dir.filePath("shortcuts.ini"));

        QQmlApplicationEngine engine;
        engine.rootContext()->setContextProperty("Settings", &settings);
        engine.rootContext()->setContextProperty("Notes", &notes);
        engine.rootContext()->setContextProperty("Keybindings", &keys);
        engine.rootContext()->setContextProperty("AppVersion", "test");
        engine.load(QUrl("qrc:/qml/Main.qml"));
        QVERIFY(!engine.rootObjects().isEmpty());

        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        auto *editor = window->findChild<QQuickItem *>("noteEditor");
        auto *flick = window->findChild<QQuickItem *>("editorFlick");
        QVERIFY(window && editor && flick);
        window->resize(1080, 720);
        window->requestActivate();
        QCoreApplication::processEvents();
        QTRY_VERIFY_WITH_TIMEOUT(editor->height() > 6000, 3000);

        // Render initial frame at the top (cursor at position 0), then scroll to bottom and render.
        window->grabWindow();
        const double maxY = flick->property("contentHeight").toDouble() - flick->height();
        QVERIFY(maxY > 5000);
        flick->setProperty("contentY", maxY);
        QCoreApplication::processEvents();
        window->grabWindow();

        // Click into the document at the bottom (empty trailing line) so no glyph pixels overlap the caret.
        editor->forceActiveFocus();
        editor->setProperty("cursorPosition", editor->property("length").toInt());
        QCoreApplication::processEvents();

        auto hasExpectedCaret = [&]() -> bool {
            const QRectF cr = editor->property("cursorRectangle").toRectF();
            const QPointF scenePos = editor->mapToScene(QPointF(cr.x(), cr.y()));
            const QImage grab = window->grabWindow();
            const int cx = int(std::round(scenePos.x()));
            const int cy = int(std::round(scenePos.y() + cr.height() / 2.0));
            const QColor expected(QStringLiteral("#d4dae4"));
            for (int dx = -1; dx <= 2; ++dx) {
                if (grab.rect().contains(cx + dx, cy) && grab.pixelColor(cx + dx, cy) == expected) {
                    return true;
                }
            }
            return false;
        };

        QVERIFY2(hasExpectedCaret(), "Caret was not visibly painted after scrolling to bottom and placing cursor");

        // Typing at the bottom keeps the caret visible immediately.
        QKeyEvent press(QEvent::KeyPress, Qt::Key_A, Qt::NoModifier, QStringLiteral("a"));
        QKeyEvent release(QEvent::KeyRelease, Qt::Key_A, Qt::NoModifier, QStringLiteral("a"));
        QCoreApplication::sendEvent(window, &press);
        QCoreApplication::sendEvent(window, &release);
        QCoreApplication::processEvents();
        QVERIFY2(hasExpectedCaret(), "Caret disappeared after typing at the bottom of a long document");
    }

    void listMarginsBatchIntoSingleDocumentUpdate() {
        QString source = "# Many Lists\n\n";
        for (int i = 0; i < 120; ++i) {
            source += QStringLiteral("- Bullet number %1 with **bold** text\n").arg(i);
        }

        QTextDocument doc;
        doc.setTextWidth(720);
        QFont f = doc.defaultFont();
        f.setPixelSize(16);
        doc.setDefaultFont(f);

        int contentsChangedCount = 0;
        QObject::connect(&doc, &QTextDocument::contentsChanged, [&] { ++contentsChangedCount; });

        MarkdownHighlighter hl;
        hl.setFontSize(16);
        hl.setEditorWidth(720);
        hl.setDocument(&doc);

        doc.setPlainText(source);
        hl.rehighlight();
        contentsChangedCount = 0;
        QCoreApplication::processEvents();

        // All 120 list margin updates must batch into a single document edit block (not 120 separate signals).
        QCOMPARE(contentsChangedCount, 1);
        QVERIFY(!doc.isUndoAvailable());
        QVERIFY(doc.findBlockByNumber(2).blockFormat().leftMargin() >= 18.0);
        QVERIFY(doc.findBlockByNumber(121).blockFormat().leftMargin() >= 18.0);
    }
};

QTEST_MAIN(BackendTest)
#include "backend_test.moc"
