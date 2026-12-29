#pragma once
#include <QObject>
#include <QPointer>
#include <QQuickTextDocument>
#include "notedocument.h"

// A view has its own Qt Quick layout. This attachment belongs to one note
// for its lifetime and forwards content edits, never an initial empty buffer.
// Soft-wrapped paragraph newlines (\n) are folded 1-to-1 into spaces in the
// view so hard-wrapped Markdown paragraphs reflow smoothly without changing
// character offsets or mutating untouched lines on disk.
class NoteEditor : public QObject {
public:
    NoteEditor(QQuickTextDocument *view, NoteDocument *note, bool foldSoftBreaks = true);
    void setFoldSoftBreaks(bool enabled);
    static QString foldSoftBreaks(const QString &raw);
private:
    void loadView();
    void applyEdit();
    QPointer<QQuickTextDocument> m_view;
    NoteDocument *const m_note;
    QString m_text;
    bool m_foldSoftBreaks = true;
    bool m_applyingEdit = false;
    QMetaObject::Connection m_editConnection;
};
