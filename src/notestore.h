#pragma once

#include <QFileSystemWatcher>
#include <QHash>
#include <QObject>
#include <QQuickTextDocument>
#include <QStringList>
#include <QTimer>
#include <QVariantList>
#include "notedocument.h"

class NoteEditor;

class NoteStore : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString text READ text NOTIFY textChanged)
    Q_PROPERTY(QString currentPath READ currentPath NOTIFY currentChanged)
    Q_PROPERTY(QString currentDirectory READ currentDirectory NOTIFY currentChanged)
    Q_PROPERTY(QString currentName READ currentName NOTIFY currentChanged)
    Q_PROPERTY(QString currentTitle READ currentTitle NOTIFY statsChanged)
    Q_PROPERTY(bool currentIsExternal READ currentIsExternal NOTIFY currentChanged)
    Q_PROPERTY(bool currentRawMode READ currentRawMode WRITE setCurrentRawMode NOTIFY rawModeChanged)
    Q_PROPERTY(int currentIndex READ currentIndex NOTIFY currentChanged)
    Q_PROPERTY(int count READ count NOTIFY listChanged)
    Q_PROPERTY(int wordCount READ wordCount NOTIFY statsChanged)
    Q_PROPERTY(int charCount READ charCount NOTIFY statsChanged)
    Q_PROPERTY(bool dirty READ dirty NOTIFY dirtyChanged)
    Q_PROPERTY(bool hasConflict READ hasConflict NOTIFY errorChanged)
    Q_PROPERTY(bool ready READ ready NOTIFY currentChanged)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)
    Q_PROPERTY(QString directory READ directory NOTIFY directoryChanged)
    Q_PROPERTY(QString filterText READ filterText WRITE setFilterText NOTIFY listChanged)
    Q_PROPERTY(QVariantList openFiles READ openFiles NOTIFY listChanged)
    Q_PROPERTY(QVariantList notes READ notes NOTIFY listChanged)
public:
    explicit NoteStore(QObject *parent = nullptr);
    ~NoteStore() override;

    QString text() const { return m_current ? m_current->document()->toPlainText() : QString(); }
    QTextDocument *document() const { return m_current ? m_current->document() : nullptr; }
    QString currentPath() const { return m_current ? m_current->path() : QString(); }
    QString currentDirectory() const { return m_current ? m_current->directory() : m_directory; }
    QString currentName() const { return m_current ? m_current->fileName() : QString(); }
    QString currentTitle() const { return m_current ? m_current->title() : QString(); }
    bool currentIsExternal() const;
    bool currentRawMode() const;
    void setCurrentRawMode(bool raw);
    Q_INVOKABLE bool toggleCurrentRawMode();
    Q_INVOKABLE bool isRawMode(const QString &path) const;
    int currentIndex() const;
    int count() const { return m_openExternalPaths.size() + m_notePaths.size(); }
    int wordCount() const { return m_current ? m_current->wordCount() : 0; }
    int charCount() const { return m_current ? m_current->charCount() : 0; }
    bool dirty() const { return m_current && m_current->dirty(); }
    bool hasConflict() const { return m_current && m_current->hasConflict(); }
    bool ready() const { return m_current != nullptr; }
    QString error() const { return m_current && !m_current->error().isEmpty() ? m_current->error() : m_error; }
    QString directory() const { return m_directory; }
    QString filterText() const { return m_filterText; }
    void setFilterText(const QString &filter);

    QVariantList openFiles() const;
    QVariantList notes() const;

    Q_INVOKABLE void rememberPosition(int cursor, int scrollY);
    Q_INVOKABLE QPoint readingPosition() const;
    Q_INVOKABLE void attachEditor(QQuickTextDocument *editor);
    Q_INVOKABLE bool initialize(const QString &directory = QString(), const QStringList &initialFiles = {});
    Q_INVOKABLE bool setNotesDirectory(const QString &directory);
    Q_INVOKABLE bool save();
    Q_INVOKABLE bool saveAll();
    Q_INVOKABLE bool saveAs(const QString &destination);
    Q_INVOKABLE bool overwriteConflict();
    Q_INVOKABLE bool reloadConflict();
    Q_INVOKABLE bool newNote(const QString &title = QString());
    Q_INVOKABLE bool openFile(const QString &pathOrUrl);
    Q_INVOKABLE bool closeOpenFile(const QString &path, bool force = false);
    Q_INVOKABLE bool closeCurrent(bool force = false);
    Q_INVOKABLE bool selectPath(const QString &path);
    Q_INVOKABLE bool navigate(int delta);
    Q_INVOKABLE bool renameNote(const QString &path, const QString &newName);
    Q_INVOKABLE bool deleteNote(const QString &path);
    Q_INVOKABLE bool deleteCurrent();
    Q_INVOKABLE bool refresh();
    Q_INVOKABLE QString importImage(const QString &sourcePathOrUrl);
    Q_INVOKABLE QString pasteClipboardImage();
    Q_INVOKABLE bool hasClipboardImage() const;
    Q_INVOKABLE QVariantMap resolveLink(const QString &href) const;
    Q_INVOKABLE void copyPathToClipboard(const QString &path) const;
    Q_INVOKABLE void revealInFileManager(const QString &path) const;

signals:
    void textChanged();
    void currentChanged();
    void dirtyChanged();
    void errorChanged();
    void listChanged();
    void statsChanged();
    void directoryChanged();
    void rawModeChanged();

private:
    bool isInNotesDirectory(const QString &path) const;
    NoteDocument *ensureLoaded(const QString &path);
    void cacheTitle(const NoteDocument *doc);
    bool activatePath(const QString &path, bool persistSession = true);
    bool fail(const QString &message);
    void clearError();
    void watchFiles();
    bool refreshPaths(const QStringList &initialFiles);
    void loadSession();
    void saveSession() const;
    void scheduleSaveSession();
    QStringList orderedPaths() const;
    bool matchesFilter(const QString &path, const QString &title, const QString &preview) const;
    QString displayFolder(const QString &path) const;
    QVariantMap entryForPath(const QString &path, bool external) const;

    QString m_directory;
    QString m_displayDirectory;
    QString m_lastActivePath;
    QString m_error;
    QString m_filterText;
    NoteDocument *m_current = nullptr;
    QHash<QString, NoteDocument *> m_documents;
    QHash<QQuickTextDocument *, NoteEditor *> m_editors;
    QStringList m_notePaths;
    QHash<QString, QDateTime> m_noteModifiedTimes;
    QStringList m_openExternalPaths;
    QSet<QString> m_rawPaths;
    QVariantMap m_cachedTitles;
    QVariantMap m_readingPositions; // File path -> (cursor offset, vertical scroll in pixels).
    QFileSystemWatcher m_watcher;
    QTimer m_rescan;
    QTimer m_listRefresh;
    QTimer m_sessionSaveTimer;
    bool m_sessionLoaded = false;
};
