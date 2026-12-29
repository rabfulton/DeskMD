#include "notedocument.h"

#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStringDecoder>

namespace {
QString stripMarkdownInline(QString text) {
    static const QRegularExpression headingRe(QStringLiteral(R"(^#{1,6}\s+)"));
    static const QRegularExpression taskRe(QStringLiteral(R"(^[-*+]\s+\[[ xX]\]\s+)"));
    static const QRegularExpression listRe(QStringLiteral(R"(^(?:[-*+]|\d+\.)\s+)"));
    static const QRegularExpression quoteRe(QStringLiteral(R"(^>\s+)"));
    static const QRegularExpression linkRe(QStringLiteral(R"(\[([^\]]+)\]\([^)]+\))"));
    static const QRegularExpression wrapRe(QStringLiteral(R"([*_~`]+)"));
    text = text.trimmed();
    text.remove(headingRe);
    text.remove(taskRe);
    text.remove(listRe);
    text.remove(quoteRe);
    text.replace(linkRe, QStringLiteral("\\1"));
    text.remove(wrapRe);
    return text.simplified();
}
}

NoteDocument::NoteDocument(const QString &path, const QByteArray &bytes, const QString &text, QObject *parent)
    : QObject(parent), m_path(path), m_diskBytes(bytes), m_modifiedTime(QFileInfo(path).lastModified()) {
    m_document.setPlainText(text);
    m_document.setModified(false);
    m_savedText = m_observedText = m_document.toPlainText();
    m_autosave.setSingleShot(true);
    m_autosave.setInterval(1500);
    connect(&m_autosave, &QTimer::timeout, this, [this] { save(false); });
    connect(&m_document, &QTextDocument::contentsChanged, this, [this] {
        const auto current = m_document.toPlainText();
        if (current == m_observedText) return; // Formatting is not a content edit.
        m_observedText = current;
        m_contentTitle.reset();
        emit textChanged();
        if (m_loading) return;
        const bool nowDirty = current != m_savedText;
        if (nowDirty != m_dirty) {
            m_dirty = nowDirty;
            emit dirtyChanged();
        }
        if (m_dirty) m_autosave.start();
        else m_autosave.stop();
        emit metadataChanged();
    });
}

QString NoteDocument::fileName() const {
    return QFileInfo(m_path).fileName();
}

QString NoteDocument::directory() const {
    return QFileInfo(m_path).absolutePath();
}

QString NoteDocument::title() const {
    const QString title = contentTitle();
    if (!title.isEmpty()) return title;
    const QString base = QFileInfo(m_path).completeBaseName();
    return base.isEmpty() ? fileName() : base;
}

QString NoteDocument::contentTitle() const {
    // The window, sidebar and session share the same result for this revision.
    if (!m_contentTitle) m_contentTitle = extractTitle();
    return *m_contentTitle;
}

QString NoteDocument::extractTitle() const {
    const auto lines = m_observedText.split(QLatin1Char('\n'));
    int startIdx = 0;
    QString fmTitle;
    if (!lines.isEmpty() && lines[0].trimmed() == QLatin1String("---")) {
        for (int i = 1; i < lines.size(); ++i) {
            const QString t = lines[i].trimmed();
            if (t == QLatin1String("---") || t == QLatin1String("...")) {
                startIdx = i + 1;
                break;
            }
            if (fmTitle.isEmpty() && t.startsWith(QLatin1String("title:"), Qt::CaseInsensitive)) {
                QString v = t.mid(6).trimmed();
                if ((v.startsWith(QLatin1Char('"')) && v.endsWith(QLatin1Char('"'))) ||
                    (v.startsWith(QLatin1Char('\'')) && v.endsWith(QLatin1Char('\'')))) {
                    if (v.size() >= 2) v = v.mid(1, v.size() - 2);
                }
                fmTitle = v.trimmed();
            }
        }
    }
    if (!fmTitle.isEmpty()) return fmTitle.left(80);
    for (int i = startIdx; i < lines.size(); ++i) {
        const QString trimmed = lines[i].trimmed();
        if (trimmed.isEmpty()) continue;
        if (trimmed.startsWith(QLatin1String("---")) || trimmed.startsWith(QLatin1String("```"))) continue;
        const QString cleaned = stripMarkdownInline(trimmed);
        if (!cleaned.isEmpty()) return cleaned.left(80);
    }
    return {};
}

