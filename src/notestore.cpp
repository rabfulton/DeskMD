#include "notestore.h"
#include "noteeditor.h"

#include <QClipboard>
#include <QCoreApplication>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QImage>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QSettings>
#include <QStandardPaths>
#include <QStringDecoder>
#include <QUrl>
#include <QUuid>
#include <algorithm>

namespace {
QString normalizeLocalPath(QString input) {
    input = input.trimmed();
    if (input.startsWith(QStringLiteral("file://"))) {
        input = QUrl(input).toLocalFile();
    }
    if (input.startsWith(QStringLiteral("~/"))) {
        input.replace(0, 1, QDir::homePath());
    }
    if (input.isEmpty()) return {};
    return QDir::cleanPath(QFileInfo(input).absoluteFilePath());
}

QString defaultDocumentsNotesDir() {
    QString docs = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    if (docs.isEmpty()) docs = QDir::homePath() + QStringLiteral("/Documents");
    return QDir::cleanPath(docs + QStringLiteral("/DeskMD"));
}

bool ensureDirectory(const QString &path) {
    if (QDir(path).exists()) return true;
    return QDir().mkpath(path);
}

QString sanitizeFileName(QString name) {
    name = name.trimmed();
    name.replace(QRegularExpression(QStringLiteral(R"([/\\:*?"<>|])")), QStringLiteral("-"));
    name.remove(QStringLiteral(".."));
    name = name.simplified();
    if (name.endsWith(QStringLiteral(".md"), Qt::CaseInsensitive)) {
        name.chop(3);
    }
    name = name.trimmed();
    return name;
}
}

NoteStore::NoteStore(QObject *parent) : QObject(parent) {
    m_rescan.setSingleShot(true);
    m_rescan.setInterval(120);
    connect(&m_rescan, &QTimer::timeout, this, &NoteStore::refresh);
    m_listRefresh.setSingleShot(true);
    m_listRefresh.setInterval(250);
    connect(&m_listRefresh, &QTimer::timeout, this, &NoteStore::listChanged);
    m_sessionSaveTimer.setSingleShot(true);
    m_sessionSaveTimer.setInterval(300);
    connect(&m_sessionSaveTimer, &QTimer::timeout, this, [this] { saveSession(); });
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, [this] { m_rescan.start(); });
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, [this] { m_rescan.start(); });
    if (qApp) {
        connect(qApp, &QCoreApplication::aboutToQuit, this, [this] {
            saveAll();
            saveSession();
        });
    }
}

NoteStore::~NoteStore() {
    saveAll();
    saveSession();
}

bool NoteStore::isInNotesDirectory(const QString &path) const {
    if (m_directory.isEmpty() || path.isEmpty()) return false;
    return QDir::cleanPath(QFileInfo(path).absolutePath()) == m_directory;
}

bool NoteStore::currentIsExternal() const {
    return m_current && !isInNotesDirectory(m_current->path());
}

bool NoteStore::isRawMode(const QString &path) const {
    return !path.isEmpty() && m_rawPaths.contains(normalizeLocalPath(path));
}

bool NoteStore::currentRawMode() const {
    return m_current && m_rawPaths.contains(m_current->path());
}

void NoteStore::setCurrentRawMode(bool raw) {
    if (!m_current) return;
    const QString path = m_current->path();
    const bool wasRaw = m_rawPaths.contains(path);
    if (raw == wasRaw) return;
    if (raw) m_rawPaths.insert(path);
    else m_rawPaths.remove(path);
    for (auto *editor : m_editors) {
        if (editor) editor->setFoldSoftBreaks(!raw);
    }
    scheduleSaveSession();
    emit rawModeChanged();
}

bool NoteStore::toggleCurrentRawMode() {
    if (!m_current) return false;
    setCurrentRawMode(!currentRawMode());
    return currentRawMode();
}

QStringList NoteStore::orderedPaths() const {
    QStringList all = m_openExternalPaths;
    all.append(m_notePaths);
    return all;
}

int NoteStore::currentIndex() const {
    if (!m_current) return -1;
    return orderedPaths().indexOf(m_current->path());
}

bool NoteStore::fail(const QString &message) {
    m_error = message;
    emit errorChanged();
    return false;
}

void NoteStore::clearError() {
    if (m_error.isEmpty()) return;
    m_error.clear();
    emit errorChanged();
}

void NoteStore::setFilterText(const QString &filter) {
    if (filter == m_filterText) return;
    m_filterText = filter;
    emit listChanged();
}

