#include "noteeditor.h"

#include <QRegularExpression>
#include <QTextCursor>

namespace {
bool isPlainParagraphLine(const QString &line) {
    if (line.isEmpty()) return false;
    if (line.startsWith(QLatin1String("    ")) || line.startsWith(QLatin1Char('\t'))) return false;
    const QString trimmed = line.trimmed();
    if (trimmed.isEmpty()) return false;

    const QChar first = trimmed.at(0);
    if (first == QLatin1Char('>') || first == QLatin1Char('|')) return false;
    if (trimmed.startsWith(QLatin1String("```")) || trimmed.startsWith(QLatin1String("~~~"))) return false;
    if (trimmed.startsWith(QLatin1String("![")) || trimmed.startsWith(QLatin1String("[!["))) return false;
    if (first == QLatin1Char('#')) {
        static const QRegularExpression headingRe(QStringLiteral(R"(^#{1,6}(?:\s|$))"));
        if (headingRe.match(trimmed).hasMatch()) return false;
    }
    if (first == QLatin1Char('-') || first == QLatin1Char('*') || first == QLatin1Char('+')) {
        static const QRegularExpression listOrRuleRe(QStringLiteral(R"(^(?:[-*+]\s+|[-*_]{3,}\s*$|[-=]{2,}\s*$))"));
        if (listOrRuleRe.match(trimmed).hasMatch()) return false;
    }
    if (first == QLatin1Char('=')) {
        static const QRegularExpression setextRe(QStringLiteral(R"(^=+\s*$)"));
        if (setextRe.match(trimmed).hasMatch()) return false;
    }
    if (first.isDigit()) {
        static const QRegularExpression orderedRe(QStringLiteral(R"(^\d+\.\s+)"));
        if (orderedRe.match(trimmed).hasMatch()) return false;
    }
    if (first == QLatin1Char('[')) {
        static const QRegularExpression refDefRe(QStringLiteral(R"(^\[[^\]]+\]:\s*\S+)"));
        if (refDefRe.match(trimmed).hasMatch()) return false;
    }
    return true;
}

bool endsWithHardBreak(const QString &line) {
    return line.endsWith(QLatin1String("  ")) || line.endsWith(QLatin1Char('\\'));
}
}

QString NoteEditor::foldSoftBreaks(const QString &raw) {
    if (!raw.contains(QLatin1Char('\n'))) return raw;

    QString out = raw;
    static const QRegularExpression fenceRe(QStringLiteral(R"(^\s{0,3}(`{3,}|~{3,})(.*)$)"));

    // Split into line ranges [start, end) while preserving exact indices in `out`.
    struct LineSpan { int start; int end; };
    QList<LineSpan> lines;
    int pos = 0;
    const int total = raw.size();
    while (pos <= total) {
        const int nl = raw.indexOf(QLatin1Char('\n'), pos);
        if (nl < 0) {
            lines.append({pos, total});
            break;
        }
        lines.append({pos, nl});
        pos = nl + 1;
    }

    // Detect valid YAML front matter (--- on line 0 closed by --- or ...).
    int fmEndLine = -1;
    if (!lines.isEmpty()) {
        const QString l0 = raw.mid(lines[0].start, lines[0].end - lines[0].start).trimmed();
        if (l0 == QLatin1String("---")) {
            for (int i = 1; i < lines.size(); ++i) {
                const QString li = raw.mid(lines[i].start, lines[i].end - lines[i].start).trimmed();
                if (li == QLatin1String("---") || li == QLatin1String("...")) {
                    fmEndLine = i;
                    break;
                }
            }
        }
    }

    int fenceType = 0;
    int fenceLen = 0;
    QList<bool> inCode(lines.size(), false);
    for (int i = 0; i < lines.size(); ++i) {
        if (i <= fmEndLine) {
            inCode[i] = true;
            continue;
        }
        const QString line = raw.mid(lines[i].start, lines[i].end - lines[i].start);
        const auto m = fenceRe.match(line);
        if (fenceType == 0) {
            if (m.hasMatch()) {
                fenceType = m.captured(1).startsWith(QLatin1Char('`')) ? 1 : 2;
                fenceLen = m.capturedLength(1);
                inCode[i] = true;
            }
        } else {
            inCode[i] = true;
            if (m.hasMatch()) {
                const int t = m.captured(1).startsWith(QLatin1Char('`')) ? 1 : 2;
                if (t == fenceType && m.capturedLength(1) >= fenceLen && m.captured(2).trimmed().isEmpty()) {
                    fenceType = 0;
                    fenceLen = 0;
                }
            }
        }
    }

    for (int i = 0; i + 1 < lines.size(); ++i) {
        if (inCode[i] || inCode[i + 1]) continue;
        const QString a = raw.mid(lines[i].start, lines[i].end - lines[i].start);
        const QString b = raw.mid(lines[i + 1].start, lines[i + 1].end - lines[i + 1].start);
        // Table rows may omit their outer pipes. Keep adjacent cells on separate lines.
        if (a.contains(QLatin1Char('|')) && b.contains(QLatin1Char('|'))) continue;
        if (isPlainParagraphLine(a) && !endsWithHardBreak(a) && isPlainParagraphLine(b)) {
            // 1-to-1 replacement: '\n' -> ' ' keeps every character offset identical.
            out[lines[i].end] = QLatin1Char(' ');
        }
    }
    return out;
}

