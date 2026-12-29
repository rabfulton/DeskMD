#pragma once
#include <QList>
#include <QObject>
#include <QPair>
#include <QPointer>
#include <QQuickTextDocument>
#include "notedocument.h"

// A view has its own Qt Quick layout. This attachment belongs to one note
// for its lifetime and forwards content edits, never an initial empty buffer.
// Soft-wrapped paragraph and list-item newlines (\n) are folded 1-to-1 into
// spaces in the view so hard-wrapped Markdown reflows smoothly without changing
// character offsets or mutating untouched lines on disk.
class NoteEditor : public QObject {
public:
    NoteEditor(QQuickTextDocument *view, NoteDocument *note, bool foldSoftBreaks = true);
    void setFoldSoftBreaks(bool enabled);
    static QString foldSoftBreaks(const QString &raw, QList<QPair<int, int>> *foldedIndents = nullptr);
private:
    void loadView();
    void applyEdit();
    void publishFoldedIndents();
    QPointer<QQuickTextDocument> m_view;
    NoteDocument *const m_note;
    QString m_text;
    QList<QPair<int, int>> m_foldedIndents;
    bool m_foldSoftBreaks = true;
    bool m_applyingEdit = false;
    QMetaObject::Connection m_editConnection;
};