bool NoteStore::matchesFilter(const QString &path, const QString &title, const QString &preview) const {
    const QString needle = m_filterText.trimmed();
    if (needle.isEmpty()) return true;
    if (title.contains(needle, Qt::CaseInsensitive)) return true;
    if (QFileInfo(path).fileName().contains(needle, Qt::CaseInsensitive)) return true;
    if (preview.contains(needle, Qt::CaseInsensitive)) return true;
    if (auto *doc = m_documents.value(path)) {
        if (doc->document()->toPlainText().contains(needle, Qt::CaseInsensitive)) return true;
    }
    return false;
}

QString NoteStore::displayFolder(const QString &path) const {
    QString dir = QFileInfo(path).absolutePath();
    const QString home = QDir::homePath();
    if (dir == home) return QStringLiteral("~");
    if (dir.startsWith(home + QLatin1Char('/'))) {
        dir = QStringLiteral("~") + dir.mid(home.size());
    }
    return dir;
}

QVariantMap NoteStore::entryForPath(const QString &path, bool external) const {
    auto *doc = m_documents.value(path);
    QString title;
    QString preview;
    bool dirty = false;
    bool missing = false;
    QDateTime modified;
    QString fileName;
    QString folder;

    if (!external) {
        const auto mtimeIt = m_noteModifiedTimes.constFind(path);
        const int slash = path.lastIndexOf(QLatin1Char('/'));
        fileName = slash >= 0 ? path.mid(slash + 1) : path;
        folder = m_displayDirectory;
        if (doc) {
            title = doc->title();
            preview = doc->preview();
            dirty = doc->dirty();
            modified = doc->modifiedTime();
        } else {
            title = m_cachedTitles.value(path).toString();
            if (title.isEmpty()) {
                const int dot = fileName.lastIndexOf(QLatin1Char('.'));
                title = dot > 0 ? fileName.left(dot) : fileName;
            }
            if (mtimeIt != m_noteModifiedTimes.constEnd()) {
                modified = *mtimeIt;
            } else {
                const QFileInfo file(path);
                missing = !file.exists();
                if (!missing) modified = file.lastModified();
            }
        }
    } else {
        const QFileInfo file(path);
        fileName = file.fileName();
        folder = displayFolder(path);
        missing = !file.exists();
        if (doc) {
            title = doc->title();
            preview = doc->preview();
            dirty = doc->dirty();
            modified = doc->modifiedTime();
        } else {
            // Use the last known title even after an external edit. Opening the
            // file refreshes it without reading dormant notes during startup.
            title = m_cachedTitles.value(path).toString();
            if (title.isEmpty()) title = missing ? fileName : file.completeBaseName();
            if (!missing) modified = file.lastModified();
        }
    }

    QVariantMap item;
    item.insert(QStringLiteral("path"), path);
    item.insert(QStringLiteral("name"), fileName);
    item.insert(QStringLiteral("title"), title);
    item.insert(QStringLiteral("preview"), preview);
    item.insert(QStringLiteral("folder"), folder);
    item.insert(QStringLiteral("modified"), modified.isValid() ? modified.toString(QStringLiteral("MMM d, HH:mm")) : QString());
    item.insert(QStringLiteral("dirty"), dirty);
    item.insert(QStringLiteral("missing"), missing);
    item.insert(QStringLiteral("external"), external);
    item.insert(QStringLiteral("active"), m_current && m_current->path() == path);
    return item;
}

QVariantList NoteStore::openFiles() const {
    QVariantList result;
    for (const auto &path : m_openExternalPaths) {
        const auto item = entryForPath(path, true);
        if (matchesFilter(path, item.value(QStringLiteral("title")).toString(), item.value(QStringLiteral("preview")).toString())) {
            result.append(item);
        }
    }
    return result;
}

QVariantList NoteStore::notes() const {
    QVariantList result;
    for (const auto &path : m_notePaths) {
        const auto item = entryForPath(path, false);
        if (matchesFilter(path, item.value(QStringLiteral("title")).toString(), item.value(QStringLiteral("preview")).toString())) {
            result.append(item);
        }
    }
    return result;
}

void NoteStore::loadSession() {
    if (m_sessionLoaded) return;
    m_sessionLoaded = true;
    QSettings session(QSettings::IniFormat, QSettings::UserScope, QStringLiteral("deskmd"), QStringLiteral("session"));
    const QStringList savedExternal = session.value(QStringLiteral("openExternalFiles")).toStringList();
    m_openExternalPaths.clear();
    for (const auto &raw : savedExternal) {
        const QString normalized = normalizeLocalPath(raw);
        if (normalized.isEmpty()) continue;
        if (isInNotesDirectory(normalized)) continue;
        if (!m_openExternalPaths.contains(normalized)) {
            m_openExternalPaths.append(normalized);
        }
    }
    m_cachedTitles = session.value(QStringLiteral("cachedTitles")).toMap();
    m_readingPositions = session.value(QStringLiteral("readingPositions")).toMap();
    m_lastActivePath = normalizeLocalPath(session.value(QStringLiteral("lastActivePath")).toString());
    const QStringList savedRaw = session.value(QStringLiteral("rawFiles")).toStringList();
    m_rawPaths.clear();
    for (const auto &raw : savedRaw) {
        const QString normalized = normalizeLocalPath(raw);
        if (!normalized.isEmpty()) m_rawPaths.insert(normalized);
    }
}

