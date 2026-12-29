#pragma once

#include <QDateTime>
#include <QObject>
#include <QTextDocument>
#include <QTimer>
#include <optional>

// One file, one document, one save destination for the document's lifetime.
// Views forward edits to this document; their layouts remain private.
class NoteDocument : public QObject {
    Q_OBJECT
public:
    explicit NoteDocument(const QString &path, const QByteArray &bytes, const QString &text, QObject *parent = nullptr);
    QTextDocument *document() { return &m_document; }
    const QTextDocument *document() const { return &m_document; }
    const QString &path() const { return m_path; }
    QString fileName() const;
    QString directory() const;
    QString title() const;
    QString contentTitle() const;
    QString preview() const;
    QDateTime modifiedTime() const { return m_modifiedTime; }
    int wordCount() const;
    int charCount() const;
    bool dirty() const { return m_dirty; }
    bool hasConflict() const { return m_conflict; }
    QString error() const { return m_error; }
    bool save(bool forceOverwrite = false);
    bool reload(bool forceDiscard = false);
signals:
    void textChanged();
    void dirtyChanged();
    void errorChanged();
    void metadataChanged();
private:
    QString extractTitle() const;
    bool fail(const QString &error, bool conflict = false);
    const QString m_path;
    QTextDocument m_document;
    QByteArray m_diskBytes;
    QString m_savedText, m_observedText, m_error;
    mutable std::optional<QString> m_contentTitle;
    QDateTime m_modifiedTime;
    bool m_dirty = false;
    bool m_conflict = false;
    bool m_loading = false;
    QTimer m_autosave;
};
