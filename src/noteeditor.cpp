#include "noteeditor.h"

#include <QRegularExpression>
#include <QTextCursor>
#include <QVariantList>

namespace {
int leadingWhitespaceColumns(const QString &line, int *outCharCount = nullptr) {
    int cols = 0;
    int chars = 0;
    while (chars < line.size()) {
        const QChar ch = line.at(chars);
        if (ch == QLatin1Char(' ')) {
            ++cols;
            ++chars;
        } else if (ch == QLatin1Char('\t')) {
            cols += 4;
            ++chars;
        } else {
            break;
        }
    }
    if (outCharCount) *outCharCount = chars;
    return cols;
}

bool isBlockSyntaxStart(const QString &trimmed) {
    if (trimmed.isEmpty()) return true;
    const QChar first = trimmed.at(0);
    if (first == QLatin1Char('>') || first == QLatin1Char('|')) return true;
    if (trimmed.startsWith(QLatin1String("```")) || trimmed.startsWith(QLatin1String("~~~"))) return true;
    if (trimmed.startsWith(QLatin1String("![")) || trimmed.startsWith(QLatin1String("[!["))) return true;
    if (first == QLatin1Char('#')) {
        static const QRegularExpression headingRe(QStringLiteral(R"(^#{1,6}(?:\s|$))"));
        if (headingRe.match(trimmed).hasMatch()) return true;
    }
    if (first == QLatin1Char('-') || first == QLatin1Char('*') || first == QLatin1Char('+')) {
        static const QRegularExpression listOrRuleRe(QStringLiteral(R"(^(?:[-*+]\s+|[-*_]{3,}\s*$|[-=]{2,}\s*$))"));
        if (listOrRuleRe.match(trimmed).hasMatch()) return true;
    }
    if (first == QLatin1Char('=')) {
        static const QRegularExpression setextRe(QStringLiteral(R"(^=+\s*$)"));
        if (setextRe.match(trimmed).hasMatch()) return true;
    }
    if (first.isDigit()) {
        static const QRegularExpression orderedRe(QStringLiteral(R"(^\d+\.\s+)"));
        if (orderedRe.match(trimmed).hasMatch()) return true;
    }
    if (first == QLatin1Char('[')) {
        static const QRegularExpression refDefRe(QStringLiteral(R"(^\[[^\]]+\]:\s*\S+)"));
        if (refDefRe.match(trimmed).hasMatch()) return true;
    }
    return false;
}

// Returns the visual column where list item content begins, or -1 if not a
// non-empty list item start (bullet, task, or ordered list).
int listItemContentColumn(const QString &line) {
    static const QRegularExpression taskRe(QStringLiteral(R"(^([ \t]*)([-*+]) +\[[ xX]\][ \t]+(\S))"));
    static const QRegularExpression bulletRe(QStringLiteral(R"(^([ \t]*)([-*+])[ \t]+(\S))"));
    static const QRegularExpression orderedRe(QStringLiteral(R"(^([ \t]*)(\d+\.)[ \t]+(\S))"));
    QRegularExpressionMatch m;
    if (line.contains(QLatin1Char('['))) m = taskRe.match(line);
    if (!m.hasMatch()) m = bulletRe.match(line);
    if (!m.hasMatch()) m = orderedRe.match(line);
    if (!m.hasMatch()) return -1;
    const int contentChar = m.capturedStart(3);
    int cols = 0;
    for (int i = 0; i < contentChar; ++i) {
        cols += (line.at(i) == QLatin1Char('\t')) ? 4 : 1;
    }
    return cols;
}

bool isPlainParagraphLine(const QString &line) {
    if (line.isEmpty()) return false;
    if (leadingWhitespaceColumns(line) >= 4) return false;
    return !isBlockSyntaxStart(line.trimmed());
}

bool isListContinuationLine(const QString &line, int listContentCol) {
    if (line.isEmpty()) return false;
    const int indentCols = leadingWhitespaceColumns(line);
    // Indented code blocks inside a list item start >= 4 columns past the item's content column.
    if (indentCols >= listContentCol + 4) return false;
    return !isBlockSyntaxStart(line.trimmed());
}

bool endsWithHardBreak(const QString &line) {
    return line.endsWith(QLatin1String("  ")) || line.endsWith(QLatin1Char('\\'));
}
}