void NoteStore::rememberPosition(int cursor, int scrollY) {
    if (!m_current) return;
    // Keep scrolling and typing in memory. The normal session save handles disk I/O.
    const QPoint position(qMax(0, cursor), qMax(0, scrollY));
    if (position.isNull()) m_readingPositions.remove(currentPath());
    else m_readingPositions.insert(currentPath(), position);
}

QPoint NoteStore::readingPosition() const {
    return m_readingPositions.value(currentPath()).toPoint();
}

void NoteStore::scheduleSaveSession() {
    m_sessionSaveTimer.start();
}

void NoteStore::saveSession() const {
    if (m_directory.isEmpty()) return;
    QSettings session(QSettings::IniFormat, QSettings::UserScope, QStringLiteral("deskmd"), QStringLiteral("session"));
    session.setValue(QStringLiteral("openExternalFiles"), m_openExternalPaths);
    QStringList trackedRaw;
    const QStringList tracked = orderedPaths();
    for (const auto &p : m_rawPaths) {
        if (tracked.contains(p)) trackedRaw.append(p);
    }
    trackedRaw.sort();
    session.setValue(QStringLiteral("rawFiles"), trackedRaw);
    session.setValue(QStringLiteral("cachedTitles"), m_cachedTitles);
    session.setValue(QStringLiteral("readingPositions"), m_readingPositions);
    if (m_current) {
        session.setValue(QStringLiteral("lastActivePath"), m_current->path());
    }
    session.sync();
}

bool NoteStore::initialize(const QString &directory, const QStringList &initialFiles) {
    QString path = directory.isEmpty() ? defaultDocumentsNotesDir() : normalizeLocalPath(directory);
    if (path.isEmpty() || !QDir::isAbsolutePath(path)) {
        return fail(QStringLiteral("Notes directory must be an absolute path."));
    }
    if (!ensureDirectory(path)) {
        return fail(QStringLiteral("Cannot create notes directory: ") + path);
    }
    m_directory = path;
    m_displayDirectory = displayFolder(path + QStringLiteral("/_"));
    emit directoryChanged();
    loadSession();
    const bool ready = refreshPaths(initialFiles);
    if (!initialFiles.isEmpty() && !QFileInfo(normalizeLocalPath(initialFiles.last())).isFile()) {
        return fail(QStringLiteral("File does not exist: ") + initialFiles.last());
    }
    return ready;
}

bool NoteStore::setNotesDirectory(const QString &directory) {
    const QString path = normalizeLocalPath(directory);
    if (path.isEmpty() || !QDir::isAbsolutePath(path)) {
        return fail(QStringLiteral("Notes directory must be an absolute path."));
    }
    if (path == m_directory) return true;
    if (!saveAll()) return false;
    if (!ensureDirectory(path)) {
        return fail(QStringLiteral("Cannot create notes directory: ") + path);
    }

    const QString oldDir = m_directory;
    m_directory = path;
    m_displayDirectory = displayFolder(path + QStringLiteral("/_"));

    // Remove cached documents from old notes directory unless they are open external files.
    for (auto it = m_documents.begin(); it != m_documents.end();) {
        if (!m_openExternalPaths.contains(it.key()) && QDir::cleanPath(QFileInfo(it.key()).absolutePath()) == oldDir) {
            if (m_current == it.value()) m_current = nullptr;
            it.value()->deleteLater();
            it = m_documents.erase(it);
        } else {
            ++it;
        }
    }
    // Any previously open external file now inside the new notes dir transitions cleanly to Notes.
    m_openExternalPaths.erase(
        std::remove_if(m_openExternalPaths.begin(), m_openExternalPaths.end(),
                       [this](const QString &p) { return isInNotesDirectory(p); }),
        m_openExternalPaths.end());

    emit directoryChanged();
    const bool ok = refresh();
    saveSession();
    return ok;
}