QString NoteDocument::preview() const {
    const auto lines = m_observedText.split(QLatin1Char('\n'));
    int startIdx = 0;
    if (!lines.isEmpty() && lines[0].trimmed() == QLatin1String("---")) {
        for (int i = 1; i < lines.size(); ++i) {
            const QString t = lines[i].trimmed();
            if (t == QLatin1String("---") || t == QLatin1String("...")) {
                startIdx = i + 1;
                break;
            }
        }
    }
    bool skippedFirst = false;
    for (int i = startIdx; i < lines.size(); ++i) {
        const QString trimmed = lines[i].trimmed();
        if (trimmed.isEmpty()) continue;
        if (trimmed.startsWith(QLatin1String("---")) || trimmed.startsWith(QLatin1String("```"))) continue;
        const QString cleaned = stripMarkdownInline(trimmed);
        if (cleaned.isEmpty()) continue;
        if (!skippedFirst) {
            skippedFirst = true;
            continue;
        }
        return cleaned.left(96);
    }
    return {};
}

int NoteDocument::wordCount() const {
    int count = 0;
    bool inWord = false;
    for (const QChar ch : m_observedText) {
        if (ch.isSpace()) {
            inWord = false;
        } else if (!inWord) {
            inWord = true;
            ++count;
        }
    }
    return count;
}

int NoteDocument::charCount() const {
    return m_observedText.size();
}

bool NoteDocument::fail(const QString &error, bool conflict) {
    m_error = error;
    m_conflict = conflict;
    emit errorChanged();
    return false;
}

bool NoteDocument::save(bool forceOverwrite) {
    m_autosave.stop();
    if (!m_dirty && !forceOverwrite) return true;

    QFileDevice::Permissions existingPermissions = QFile::ReadOwner | QFile::WriteOwner;
    const QFileInfo info(m_path);
    if (info.exists()) {
        const auto perms = info.permissions();
        if (perms != QFileDevice::Permissions()) {
            existingPermissions = perms;
        }
    }

    if (!forceOverwrite) {
        QFile disk(m_path);
        if (!disk.open(QIODevice::ReadOnly)) {
            return fail(QStringLiteral("Cannot read file before saving: ") + disk.errorString(), false);
        }
        const auto bytes = disk.readAll();
        if (disk.error() != QFile::NoError) {
            return fail(QStringLiteral("Cannot read file: ") + disk.errorString(), false);
        }
        if (bytes != m_diskBytes) {
            return fail(QStringLiteral("This file changed outside DeskMD while you were editing. Choose Reload or Overwrite."), true);
        }
        disk.close();
    }

    const auto text = m_document.toPlainText();
    const auto output = text.toUtf8();
    QSaveFile file(m_path);
    if (!file.open(QIODevice::WriteOnly)) {
        return fail(QStringLiteral("Could not save: ") + file.errorString(), false);
    }
    file.setPermissions(existingPermissions);
    if (file.write(output) != output.size() || !file.commit()) {
        return fail(QStringLiteral("Could not save: ") + file.errorString(), false);
    }

    m_diskBytes = output;
    m_savedText = text;
    m_modifiedTime = QFileInfo(m_path).lastModified();
    const bool wasDirty = m_dirty;
    const bool hadError = !m_error.isEmpty() || m_conflict;
    m_dirty = false;
    m_conflict = false;
    m_error.clear();
    if (wasDirty) emit dirtyChanged();
    if (hadError) emit errorChanged();
    emit metadataChanged();
    return true;
}

bool NoteDocument::reload(bool forceDiscard) {
    if (m_dirty && !forceDiscard) return true;
    QFile file(m_path);
    if (!file.open(QIODevice::ReadOnly)) {
        return fail(QStringLiteral("Cannot read file: ") + file.errorString(), false);
    }
    const auto bytes = file.readAll();
    if (file.error() != QFile::NoError) {
        return fail(QStringLiteral("Cannot read file: ") + file.errorString(), false);
    }
    if (bytes == m_diskBytes && !forceDiscard) {
        if (!m_error.isEmpty() || m_conflict) {
            m_error.clear();
            m_conflict = false;
            emit errorChanged();
        }
        return true;
    }
    QStringDecoder decoder(QStringDecoder::Utf8);
    const QString text = decoder(bytes);
    if (decoder.hasError()) {
        return fail(QStringLiteral("This file is not valid UTF-8; it has been left untouched."), false);
    }
    m_autosave.stop();
    m_loading = true;
    m_document.setPlainText(text);
    m_document.setModified(false);
    m_loading = false;
    m_diskBytes = bytes;
    m_savedText = m_observedText = m_document.toPlainText();
    m_modifiedTime = QFileInfo(m_path).lastModified();
    const bool wasDirty = m_dirty;
    m_dirty = false;
    m_conflict = false;
    m_error.clear();
    if (wasDirty) emit dirtyChanged();
    emit errorChanged();
    emit textChanged();
    emit metadataChanged();
    return true;
}