QString NoteEditor::foldSoftBreaks(const QString &raw, QList<QPair<int, int>> *foldedIndents) {
    if (foldedIndents) foldedIndents->clear();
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

    int activeListContentCol = -1;
    for (int i = 0; i + 1 < lines.size(); ++i) {
        if (inCode[i] || inCode[i + 1]) {
            activeListContentCol = -1;
            continue;
        }
        const QString a = raw.mid(lines[i].start, lines[i].end - lines[i].start);
        const QString b = raw.mid(lines[i + 1].start, lines[i + 1].end - lines[i + 1].start);
        // Table rows may omit their outer pipes. Keep adjacent cells on separate lines.
        if (a.contains(QLatin1Char('|')) && b.contains(QLatin1Char('|'))) {
            activeListContentCol = -1;
            continue;
        }

        const int itemCol = listItemContentColumn(a);
        if (itemCol >= 0) {
            activeListContentCol = itemCol;
        }

        bool shouldFold = false;
        if (!endsWithHardBreak(a)) {
            if (activeListContentCol >= 0 && isListContinuationLine(b, activeListContentCol)) {
                shouldFold = true;
            } else if (isPlainParagraphLine(a) && isPlainParagraphLine(b)) {
                shouldFold = true;
                activeListContentCol = -1;
            } else {
                activeListContentCol = -1;
            }
        } else {
            activeListContentCol = -1;
        }

        if (shouldFold) {
            // 1-to-1 replacement: '\n' -> ' ' keeps every character offset identical.
            out[lines[i].end] = QLatin1Char(' ');
            int indentChars = 0;
            leadingWhitespaceColumns(b, &indentChars);
            if (indentChars > 0 && foldedIndents) {
                foldedIndents->append({lines[i + 1].start, indentChars});
            }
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

void NoteEditor::publishFoldedIndents() {
    if (!m_view || !m_view->textDocument()) return;
    QVariantList flat;
    flat.reserve(m_foldedIndents.size() * 2);
    for (const auto &span : m_foldedIndents) {
        flat.append(span.first);
        flat.append(span.second);
    }
    m_view->textDocument()->setProperty("deskmdFoldedIndents", flat);
}

void NoteEditor::loadView() {
    if (!m_view || m_applyingEdit) return;
    const auto raw = m_note->document()->toPlainText();
    QList<QPair<int, int>> indents;
    const auto display = m_foldSoftBreaks ? foldSoftBreaks(raw, &indents) : raw;
    if (display == m_text && indents == m_foldedIndents
        && m_view->textDocument()->toPlainText() == display && m_editConnection) return;
    disconnect(m_editConnection);
    const int savedCursor = m_view->parent()->property("cursorPosition").toInt();
    m_text = display;
    m_foldedIndents = std::move(indents);
    publishFoldedIndents();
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
    const int delta = int(inserted.size()) - removed;
    const int editEnd = start + removed;
    if (!m_foldedIndents.isEmpty()) {
        QList<QPair<int, int>> updated;
        updated.reserve(m_foldedIndents.size());
        for (const auto &span : m_foldedIndents) {
            const int sEnd = span.first + span.second;
            if (sEnd <= start) {
                updated.append(span);
            } else if (span.first >= editEnd) {
                updated.append({span.first + delta, span.second});
            }
            // Drop spans overlapped by the user's edit.
        }
        if (updated != m_foldedIndents) {
            m_foldedIndents = std::move(updated);
            publishFoldedIndents();
        }
    }
    m_text = text;
    m_applyingEdit = true;
    QTextCursor edit(m_note->document());
    edit.setPosition(start);
    edit.setPosition(start + removed, QTextCursor::KeepAnchor);
    edit.insertText(inserted);
    m_applyingEdit = false;
}