void NoteStore::watchFiles() {
    QSet<QString> desired;
    if (!m_directory.isEmpty() && QFile::exists(m_directory)) {
        desired.insert(m_directory);
        const QString parent = QFileInfo(m_directory).absolutePath();
        if (QFile::exists(parent)) desired.insert(parent);
    }
    // Only the active buffer needs live reload. Other files are read on selection.
    if (m_current) {
        const QString path = currentPath();
        if (QFile::exists(path)) desired.insert(path);
        const QString parent = QFileInfo(path).absolutePath();
        if (QFile::exists(parent)) desired.insert(parent);
    }

    // Query QFileSystemWatcher's live set so paths dropped by inotify after an
    // atomic rename-over-target save are automatically re-watched.
    QSet<QString> active;
    for (const auto &f : m_watcher.files()) active.insert(f);
    for (const auto &d : m_watcher.directories()) active.insert(d);
    if (desired == active) return;

    const auto toRemove = (active - desired).values();
    if (!toRemove.isEmpty()) m_watcher.removePaths(toRemove);
    const auto toAdd = (desired - active).values();
    if (!toAdd.isEmpty()) m_watcher.addPaths(toAdd);
}

void NoteStore::cacheTitle(const NoteDocument *doc) {
    // Only persist titles from a successful load or save. A filename fallback
    // should follow a rename, so leave it out of the cache.
    if (doc->dirty()) return;
    const QString title = doc->contentTitle();
    const QString &path = doc->path();
    if (title == m_cachedTitles.value(path).toString()) return;
    if (title.isEmpty()) m_cachedTitles.remove(path);
    else m_cachedTitles.insert(path, title);
    scheduleSaveSession();
}

NoteDocument *NoteStore::ensureLoaded(const QString &path) {
    if (auto *existing = m_documents.value(path)) {
        if (!existing->reload(false)) {
            fail(existing->error());
            return nullptr;
        }
        return existing;
    }
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        fail(QStringLiteral("Cannot read file: ") + file.errorString());
        return nullptr;
    }
    const auto bytes = file.readAll();
    if (file.error() != QFile::NoError) {
        fail(QStringLiteral("Cannot read file: ") + file.errorString());
        return nullptr;
    }
    QStringDecoder decoder(QStringDecoder::Utf8);
    const QString content = decoder(bytes);
    if (decoder.hasError()) {
        fail(QStringLiteral("This file is not valid UTF-8; it has been left untouched."));
        return nullptr;
    }
    auto *doc = new NoteDocument(path, bytes, content, this);
    m_documents.insert(path, doc);
    cacheTitle(doc);
    connect(doc, &NoteDocument::textChanged, this, [this, doc] {
        if (doc == m_current) {
            emit textChanged();
            emit statsChanged();
        }
    });
    connect(doc, &NoteDocument::dirtyChanged, this, [this, doc] {
        if (doc == m_current) emit dirtyChanged();
        emit listChanged();
    });
    connect(doc, &NoteDocument::errorChanged, this, [this, doc] {
        if (doc == m_current) emit errorChanged();
    });
    connect(doc, &NoteDocument::metadataChanged, this, [this, doc] {
        cacheTitle(doc);
        if (doc == m_current) {
            emit statsChanged();
        }
        m_listRefresh.start();
    });
    return doc;
}

bool NoteStore::activatePath(const QString &path, bool persistSession) {
    auto *doc = ensureLoaded(path);
    if (!doc) return false;
    m_current = doc;
    m_lastActivePath = path;
    watchFiles();
    clearError();
    if (persistSession) scheduleSaveSession();
    emit currentChanged();
    emit rawModeChanged();
    emit textChanged();
    emit dirtyChanged();
    emit statsChanged();
    emit listChanged();
    return true;
}

bool NoteStore::refresh() {
    return refreshPaths({});
}