NoteEditor::NoteEditor(QQuickTextDocument *view, NoteDocument *note, bool foldSoftBreaks)
    : QObject(view), m_view(view), m_note(note), m_foldSoftBreaks(foldSoftBreaks) {
    // Load before subscribing to edits. Construction has no write path.
    loadView();
    connect(note, &NoteDocument::textChanged, this, &NoteEditor::loadView);
    connect(note, &QObject::destroyed, this, [this] { disconnect(m_editConnection); });
    // QObject::destroyed precedes deletion of the editor's child document.
    connect(view->parent(), &QObject::destroyed, this, [this] { disconnect(m_editConnection); });
}

void NoteEditor::setFoldSoftBreaks(bool enabled) {
    if (enabled == m_foldSoftBreaks) return;
    m_foldSoftBreaks = enabled;
    loadView();
}

void NoteEditor::loadView() {
    if (!m_view || m_applyingEdit) return;
    const auto raw = m_note->document()->toPlainText();
    const auto display = m_foldSoftBreaks ? foldSoftBreaks(raw) : raw;
    if (display == m_text && m_view->textDocument()->toPlainText() == display && m_editConnection) return;
    disconnect(m_editConnection);
    const int savedCursor = m_view->parent()->property("cursorPosition").toInt();
    m_text = display;
    // Use TextArea's normal setter so Qt Quick invalidates its own paint and
    // layout caches. The note's document is never installed in a TextArea.
    m_view->parent()->setProperty("text", display);
    m_view->parent()->setProperty("cursorPosition", qBound(0, savedCursor, int(display.size())));
    m_editConnection = connect(m_view->textDocument(), &QTextDocument::contentsChanged, this, &NoteEditor::applyEdit);
}

void NoteEditor::applyEdit() {
    const auto text = m_view->textDocument()->toPlainText();
    if (text == m_text) return; // Layout and highlighting do not edit content.
    int start = 0;
    while (start < text.size() && start < m_text.size() && text[start] == m_text[start]) ++start;
    int end = 0;
    while (end < text.size() - start && end < m_text.size() - start && text[text.size() - 1 - end] == m_text[m_text.size() - 1 - end]) ++end;
    const int removed = m_text.size() - start - end;
    const auto inserted = text.mid(start, text.size() - start - end);
    m_text = text;
    m_applyingEdit = true;
    QTextCursor edit(m_note->document());
    edit.setPosition(start);
    edit.setPosition(start + removed, QTextCursor::KeepAnchor);
    edit.insertText(inserted);
    m_applyingEdit = false;
}