bool NoteStore::refreshPaths(const QStringList &initialFiles) {
    if (m_directory.isEmpty()) return false;
    if (!QDir(m_directory).exists()) {
        return fail(QStringLiteral("The notes directory is unavailable: ") + m_directory);
    }

    const QString selected = currentPath();
    auto entries = QDir(m_directory).entryInfoList({QStringLiteral("*.md"), QStringLiteral("*.markdown")}, QDir::Files, QDir::Unsorted);
    auto sortKey = [](const QFileInfo &file) {
        return file.lastModified();
    };
    std::stable_sort(entries.begin(), entries.end(), [&](const auto &a, const auto &b) {
        const auto ma = sortKey(a);
        const auto mb = sortKey(b);
        if (ma != mb) return ma > mb; // Most recently modified first.
        return a.fileName().compare(b.fileName(), Qt::CaseInsensitive) < 0;
    });

    QStringList newNotePaths;
    newNotePaths.reserve(entries.size());
    QHash<QString, QDateTime> newModifiedTimes;
    newModifiedTimes.reserve(entries.size());
    for (const auto &entry : entries) {
        const QString clean = QDir::cleanPath(entry.absoluteFilePath());
        newNotePaths.append(clean);
        newModifiedTimes.insert(clean, entry.lastModified());
    }

    if (m_current && isInNotesDirectory(selected) && !newNotePaths.contains(selected) && m_current->dirty()) {
        watchFiles();
        return fail(QStringLiteral("This note was removed outside DeskMD. Its pending edits remain open."));
    }

    m_notePaths = newNotePaths;
    m_noteModifiedTimes = std::move(newModifiedTimes);

    // A launch with explicit paths should never read the previous session's
    // active document first. Only open the final requested file in the editor.
    QString requested;
    for (const auto &file : initialFiles) {
        const QString path = normalizeLocalPath(file);
        if (!QFileInfo(path).isFile()) continue;
        auto &paths = isInNotesDirectory(path) ? m_notePaths : m_openExternalPaths;
        if (!paths.contains(path)) paths.prepend(path);
        requested = path;
    }

    // Only keep per-file state for documents still in the sidebar.
    const auto all = orderedPaths();
    const QSet<QString> tracked(all.cbegin(), all.cend());
    m_cachedTitles.removeIf([&tracked](auto it) { return !tracked.contains(it.key()); });
    for (auto it = m_readingPositions.begin(); it != m_readingPositions.end();) {
        if (!tracked.contains(it.key())) it = m_readingPositions.erase(it);
        else ++it;
    }
    for (auto it = m_rawPaths.begin(); it != m_rawPaths.end();) {
        if (!tracked.contains(*it)) it = m_rawPaths.erase(it);
        else ++it;
    }

    if (!requested.isEmpty()) return activatePath(requested);
    watchFiles();
    if (all.isEmpty()) {
        m_current = nullptr;
        emit listChanged();
        return newNote();
    }

    if (!selected.isEmpty() && all.contains(selected)) {
        emit listChanged();
        emit statsChanged();
        if (QFileInfo::exists(selected) && m_current) {
            return m_current->reload(false);
        }
        return true;
    }

    // First startup or previously selected note was deleted externally: restore last active or pick first.
    if (!m_lastActivePath.isEmpty() && all.contains(m_lastActivePath) && QFileInfo::exists(m_lastActivePath)) {
        return activatePath(m_lastActivePath, false);
    }

    for (const auto &candidate : all) {
        if (QFileInfo::exists(candidate)) {
            return activatePath(candidate, false);
        }
    }

    emit listChanged();
    return false;
}

void NoteStore::attachEditor(QQuickTextDocument *editor) {
    if (!editor || !m_current) return;
    if (auto *previous = m_editors.take(editor)) delete previous;
    auto *attachment = new NoteEditor(editor, m_current, !currentRawMode());
    m_editors.insert(editor, attachment);
    connect(attachment, &QObject::destroyed, this, [this, editor, attachment] {
        if (m_editors.value(editor) == attachment) m_editors.remove(editor);
    });
}

bool NoteStore::save() {
    if (!m_current) return true;
    return m_current->save(false);
}

bool NoteStore::saveAll() {
    bool success = true;
    for (auto *doc : m_documents) {
        if (!doc->save(false)) success = false;
    }
    return success;
}

bool NoteStore::saveAs(const QString &destination) {
    if (!m_current) return false;
    QString target = normalizeLocalPath(destination);
    if (target.isEmpty()) return false;
    if (!target.endsWith(QStringLiteral(".md"), Qt::CaseInsensitive) &&
        !target.endsWith(QStringLiteral(".markdown"), Qt::CaseInsensitive) &&
        !target.endsWith(QStringLiteral(".txt"), Qt::CaseInsensitive)) {
        target += QStringLiteral(".md");
    }
    const QByteArray bytes = m_current->document()->toPlainText().toUtf8();
    QSaveFile file(target);
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit()) {
        return fail(QStringLiteral("Could not save file: ") + file.errorString());
    }
    return openFile(target);
}

bool NoteStore::overwriteConflict() {
    if (!m_current) return false;
    return m_current->save(true);
}

bool NoteStore::reloadConflict() {
    if (!m_current) return false;
    return m_current->reload(true);
}

bool NoteStore::newNote(const QString &title) {
    if (m_directory.isEmpty() || !save()) return false;
    if (!ensureDirectory(m_directory)) {
        return fail(QStringLiteral("Cannot access notes directory: ") + m_directory);
    }

    QString base = sanitizeFileName(title);
    if (base.isEmpty()) {
        base = QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd_HH-mm-ss"));
    }
    QString fileName = base + QStringLiteral(".md");
    QString fullPath = QDir(m_directory).filePath(fileName);
    int suffix = 1;
    while (QFileInfo::exists(fullPath)) {
        fileName = QStringLiteral("%1_%2.md").arg(base).arg(++suffix);
        fullPath = QDir(m_directory).filePath(fileName);
    }

    QFile file(fullPath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::NewOnly)) {
        return fail(QStringLiteral("Cannot create note: ") + file.errorString());
    }
    if (!title.trimmed().isEmpty()) {
        const QByteArray heading = (QStringLiteral("# ") + title.trimmed() + QStringLiteral("\n\n")).toUtf8();
        file.write(heading);
    }
    file.close();

    m_notePaths.prepend(fullPath);
    m_noteModifiedTimes.insert(fullPath, QFileInfo(fullPath).lastModified());
    return activatePath(fullPath);
}

bool NoteStore::openFile(const QString &pathOrUrl) {
    const QString path = normalizeLocalPath(pathOrUrl);
    if (path.isEmpty()) return false;
    if (!QFileInfo::exists(path) || !QFileInfo(path).isFile()) {
        return fail(QStringLiteral("File does not exist: ") + path);
    }
    if (m_current && m_current->path() != path && !save()) return false;

    if (isInNotesDirectory(path)) {
        if (!m_notePaths.contains(path)) m_notePaths.prepend(path);
    } else if (!m_openExternalPaths.contains(path)) {
        m_openExternalPaths.prepend(path);
    }
    const bool ok = activatePath(path);
    if (!ok && !isInNotesDirectory(path)) {
        m_openExternalPaths.removeAll(path);
        emit listChanged();
    }
    return ok;
}

bool NoteStore::closeOpenFile(const QString &path, bool force) {
    const QString normalized = normalizeLocalPath(path);
    const int idx = m_openExternalPaths.indexOf(normalized);
    if (idx < 0) return false;

    const bool existsOnDisk = QFileInfo::exists(normalized);
    if (auto *doc = m_documents.value(normalized)) {
        if (doc->dirty() && !force && existsOnDisk && !doc->save(false)) {
            return false;
        }
    }

    const bool wasActive = (m_current && m_current->path() == normalized);
    m_openExternalPaths.removeAt(idx);
    m_rawPaths.remove(normalized);
    m_cachedTitles.remove(normalized);
    m_readingPositions.remove(normalized);
    if (auto *doc = m_documents.take(normalized)) {
        if (m_current == doc) m_current = nullptr;
        doc->deleteLater();
    }
    clearError();
    watchFiles();
    saveSession();

    if (wasActive || !m_current) {
        const QStringList all = orderedPaths();
        if (!all.isEmpty()) {
            // Prefer the nearest existing document so another missing file never stalls switching.
            const int start = qMin(idx, int(all.size()) - 1);
            for (int offset = 0; offset < all.size(); ++offset) {
                const int forward = start + offset;
                if (forward < all.size() && QFileInfo::exists(all.at(forward))) {
                    return activatePath(all.at(forward));
                }
                const int backward = start - offset;
                if (offset > 0 && backward >= 0 && QFileInfo::exists(all.at(backward))) {
                    return activatePath(all.at(backward));
                }
            }
        }
        emit listChanged();
        return newNote();
    }
    emit listChanged();
    return true;
}

bool NoteStore::closeCurrent(bool force) {
    if (!m_current) return false;
    if (currentIsExternal()) {
        return closeOpenFile(m_current->path(), force);
    }
    return false;
}

bool NoteStore::selectPath(const QString &path) {
    const QString normalized = normalizeLocalPath(path);
    if (normalized.isEmpty()) return false;
    if (m_current && m_current->path() == normalized) return true;
    if (m_current && !save()) return false;
    if (!m_openExternalPaths.contains(normalized) && !m_notePaths.contains(normalized)) {
        return openFile(normalized);
    }
    return activatePath(normalized);
}

bool NoteStore::navigate(int delta) {
    const QStringList all = orderedPaths();
    if (all.isEmpty()) return false;
    const int index = currentIndex() + delta;
    if (index < 0 || index >= all.size()) return false;
    return selectPath(all.at(index));
}

bool NoteStore::renameNote(const QString &path, const QString &newName) {
    const QString normalized = normalizeLocalPath(path);
    if (!isInNotesDirectory(normalized)) {
        return fail(QStringLiteral("Only notes inside your notes folder can be renamed here."));
    }
    const QString clean = sanitizeFileName(newName);
    if (clean.isEmpty()) {
        return fail(QStringLiteral("Please enter a valid file name."));
    }
    const QString target = QDir(m_directory).filePath(clean + QStringLiteral(".md"));
    if (target == normalized) return true;
    if (QFileInfo::exists(target)) {
        return fail(QStringLiteral("A note with that name already exists."));
    }
    if (auto *doc = m_documents.value(normalized)) {
        if (!doc->save(false)) return false;
    }
    const bool wasCurrent = m_current && m_current->path() == normalized;
    if (!QFile::rename(normalized, target)) {
        return fail(QStringLiteral("Could not rename note."));
    }
    if (auto *oldDoc = m_documents.take(normalized)) {
        if (m_current == oldDoc) m_current = nullptr;
        oldDoc->deleteLater();
    }
    if (m_cachedTitles.contains(normalized)) {
        m_cachedTitles.insert(target, m_cachedTitles.take(normalized));
    }
    if (m_readingPositions.contains(normalized)) {
        m_readingPositions.insert(target, m_readingPositions.take(normalized));
    }
    if (m_rawPaths.remove(normalized)) {
        m_rawPaths.insert(target);
    }
    const int idx = m_notePaths.indexOf(normalized);
    if (idx >= 0) m_notePaths[idx] = target;
    else m_notePaths.prepend(target);
    m_noteModifiedTimes.remove(normalized);
    m_noteModifiedTimes.insert(target, QFileInfo(target).lastModified());
    watchFiles();
    if (wasCurrent) {
        return activatePath(target);
    }
    scheduleSaveSession();
    emit listChanged();
    return true;
}

bool NoteStore::deleteNote(const QString &path) {
    const QString normalized = normalizeLocalPath(path);
    if (!isInNotesDirectory(normalized)) {
        return fail(QStringLiteral("External project files cannot be deleted from DeskMD. Close them instead."));
    }
    if (auto *doc = m_documents.value(normalized)) {
        if (!doc->save(false)) return false;
    }
    const QString trash = QDir(m_directory).filePath(QStringLiteral(".trash"));
    if (!ensureDirectory(trash)) {
        return fail(QStringLiteral("Cannot create .trash folder inside notes directory."));
    }
    QString target = QDir(trash).filePath(QFileInfo(normalized).fileName());
    if (QFileInfo::exists(target)) {
        target += QLatin1Char('.') + QUuid::createUuid().toString(QUuid::Id128).left(8);
    }
    if (!QFile::rename(normalized, target)) {
        return fail(QStringLiteral("Cannot move this note to .trash; the note has been kept."));
    }
    const bool wasCurrent = m_current && m_current->path() == normalized;
    const int idx = m_notePaths.indexOf(normalized);
    if (idx >= 0) m_notePaths.removeAt(idx);
    m_noteModifiedTimes.remove(normalized);
    m_rawPaths.remove(normalized);
    m_cachedTitles.remove(normalized);
    m_readingPositions.remove(normalized);
    if (auto *oldDoc = m_documents.take(normalized)) {
        if (m_current == oldDoc) m_current = nullptr;
        oldDoc->deleteLater();
    }
    watchFiles();
    saveSession();
    if (wasCurrent) {
        if (!m_notePaths.isEmpty()) {
            return activatePath(m_notePaths.at(qMin(qMax(0, idx), m_notePaths.size() - 1)));
        }
        if (!m_openExternalPaths.isEmpty()) {
            return activatePath(m_openExternalPaths.first());
        }
        return newNote();
    }
    emit listChanged();
    return true;
}

bool NoteStore::deleteCurrent() {
    if (!m_current) return false;
    return deleteNote(m_current->path());
}

QString NoteStore::importImage(const QString &sourcePathOrUrl) {
    const QString src = normalizeLocalPath(sourcePathOrUrl);
    if (src.isEmpty() || !QFileInfo::exists(src)) return {};
    const QString baseDir = currentDirectory();
    if (baseDir.isEmpty()) return {};

    // If image is already inside or beneath the document's directory, link it relatively without copying.
    const QDir docDir(baseDir);
    const QString rel = docDir.relativeFilePath(src);
    if (!rel.startsWith(QStringLiteral("..")) && !QDir::isAbsolutePath(rel)) {
        const QString alt = QFileInfo(src).completeBaseName();
        return QStringLiteral("![%1](%2)").arg(alt, QString::fromUtf8(QUrl::toPercentEncoding(rel, "/._-")));
    }

    const QString assetsDir = docDir.filePath(QStringLiteral("assets"));
    if (!ensureDirectory(assetsDir)) return {};
    const QFileInfo srcInfo(src);
    QString destName = srcInfo.fileName();
    QString destPath = QDir(assetsDir).filePath(destName);
    int suffix = 1;
    while (QFileInfo::exists(destPath)) {
        destName = QStringLiteral("%1_%2.%3")
            .arg(srcInfo.completeBaseName())
            .arg(++suffix)
            .arg(srcInfo.suffix());
        destPath = QDir(assetsDir).filePath(destName);
    }
    if (!QFile::copy(src, destPath)) return {};
    const QString alt = srcInfo.completeBaseName();
    const QString relOut = QStringLiteral("assets/") + destName;
    return QStringLiteral("![%1](%2)").arg(alt, QString::fromUtf8(QUrl::toPercentEncoding(relOut, "/._-")));
}

bool NoteStore::hasClipboardImage() const {
    if (!QGuiApplication::clipboard()) return false;
    return !QGuiApplication::clipboard()->image().isNull();
}

QString NoteStore::pasteClipboardImage() {
    if (!QGuiApplication::clipboard()) return {};
    const QImage image = QGuiApplication::clipboard()->image();
    if (image.isNull()) return {};
    const QString baseDir = currentDirectory();
    if (baseDir.isEmpty()) return {};
    const QString assetsDir = QDir(baseDir).filePath(QStringLiteral("assets"));
    if (!ensureDirectory(assetsDir)) return {};
    const QString name = QStringLiteral("image_%1.png")
        .arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd_HHmmss_zzz")));
    const QString destPath = QDir(assetsDir).filePath(name);
    if (!image.save(destPath, "PNG")) return {};
    return QStringLiteral("![image](assets/%1)").arg(name);
}

QVariantMap NoteStore::resolveLink(const QString &href) const {
    const QString trimmed = href.trimmed();
    if (trimmed.isEmpty()) return {{QStringLiteral("kind"), QStringLiteral("none")}};

    // Same-document heading anchor: #section-name
    if (trimmed.startsWith(QLatin1Char('#'))) {
        return {
            {QStringLiteral("kind"), QStringLiteral("anchor")},
            {QStringLiteral("fragment"), trimmed.mid(1)}
        };
    }

    // Explicit web/external URI scheme (excluding file://)
    static const QRegularExpression schemeRe(QStringLiteral(R"(^([a-z][a-z0-9+.-]*):)"), QRegularExpression::CaseInsensitiveOption);
    const auto schemeMatch = schemeRe.match(trimmed);
    if (schemeMatch.hasMatch() && schemeMatch.captured(1).compare(QLatin1String("file"), Qt::CaseInsensitive) != 0) {
        return {
            {QStringLiteral("kind"), QStringLiteral("external")},
            {QStringLiteral("url"), trimmed}
        };
    }
    if (trimmed.startsWith(QLatin1String("www."), Qt::CaseInsensitive)) {
        return {
            {QStringLiteral("kind"), QStringLiteral("external")},
            {QStringLiteral("url"), QStringLiteral("https://") + trimmed}
        };
    }

    // Local relative/absolute path with optional #fragment (e.g. docs/CLI_AND_API.md#options)
    QString rawPath = trimmed;
    QString fragment;
    const int hashIdx = rawPath.indexOf(QLatin1Char('#'));
    if (hashIdx >= 0) {
        fragment = rawPath.mid(hashIdx + 1);
        rawPath = rawPath.left(hashIdx);
    }

    auto resolveLocal = [&](const QString &candidate) -> QString {
        QString p = candidate;
        if (p.startsWith(QLatin1String("file://"), Qt::CaseInsensitive)) {
            p = QUrl(p).toLocalFile();
        } else if (p.startsWith(QLatin1String("~/"))) {
            p.replace(0, 1, QDir::homePath());
        } else if (!QDir::isAbsolutePath(p)) {
            const QString base = currentDirectory();
            if (!base.isEmpty()) p = QDir(base).filePath(p);
        }
        p = QDir::cleanPath(p);
        return QFileInfo::exists(p) ? p : QString();
    };

    QString resolved = resolveLocal(rawPath);
    if (resolved.isEmpty() && rawPath.contains(QLatin1Char('%'))) {
        const QString unescaped = QUrl::fromPercentEncoding(rawPath.toUtf8());
        if (unescaped != rawPath) resolved = resolveLocal(unescaped);
    }

    if (!resolved.isEmpty()) {
        const QFileInfo fi(resolved);
        const QString ext = fi.suffix().toLower();
        if (fi.isFile() && (ext == QLatin1String("md") || ext == QLatin1String("markdown") || ext == QLatin1String("txt"))) {
            return {
                {QStringLiteral("kind"), QStringLiteral("markdown")},
                {QStringLiteral("path"), resolved},
                {QStringLiteral("fragment"), fragment}
            };
        }
        return {
            {QStringLiteral("kind"), QStringLiteral("external")},
            {QStringLiteral("url"), QUrl::fromLocalFile(resolved).toString()}
        };
    }

    // Fallback for bare hostnames or unresolved links.
    return {
        {QStringLiteral("kind"), QStringLiteral("external")},
        {QStringLiteral("url"), trimmed.contains(QLatin1String("://")) ? trimmed : QStringLiteral("https://") + trimmed}
    };
}

void NoteStore::copyPathToClipboard(const QString &path) const {
    if (auto *cb = QGuiApplication::clipboard()) {
        cb->setText(path);
    }
}

void NoteStore::revealInFileManager(const QString &path) const {
    const QFileInfo info(path);
    const QString folder = info.isDir() ? info.absoluteFilePath() : info.absolutePath();
    if (!folder.isEmpty()) {
        QDesktopServices::openUrl(QUrl::fromLocalFile(folder));
    }
}
