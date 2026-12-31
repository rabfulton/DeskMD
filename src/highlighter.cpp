#include "highlighter.h"

#include <QClipboard>
#include <QDynamicPropertyChangeEvent>
#include <QFontMetricsF>
#include <QGuiApplication>
#include <QMetaObject>
#include <QRegularExpression>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextLayout>
#include <QUrl>
#include <algorithm>
#include <cmath>
extern "C" {
#include "code_highlight.h"
}

namespace {
struct Span { int start; int length; };
struct ImageMeta {
    QString url;
    QString localPath;
    QString version;
    QString alt;
    QString href;
    int displayWidth = 0;
    int displayHeight = 0;
    int editPosition = -1;
    bool blocked = false;
    bool loading = false;
    bool missing = false;
    bool isDiagram = false;
};
struct TableRowMeta {
    bool isHeader = false;
    bool isFirst = false;
    bool isLast = false;
    int rowHeight = 32;
    int tableWidth = 600;
    QVariantList cells;
};
struct BlockData : QTextBlockUserData {
    bool code = false;
    bool inTable = false;
    bool inFrontMatter = false;
    bool inMermaid = false;
    bool mermaidCollapsed = false;
    int mermaidStartBlock = -1;
    int mermaidEndBlock = -1;
    int quoteDepth = 0;
    QString alertKind;
    QList<Span> hidden;
    QString decoration;
    int decorationOffset = 0;
    int decorationAnchor = 0;
    int listLevel = 0;
    qreal decorationIndent = 0.0;
    bool checked = false;
    int taskContentStart = 0;
    QString taskLabel;
    QString language;
    MarkydCodeScanState scanState{};
    ImageMeta image;
    TableRowMeta tableRow;
};

bool isAsciiPunctuation(QChar ch) {
    const ushort c = ch.unicode();
    return (c >= '!' && c <= '/') || (c >= ':' && c <= '@') || (c >= '[' && c <= '`') || (c >= '{' && c <= '~');
}

QColor alertAccentColor(const QString &alertKind, const QColor &fallbackAccent, bool darkTheme) {
    if (alertKind == QLatin1String("tip")) return QColor(darkTheme ? QStringLiteral("#3fb950") : QStringLiteral("#1a7f37"));
    if (alertKind == QLatin1String("important")) return QColor(darkTheme ? QStringLiteral("#a371f7") : QStringLiteral("#8250df"));
    if (alertKind == QLatin1String("warning")) return QColor(darkTheme ? QStringLiteral("#d29922") : QStringLiteral("#9a6700"));
    if (alertKind == QLatin1String("caution")) return QColor(darkTheme ? QStringLiteral("#f85149") : QStringLiteral("#cf222e"));
    return fallbackAccent.isValid() ? fallbackAccent : QColor(darkTheme ? QStringLiteral("#58a6ff") : QStringLiteral("#0969da"));
}

const BlockData *data(const QTextBlock &block) {
    return dynamic_cast<const BlockData *>(block.userData());
}

const QRegularExpression &taskExpression() {
    static const QRegularExpression expression(QStringLiteral(R"(^([ \t]*)([-*+]) +\[([ xX])\](?:[ \t]+(.*)|$))"));
    return expression;
}

const QRegularExpression &standaloneImageExpression() {
    static const QRegularExpression expression(
        QStringLiteral(R"(^\s*(?:\[!\[([^\]]*)\]\(([^)\s]+)(?:\s+"[^"]*")?\)\]\(([^)\s]+)\)|!\[([^\]]*)\]\(([^)\s]+)(?:\s+"[^"]*")?\))\s*$)"));
    return expression;
}

// Keep source offsets for keyboard navigation. Rendering uses the same boundaries.
QList<Span> tableCells(const QString &line) {
    if (!line.contains(QLatin1Char('|'))) return {};
    int start = 0, end = line.size();
    while (start < end && line.at(start).isSpace()) ++start;
    while (end > start && line.at(end - 1).isSpace()) --end;
    if (line.at(start) == QLatin1Char('|')) ++start;
    QList<Span> cells;
    bool inCode = false;
    for (int i = start; i < end; ++i) {
        const QChar ch = line.at(i);
        if (ch == QLatin1Char('\\') && i + 1 < end) {
            ++i;
        } else if (ch == QLatin1Char('`')) {
            inCode = !inCode;
        } else if (!inCode && ch == QLatin1Char('|')) {
            cells.append({start, i - start});
            start = i + 1;
        }
    }
    if (start < end || cells.isEmpty()) cells.append({start, end - start});
    return cells;
}

QString cellText(const QString &line, Span cell) {
    return line.mid(cell.start, cell.length).trimmed().replace(QLatin1String("\\|"), QLatin1String("|"));
}

bool isTableDelimiterLine(const QString &line, QStringList *outAligns = nullptr) {
    if (!line.contains(QLatin1Char('|'))) return false;
    const auto cells = tableCells(line);
    if (cells.isEmpty()) return false;
    static const QRegularExpression delimRe(QStringLiteral(R"(^:?-{3,}:?$)"));
    QStringList aligns;
    aligns.reserve(cells.size());
    for (const auto span : cells) {
        const auto cell = cellText(line, span);
        if (!delimRe.match(cell).hasMatch()) return false;
        const bool left = cell.startsWith(QLatin1Char(':'));
        const bool right = cell.endsWith(QLatin1Char(':'));
        if (left && right) aligns.append(QStringLiteral("center"));
        else if (right) aligns.append(QStringLiteral("right"));
        else aligns.append(QStringLiteral("left"));
    }
    if (outAligns) *outAligns = aligns;
    return true;
}

bool looksLikeTableRow(const QString &line) {
    return line.contains(QLatin1Char('|'));
}

struct TableRange {
    bool valid = false;
    QTextBlock first;
    QTextBlock delimiter;
    QTextBlock last;
    QStringList aligns;
};

TableRange findTableRange(const QTextBlock &block) {
    TableRange range;
    if (!block.isValid() || !looksLikeTableRow(block.text())) return range;

    QTextBlock top = block;
    while (top.previous().isValid() && looksLikeTableRow(top.previous().text())) {
        top = top.previous();
    }

    const QTextBlock delim = top.next();
    if (!delim.isValid() || !isTableDelimiterLine(delim.text(), &range.aligns)) {
        return range;
    }

    QTextBlock bottom = delim;
    while (bottom.next().isValid() && looksLikeTableRow(bottom.next().text())) {
        if (isTableDelimiterLine(bottom.next().text())) break;
        bottom = bottom.next();
    }

    if (block.blockNumber() < top.blockNumber() || block.blockNumber() > bottom.blockNumber()) {
        return range;
    }

    range.valid = true;
    range.first = top;
    range.delimiter = delim;
    range.last = bottom;
    return range;
}

int cellOffset(const QString &line, Span cell) {
    int offset = cell.start;
    const int end = offset + cell.length;
    while (offset < end && line.at(offset).isSpace()) ++offset;
    if (offset == end && cell.length > 1) offset = cell.start + 1;
    return offset;
}

int editTable(const TableRange &table, const QTextBlock &block, int position, bool tab, bool backwards) {
    const QString line = block.text();
    const auto cells = tableCells(line);
    if (tab) {
        int index = 0;
        while (index + 1 < cells.size() && position >= block.position() + cells[index + 1].start) ++index;
        if (block != table.delimiter) {
            index += backwards ? -1 : 1;
            if (index >= 0 && index < cells.size()) return block.position() + cellOffset(line, cells[index]);
        }
        if (backwards) {
            if (block == table.first) return position;
            const auto prev = block.previous() == table.delimiter ? table.first : block.previous();
            return prev.position() + cellOffset(prev.text(), tableCells(prev.text()).last());
        }
        if (block != table.last && !(block == table.first && table.last == table.delimiter)) {
            const auto next = block == table.first ? table.delimiter.next() : block.next();
            return next.position() + cellOffset(next.text(), tableCells(next.text()).first());
        }
    }

    QTextCursor cursor(block);
    if (!tab && block != table.first && block != table.delimiter &&
        std::all_of(cells.cbegin(), cells.cend(), [&](Span c) { return line.mid(c.start, c.length).trimmed().isEmpty(); })) {
        // Exit on an empty row without splitting the table or overwriting the next paragraph.
        cursor.beginEditBlock();
        cursor.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
        cursor.removeSelectedText();
        if (block != table.last) {
            cursor.deletePreviousChar();
            cursor.setPosition(table.last.position() + table.last.length() - 1);
            cursor.insertBlock();
        }
        cursor.endEditBlock();
        return cursor.position();
    }
    const auto after = block == table.first ? table.delimiter : block;
    const QString header = table.first.text();
    const QString indent = header.left(header.indexOf(header.trimmed()));
    const QString row = indent + QLatin1Char('|') + QStringLiteral("  |").repeated(table.aligns.size());
    cursor.setPosition(after.position() + after.length() - 1);
    const int firstCell = cursor.position() + 1 + indent.size() + 2;
    cursor.beginEditBlock();
    cursor.insertText(QLatin1Char('\n') + row);
    cursor.endEditBlock();
    return firstCell;
}

QString headingSlug(const QString &rawHeading) {
    // Strip inline Markdown formatting before GitHub-compatible slug generation.
    QString s = rawHeading.trimmed();
    static const QRegularExpression linkRe(QStringLiteral(R"(\[([^\]]+)\]\([^)]+\))"));
    static const QRegularExpression fmtRe(QStringLiteral(R"([*_~`]+)"));
    s.replace(linkRe, QStringLiteral("\\1"));
    s.remove(fmtRe);
    s = s.toLower();

    QString slug;
    slug.reserve(s.size());
    for (const QChar ch : s) {
        if (ch.isLetterOrNumber() || ch == QLatin1Char('_') || ch == QLatin1Char('-')) {
            slug.append(ch);
        } else if (ch.isSpace()) {
            slug.append(QLatin1Char('-'));
        }
    }
    return slug;
}

int leadingIndentLevel(const QString &leadingWhitespace) {
    int spaces = 0;
    for (const QChar ch : leadingWhitespace) {
        spaces += (ch == QLatin1Char('\t')) ? 4 : 1;
    }
    return spaces / 2;
}

QString formatCellRichText(const QString &raw, const QColor &accent, const QColor &codeBg, const QColor &inlineCodeColor, const QColor &boldColor) {
    QString escaped = raw.toHtmlEscaped();
    if (escaped.contains(QLatin1Char('`'))) {
        static const QRegularExpression codeRe(QStringLiteral(R"(`([^`]+)`)"));
        const QString codeStyle = inlineCodeColor.isValid()
            ? QStringLiteral("font-family:monospace;background-color:%1;color:%2;").arg(codeBg.name(), inlineCodeColor.name())
            : QStringLiteral("font-family:monospace;background-color:%1;").arg(codeBg.name());
        escaped.replace(codeRe, QStringLiteral("<span style=\"%1\">&nbsp;\\1&nbsp;</span>").arg(codeStyle));
    }
    if (escaped.contains(QLatin1Char('['))) {
        static const QRegularExpression linkRe(QStringLiteral(R"(\[([^\]]+)\]\(([^)]+)\))"));
        escaped.replace(linkRe, QStringLiteral("<a href=\"\\2\" style=\"color:%1;\">\\1</a>").arg(accent.name()));
    }
    if (escaped.contains(QLatin1Char('*'))) {
        static const QRegularExpression boldItalicRe(QStringLiteral(R"(\*\*\*([^*]+)\*\*\*)"));
        static const QRegularExpression boldRe(QStringLiteral(R"(\*\*([^*]+)\*\*)"));
        static const QRegularExpression italicRe(QStringLiteral(R"(\*([^*]+)\*)"));
        if (boldColor.isValid()) {
            escaped.replace(boldItalicRe, QStringLiteral("<b style=\"color:%1;\"><i>\\1</i></b>").arg(boldColor.name()));
            escaped.replace(boldRe, QStringLiteral("<b style=\"color:%1;\">\\1</b>").arg(boldColor.name()));
        } else {
            escaped.replace(boldItalicRe, QStringLiteral("<b><i>\\1</i></b>"));
            escaped.replace(boldRe, QStringLiteral("<b>\\1</b>"));
        }
        escaped.replace(italicRe, QStringLiteral("<i>\\1</i>"));
    }
    if (escaped.contains(QLatin1String("~~"))) {
        static const QRegularExpression strikeRe(QStringLiteral(R"(~~([^~]+)~~)"));
        escaped.replace(strikeRe, QStringLiteral("<s>\\1</s>"));
    }
    return escaped;
}
}

MarkdownHighlighter::MarkdownHighlighter(QObject *parent) : QSyntaxHighlighter(parent) {
    // 1px unhinted + 0.1% letter spacing collapses hidden Markdown syntax
    // to ~0.015px/char across all Qt 6 versions without triggering FreeType's
    // sub-0.3pt fallback to the default 12pt font.
    m_hiddenFormat.setProperty(QTextFormat::FontPixelSize, 1);
    m_hiddenFormat.setFontHintingPreference(QFont::PreferNoHinting);
    m_hiddenFormat.setFontLetterSpacingType(QFont::PercentageSpacing);
    m_hiddenFormat.setFontLetterSpacing(0.1);
    m_hiddenFormat.setForeground(Qt::transparent);
    m_hiddenFormat.setBackground(Qt::transparent);

    m_codeFormat.setFontFamilies({QStringLiteral("monospace")});

    m_resizeTimer.setSingleShot(true);
    m_resizeTimer.setInterval(60);
    connect(&m_resizeTimer, &QTimer::timeout, this, [this] {
        rehighlightWidthDependentBlocks();
        scheduleDecorationsUpdate();
    });
    connect(&m_images, &ImageHelper::remoteImageReady, this, [this](const QString &) {
        rehighlightImageBlocks();
        scheduleDecorationsUpdate();
    });
    connect(&m_images, &ImageHelper::localImageChanged, this, [this] {
        QMetaObject::invokeMethod(this, &MarkdownHighlighter::rehighlightImageBlocks, Qt::QueuedConnection);
        scheduleDecorationsUpdate();
    });
    connect(&m_mermaid, &MermaidHelper::diagramReady, this, [this](const QString &) {
        QMetaObject::invokeMethod(this, &MarkdownHighlighter::rehighlightMermaidBlocks, Qt::QueuedConnection);
        scheduleDecorationsUpdate();
    });
}

void MarkdownHighlighter::setTextDocument(QQuickTextDocument *document) {
    if (document == m_quickDocument) return;
    if (m_quickDocument && m_quickDocument->textDocument()) {
        m_quickDocument->textDocument()->removeEventFilter(this);
        disconnect(m_quickDocument->textDocument(), &QTextDocument::contentsChanged, this, nullptr);
    }
    m_quickDocument = document;
    m_metaDocRevision = -1;
    QTextDocument *textDoc = document ? document->textDocument() : nullptr;
    setDocument(textDoc);
    if (textDoc) {
        textDoc->installEventFilter(this);
        connect(textDoc, &QTextDocument::contentsChanged, this, [this, textDoc] {
            if (m_applyingMargins) {
                m_metaDocRevision = textDoc->revision();
                return;
            }
            if (!m_searchQuery.isEmpty()) updateSearchMatches(false);
            if (m_metaDocRevision == textDoc->revision()) return;
            const auto oldRefs = m_refLinks;
            const int oldFm = m_frontMatterEnd;
            refreshDocumentMeta();
            if (oldRefs != m_refLinks || oldFm != m_frontMatterEnd) {
                QMetaObject::invokeMethod(this, &QSyntaxHighlighter::rehighlight, Qt::QueuedConnection);
            }
        });
    }
    refreshDocumentMeta();
    emit textDocumentChanged();
    if (!m_searchQuery.isEmpty()) updateSearchMatches(true);
}

bool MarkdownHighlighter::eventFilter(QObject *watched, QEvent *event) {
    if (watched == document() && event->type() == QEvent::DynamicPropertyChange) {
        const auto *propEvent = static_cast<QDynamicPropertyChangeEvent *>(event);
        if (propEvent->propertyName() == "deskmdFoldedIndents" && document()->characterCount() > 1) {
            scheduleRehighlight();
        }
    }
    return QSyntaxHighlighter::eventFilter(watched, event);
}

void MarkdownHighlighter::refreshDocumentMeta() {
    m_frontMatterEnd = -1;
    m_refLinks.clear();
    QTextDocument *doc = document();
    if (!doc) {
        m_metaDocRevision = -1;
        return;
    }
    m_metaDocRevision = doc->revision();

    // 1. Detect YAML front matter (--- on block 0, closed by --- or ...).
    const auto b0 = doc->firstBlock();
    if (b0.isValid() && b0.text().trimmed() == QLatin1String("---")) {
        for (auto b = b0.next(); b.isValid(); b = b.next()) {
            const QString t = b.text().trimmed();
            if (t == QLatin1String("---") || t == QLatin1String("...")) {
                m_frontMatterEnd = b.blockNumber();
                break;
            }
        }
    }

    // 2. Scan reference-style link definitions: [id]: url (ignoring fenced code blocks).
    static const QRegularExpression fenceRe(QStringLiteral(R"(^\s{0,3}(`{3,}|~{3,})(.*)$)"));
    static const QRegularExpression refDefRe(QStringLiteral(R"(^\s{0,3}\[([^\]]+)\]:\s*<?(\S+?)>?(?:\s+["'(].*["')])?\s*$)"));
    int fenceType = 0;
    int fenceLen = 0;
    for (auto b = doc->begin(); b.isValid(); b = b.next()) {
        if (b.blockNumber() <= m_frontMatterEnd) continue;
        const QString line = b.text();
        if (fenceType || line.contains(QLatin1Char('`')) || line.contains(QLatin1Char('~'))) {
            const auto fm = fenceRe.match(line);
            if (fenceType == 0) {
                if (fm.hasMatch()) {
                    fenceType = fm.captured(1).startsWith(QLatin1Char('`')) ? 1 : 2;
                    fenceLen = fm.capturedLength(1);
                    continue;
                }
            } else {
                if (fm.hasMatch()) {
                    const int t = fm.captured(1).startsWith(QLatin1Char('`')) ? 1 : 2;
                    if (t == fenceType && fm.capturedLength(1) >= fenceLen && fm.captured(2).trimmed().isEmpty()) {
                        fenceType = 0;
                        fenceLen = 0;
                    }
                }
                continue;
            }
        }
        if (line.contains(QLatin1String("]:"))) {
            const auto m = refDefRe.match(line);
            if (m.hasMatch() && !m.captured(1).startsWith(QLatin1Char('^'))) {
                const QString id = m.captured(1).simplified().toLower();
                if (!id.isEmpty() && !m_refLinks.contains(id)) {
                    m_refLinks.insert(id, m.captured(2));
                }
            }
        }
    }
}

void MarkdownHighlighter::copyCodeBlock(int startPos, int endPos) const {
    if (!document() || !QGuiApplication::clipboard()) return;
    const QString full = document()->toPlainText();
    const int lo = qBound(0, startPos, int(full.size()));
    const int hi = qBound(lo, endPos, int(full.size()));
    QGuiApplication::clipboard()->setText(full.mid(lo, hi - lo));
}

void MarkdownHighlighter::scheduleRehighlight() {
    if (!document() || document()->characterCount() <= 1 || m_rehighlightQueued) return;
    m_rehighlightQueued = true;
    QMetaObject::invokeMethod(this, [this] {
        m_rehighlightQueued = false;
        if (document() && document()->characterCount() > 1) rehighlight();
    }, Qt::QueuedConnection);
}

void MarkdownHighlighter::setAccent(const QColor &color) {
    if (color == m_accent) return;
    m_accent = color;
    scheduleRehighlight();
    emit paletteChanged();
}

void MarkdownHighlighter::setBoldColor(const QColor &color) {
    if (color == m_boldColor) return;
    m_boldColor = color;
    scheduleRehighlight();
    emit paletteChanged();
}

void MarkdownHighlighter::setMuted(const QColor &color) {
    if (color == m_muted) return;
    m_muted = color;
    scheduleRehighlight();
    emit paletteChanged();
}

void MarkdownHighlighter::setCodeBackground(const QColor &color) {
    if (color == m_codeBackground) return;
    m_codeBackground = color;
    scheduleRehighlight();
    emit paletteChanged();
}

void MarkdownHighlighter::setInlineCodeColor(const QColor &color) {
    if (color == m_inlineCodeColor) return;
    m_inlineCodeColor = color;
    scheduleRehighlight();
    emit paletteChanged();
}

void MarkdownHighlighter::setTextColor(const QColor &color) {
    if (color == m_textColor) return;
    m_textColor = color;
    if (m_mermaidRenderer != QLatin1String("off")) scheduleRehighlight();
    emit paletteChanged();
}

void MarkdownHighlighter::setSurfaceColor(const QColor &color) {
    if (color == m_surfaceColor) return;
    m_surfaceColor = color;
    if (m_mermaidRenderer != QLatin1String("off")) scheduleRehighlight();
    emit paletteChanged();
}

void MarkdownHighlighter::setEditorBackground(const QColor &color) {
    if (color == m_editorBackground) return;
    m_editorBackground = color;
    if (m_mermaidRenderer != QLatin1String("off")) scheduleRehighlight();
    emit paletteChanged();
}

void MarkdownHighlighter::setWindowBackground(const QColor &color) {
    if (color == m_windowBackground) return;
    m_windowBackground = color;
    if (m_mermaidRenderer != QLatin1String("off")) scheduleRehighlight();
    emit paletteChanged();
}

void MarkdownHighlighter::setCodeBorderColor(const QColor &color) {
    if (color == m_codeBorderColor) return;
    m_codeBorderColor = color;
    if (m_mermaidRenderer != QLatin1String("off")) scheduleRehighlight();
    emit paletteChanged();
}

void MarkdownHighlighter::setFontFamily(const QString &family) {
    if (family == m_fontFamily) return;
    m_fontFamily = family;
    if (m_mermaidRenderer != QLatin1String("off")) scheduleRehighlight();
    emit paletteChanged();
}

void MarkdownHighlighter::setSearchHighlight(const QColor &color) {
    if (color == m_searchHighlight) return;
    m_searchHighlight = color;
    if (!m_searchQuery.isEmpty()) scheduleRehighlight();
    emit paletteChanged();
}

void MarkdownHighlighter::setActiveSearchHighlight(const QColor &color) {
    if (color == m_activeSearchHighlight) return;
    m_activeSearchHighlight = color;
    if (!m_searchQuery.isEmpty()) scheduleRehighlight();
    emit paletteChanged();
}

void MarkdownHighlighter::setFontSize(int size) {
    if (size == m_fontSize) return;
    m_fontSize = size;
    if (document() && document()->characterCount() > 1) rehighlight();
    emit paletteChanged();
}

void MarkdownHighlighter::setHeadingColors(const QVariantList &colors) {
    if (colors == m_headingColors) return;
    m_headingColors = colors;
    scheduleRehighlight();
    emit paletteChanged();
}

void MarkdownHighlighter::setDarkTheme(bool dark) {
    if (dark == m_darkTheme) return;
    m_darkTheme = dark;
    scheduleRehighlight();
    emit paletteChanged();
}

void MarkdownHighlighter::setEditorWidth(int width) {
    width = qMax(180, width);
    if (qAbs(width - m_editorWidth) < 12) return;
    m_editorWidth = width;
    emit layoutChanged();
    if (document() && document()->characterCount() > 1) {
        m_resizeTimer.start();
    }
}

void MarkdownHighlighter::setDocumentDirectory(const QString &directory) {
    if (directory == m_documentDirectory) return;
    m_documentDirectory = directory;
    m_images.cancelRemoteFetches();
    m_images.clearWatchedLocalImages();
    m_mermaid.cancelPending();
    emit layoutChanged();
    if (document() && document()->characterCount() > 1) {
        rehighlight();
    }
}

void MarkdownHighlighter::setDocumentDirectoryQuiet(const QString &directory) {
    if (directory == m_documentDirectory) return;
    m_documentDirectory = directory;
    m_images.cancelRemoteFetches();
    m_images.clearWatchedLocalImages();
    m_mermaid.cancelPending();
    emit layoutChanged();
}

void MarkdownHighlighter::setLoadRemoteImages(bool enabled) {
    if (enabled == m_loadRemoteImages) return;
    m_loadRemoteImages = enabled;
    if (!enabled) m_images.cancelRemoteFetches();
    emit layoutChanged();
    if (document() && document()->characterCount() > 1) {
        rehighlight();
    }
}

void MarkdownHighlighter::setMermaidRenderer(const QString &renderer) {
    const QString normalized = (renderer == QLatin1String("mmdr") || renderer == QLatin1String("mmdc"))
        ? renderer : QStringLiteral("off");
    if (normalized == m_mermaidRenderer) return;
    m_mermaidRenderer = normalized;
    m_mermaid.cancelPending();
    emit layoutChanged();
    if (document() && document()->characterCount() > 1) {
        rehighlight();
    }
}

int MarkdownHighlighter::spacerPixelSizeForHeight(int targetPx) const {
    if (targetPx <= 1) return 1;
    QFont f = document() ? document()->defaultFont() : QFont();
    const QString family = f.family();
    if (m_cachedSpacerFamily != family || m_cachedLineHeightRatio <= 0.0) {
        f.setPixelSize(100);
        const qreal lineH = QFontMetricsF(f).height();
        m_cachedSpacerFamily = family;
        m_cachedLineHeightRatio = (lineH > 50.0 && lineH < 250.0) ? (lineH / 100.0) : 1.25;
    }
    return qMax(1, int(std::round(double(targetPx) / m_cachedLineHeightRatio)));
}

MermaidHelper::ThemePalette MarkdownHighlighter::mermaidPalette() const {
    MermaidHelper::ThemePalette pal;
    pal.dark = m_darkTheme;
    pal.background = m_editorBackground.isValid() ? m_editorBackground
        : (m_darkTheme ? QColor(QStringLiteral("#121417")) : QColor(QStringLiteral("#ffffff")));
    pal.surface = m_surfaceColor.isValid() ? m_surfaceColor
        : (m_darkTheme ? QColor(QStringLiteral("#21252d")) : QColor(QStringLiteral("#e9edf3")));
    pal.secondary = m_codeBackground.isValid() ? m_codeBackground : pal.surface;
    pal.tertiary = m_windowBackground.isValid() ? m_windowBackground : pal.background;
    pal.text = m_textColor.isValid() ? m_textColor
        : (m_darkTheme ? QColor(QStringLiteral("#d4dae4")) : QColor(QStringLiteral("#24292f")));
    pal.accent = m_accent;
    pal.border = m_codeBorderColor.isValid() ? m_codeBorderColor : m_muted;
    pal.fontFamily = m_fontFamily;
    pal.fontSize = qBound(11, m_fontSize - 1, 20);
    return pal;
}

void MarkdownHighlighter::setRawMode(bool enabled) {
    if (enabled == m_rawMode) return;
    m_rawMode = enabled;
    emit rawModeChanged();
    if (document()) {
        rehighlight();
        scheduleDecorationsUpdate();
    }
}

int MarkdownHighlighter::cursorLine() const {
    if (!document()) return 1;
    const auto block = document()->findBlock(qBound(0, m_cursorPosition, qMax(0, document()->characterCount() - 1)));
    return block.isValid() ? block.blockNumber() + 1 : 1;
}

int MarkdownHighlighter::cursorColumn() const {
    if (!document()) return 1;
    const int pos = qBound(0, m_cursorPosition, qMax(0, document()->characterCount() - 1));
    const auto block = document()->findBlock(pos);
    return block.isValid() ? (pos - block.position()) + 1 : 1;
}

void MarkdownHighlighter::setSearchQuery(const QString &query) {
    if (query == m_searchQuery) return;
    m_searchQuery = query;
    m_activeSearchIndex = -1;
    updateSearchMatches(true);
}

void MarkdownHighlighter::setSearchCaseSensitive(bool sensitive) {
    if (sensitive == m_searchCaseSensitive) return;
    m_searchCaseSensitive = sensitive;
    m_activeSearchIndex = -1;
    updateSearchMatches(true);
}

void MarkdownHighlighter::setActiveSearchIndex(int index) {
    const int bounded = m_searchMatches.isEmpty() ? -1 : qBound(0, index, m_searchMatches.size() - 1);
    if (bounded == m_activeSearchIndex) return;
    m_activeSearchIndex = bounded;
    rehighlight();
    emit searchChanged();
}

void MarkdownHighlighter::updateSearchMatches(bool rehighlightNow) {
    m_searchMatches.clear();
    if (document() && !m_searchQuery.isEmpty()) {
        const QString text = document()->toPlainText();
        const Qt::CaseSensitivity cs = m_searchCaseSensitive ? Qt::CaseSensitive : Qt::CaseInsensitive;
        int pos = 0;
        while ((pos = text.indexOf(m_searchQuery, pos, cs)) >= 0) {
            m_searchMatches.append({pos, int(m_searchQuery.size())});
            pos += qMax(1, int(m_searchQuery.size()));
        }
    }
    if (m_searchMatches.isEmpty()) {
        m_activeSearchIndex = -1;
    } else if (m_activeSearchIndex >= m_searchMatches.size()) {
        m_activeSearchIndex = 0;
    }
    if (rehighlightNow) rehighlight();
    emit searchChanged();
}

void MarkdownHighlighter::applySearchHighlights(const QString &text) {
    if (m_searchQuery.isEmpty() || text.isEmpty()) return;
    const int blockStart = currentBlock().position();
    const int blockEnd = blockStart + text.size();
    for (int i = 0; i < m_searchMatches.size(); ++i) {
        const auto &m = m_searchMatches.at(i);
        if (m.start + m.length <= blockStart) continue;
        if (m.start >= blockEnd) break;
        const int localStart = qMax(0, m.start - blockStart);
        const int localEnd = qMin(int(text.size()), m.start + m.length - blockStart);
        if (localEnd > localStart) {
            QTextCharFormat fmt;
            fmt.setBackground(i == m_activeSearchIndex ? m_activeSearchHighlight : m_searchHighlight);
            mergeSpan(localStart, localEnd - localStart, fmt);
        }
    }
}

QVariantMap MarkdownHighlighter::findNext(int fromPosition) {
    updateSearchMatches(false);
    if (m_searchMatches.isEmpty()) {
        rehighlight();
        return {{QStringLiteral("found"), false}, {QStringLiteral("index"), -1}, {QStringLiteral("count"), 0}};
    }
    int nextIdx = 0;
    if (fromPosition >= 0) {
        bool wrapped = true;
        for (int i = 0; i < m_searchMatches.size(); ++i) {
            if (m_searchMatches.at(i).start >= fromPosition) {
                nextIdx = i;
                wrapped = false;
                break;
            }
        }
        if (wrapped) nextIdx = 0;
    } else if (m_activeSearchIndex >= 0) {
        nextIdx = (m_activeSearchIndex + 1) % m_searchMatches.size();
    }
    m_activeSearchIndex = nextIdx;
    rehighlight();
    emit searchChanged();
    const auto &m = m_searchMatches.at(nextIdx);
    return {
        {QStringLiteral("found"), true},
        {QStringLiteral("start"), m.start},
        {QStringLiteral("end"), m.start + m.length},
        {QStringLiteral("index"), nextIdx},
        {QStringLiteral("count"), int(m_searchMatches.size())}
    };
}

QVariantMap MarkdownHighlighter::findPrevious(int fromPosition) {
    updateSearchMatches(false);
    if (m_searchMatches.isEmpty()) {
        rehighlight();
        return {{QStringLiteral("found"), false}, {QStringLiteral("index"), -1}, {QStringLiteral("count"), 0}};
    }
    int prevIdx = m_searchMatches.size() - 1;
    if (fromPosition >= 0) {
        for (int i = m_searchMatches.size() - 1; i >= 0; --i) {
            if (m_searchMatches.at(i).start < fromPosition) {
                prevIdx = i;
                break;
            }
        }
    } else if (m_activeSearchIndex >= 0) {
        prevIdx = (m_activeSearchIndex - 1 + m_searchMatches.size()) % m_searchMatches.size();
    }
    m_activeSearchIndex = prevIdx;
    rehighlight();
    emit searchChanged();
    const auto &m = m_searchMatches.at(prevIdx);
    return {
        {QStringLiteral("found"), true},
        {QStringLiteral("start"), m.start},
        {QStringLiteral("end"), m.start + m.length},
        {QStringLiteral("index"), prevIdx},
        {QStringLiteral("count"), int(m_searchMatches.size())}
    };
}

QVariantMap MarkdownHighlighter::replaceCurrent(const QString &replacement) {
    if (!document() || m_searchMatches.isEmpty()) {
        return {{QStringLiteral("found"), false}, {QStringLiteral("count"), 0}};
    }
    if (m_activeSearchIndex < 0 || m_activeSearchIndex >= m_searchMatches.size()) {
        m_activeSearchIndex = 0;
    }
    const auto m = m_searchMatches.at(m_activeSearchIndex);
    QTextCursor cursor(document());
    cursor.beginEditBlock();
    cursor.setPosition(m.start);
    cursor.setPosition(m.start + m.length, QTextCursor::KeepAnchor);
    cursor.insertText(replacement);
    cursor.endEditBlock();
    return findNext(m.start + replacement.size());
}

int MarkdownHighlighter::replaceAll(const QString &replacement) {
    updateSearchMatches(false);
    if (!document() || m_searchMatches.isEmpty()) return 0;
    const int total = m_searchMatches.size();
    QTextCursor cursor(document());
    cursor.beginEditBlock();
    for (int i = m_searchMatches.size() - 1; i >= 0; --i) {
        const auto &m = m_searchMatches.at(i);
        cursor.setPosition(m.start);
        cursor.setPosition(m.start + m.length, QTextCursor::KeepAnchor);
        cursor.insertText(replacement);
    }
    cursor.endEditBlock();
    updateSearchMatches(true);
    return total;
}

void MarkdownHighlighter::mergeSpan(int start, int length, const QTextCharFormat &style) {
    int i = start;
    const int end = start + length;
    while (i < end) {
        const auto base = format(i);
        int runEnd = i + 1;
        while (runEnd < end && format(runEnd) == base) ++runEnd;
        auto combined = base;
        combined.merge(style);
        setFormat(i, runEnd - i, combined);
        i = runEnd;
    }
}

void MarkdownHighlighter::hide(int start, int length) {
    if (length <= 0) return;
    auto *info = static_cast<BlockData *>(currentBlockUserData());
    info->hidden.append({start, length});
    setFormat(start, length, m_hiddenFormat);
}

void MarkdownHighlighter::queueBlockMargin(int blockNumber, qreal leftMargin, qreal textIndent) {
    const auto bf = currentBlock().blockFormat();
    if (qAbs(bf.leftMargin() - leftMargin) < 0.5 && qAbs(bf.textIndent() - textIndent) < 0.5) {
        m_pendingMargins.remove(blockNumber);
        return;
    }
    m_pendingMargins.insert(blockNumber, PendingMargin{blockNumber, leftMargin, textIndent});
}

void MarkdownHighlighter::applyPendingMargins() {
    if (m_pendingMargins.isEmpty() || !document()) {
        m_pendingMargins.clear();
        return;
    }
    const auto pending = m_pendingMargins;
    m_pendingMargins.clear();

    QTextDocument *doc = document();
    QList<QPair<QTextBlock, PendingMargin>> updates;
    updates.reserve(pending.size());
    for (auto it = pending.constBegin(); it != pending.constEnd(); ++it) {
        const auto block = doc->findBlockByNumber(it->blockNumber);
        if (!block.isValid()) continue;
        const QTextBlockFormat bf = block.blockFormat();
        if (qAbs(bf.leftMargin() - it->leftMargin) < 0.5 && qAbs(bf.textIndent() - it->textIndent) < 0.5) {
            continue;
        }
        updates.append({block, *it});
    }
    if (updates.isEmpty()) return;

    m_applyingMargins = true;
    const bool hadUndo = doc->isUndoAvailable();
    if (!hadUndo) {
        doc->setUndoRedoEnabled(false);
    }
    QTextCursor cursor(doc);
    if (hadUndo) cursor.joinPreviousEditBlock();
    else cursor.beginEditBlock();
    for (const auto &entry : std::as_const(updates)) {
        QTextBlockFormat bf = entry.first.blockFormat();
        bf.setLeftMargin(entry.second.leftMargin);
        bf.setTextIndent(entry.second.textIndent);
        cursor.setPosition(entry.first.position());
        cursor.setBlockFormat(bf);
    }
    cursor.endEditBlock();
    if (!hadUndo) {
        doc->setUndoRedoEnabled(true);
    }
    m_applyingMargins = false;
}

void MarkdownHighlighter::scheduleDecorationsUpdate() {
    m_decorationsDirty = true;
    if (m_decorationsQueued) return;
    m_decorationsQueued = true;
    QMetaObject::invokeMethod(this, &MarkdownHighlighter::flushDecorations, Qt::QueuedConnection);
}

void MarkdownHighlighter::flushDecorations() {
    m_decorationsQueued = false;
    applyPendingMargins();
    if (!m_decorationsDirty) return;
    DecorationBuckets next = computeBuckets();
    m_decorationsDirty = false;

    const bool allChanged = (next.all != m_buckets.all);
    const bool codeChanged = (next.codeBlocks != m_buckets.codeBlocks);
    const bool quotesCh = (next.quotes != m_buckets.quotes);
    const bool bulletsCh = (next.bullets != m_buckets.bullets);
    const bool tasksCh = (next.tasks != m_buckets.tasks);
    const bool rulesCh = (next.rules != m_buckets.rules);
    const bool imagesCh = (next.images != m_buckets.images);
    const bool tablesCh = (next.tableRows != m_buckets.tableRows);

    m_buckets = std::move(next);

    if (codeChanged) emit codeBlocksChanged();
    if (quotesCh) emit quotesChanged();
    if (bulletsCh) emit bulletsChanged();
    if (tasksCh) emit tasksChanged();
    if (rulesCh) emit rulesChanged();
    if (imagesCh) emit imagesChanged();
    if (tablesCh) emit tableRowsChanged();
    if (allChanged) emit decorationsChanged();
}

void MarkdownHighlighter::ensureBucketsFresh() const {
    if (!m_decorationsDirty) return;
    m_buckets = computeBuckets();
    m_decorationsDirty = false;
}

QVariantList MarkdownHighlighter::decorations() const { ensureBucketsFresh(); return m_buckets.all; }
QVariantList MarkdownHighlighter::codeBlocks() const { ensureBucketsFresh(); return m_buckets.codeBlocks; }
QVariantList MarkdownHighlighter::quotes() const { ensureBucketsFresh(); return m_buckets.quotes; }
QVariantList MarkdownHighlighter::bullets() const { ensureBucketsFresh(); return m_buckets.bullets; }
QVariantList MarkdownHighlighter::tasks() const { ensureBucketsFresh(); return m_buckets.tasks; }
QVariantList MarkdownHighlighter::rules() const { ensureBucketsFresh(); return m_buckets.rules; }
QVariantList MarkdownHighlighter::images() const { ensureBucketsFresh(); return m_buckets.images; }
QVariantList MarkdownHighlighter::tableRows() const { ensureBucketsFresh(); return m_buckets.tableRows; }

void MarkdownHighlighter::rehighlightMermaidBlocks() {
    if (!document() || document()->characterCount() <= 1) return;
    for (auto b = document()->begin(); b.isValid(); b = b.next()) {
        const auto *info = data(b);
        if (info && info->inMermaid) {
            rehighlightBlock(b);
        }
    }
}

void MarkdownHighlighter::rehighlightImageBlocks() {
    if (!document() || document()->characterCount() <= 1) return;
    for (auto b = document()->begin(); b.isValid(); b = b.next()) {
        const auto *info = data(b);
        if ((info && (info->inTable || info->decoration == QLatin1String("image")))
            || b.text().contains(QLatin1String("!["))) {
            rehighlightBlock(b);
        }
    }
}

void MarkdownHighlighter::rehighlightWidthDependentBlocks() {
    if (!document() || document()->characterCount() <= 1) return;
    for (auto b = document()->begin(); b.isValid(); b = b.next()) {
        const auto *info = data(b);
        if (info && (info->inTable || info->inMermaid || info->decoration == QLatin1String("image"))) {
            rehighlightBlock(b);
        }
    }
}

void MarkdownHighlighter::rehighlightTableAround(const QTextBlock &block) {
    if (!block.isValid()) return;
    if (m_frontMatterEnd >= 0 && block.blockNumber() <= m_frontMatterEnd) {
        for (int n = 0; n <= m_frontMatterEnd; ++n) {
            const auto b = document()->findBlockByNumber(n);
            if (b.isValid()) rehighlightBlock(b);
        }
        return;
    }
    if (const auto *info = data(block); info && info->inMermaid && info->mermaidStartBlock >= 0 && info->mermaidEndBlock >= info->mermaidStartBlock) {
        for (int n = info->mermaidStartBlock; n <= info->mermaidEndBlock; ++n) {
            const auto b = document()->findBlockByNumber(n);
            if (b.isValid()) rehighlightBlock(b);
        }
        return;
    }
    const TableRange range = findTableRange(block);
    if (!range.valid) {
        rehighlightBlock(block);
        return;
    }
    for (QTextBlock b = range.first; b.isValid(); b = b.next()) {
        rehighlightBlock(b);
        if (b == range.last) break;
    }
}

void MarkdownHighlighter::setCursorPosition(int position) {
    if (m_cursorPosition == position) return;
    const auto oldBlock = document() ? document()->findBlock(m_cursorPosition) : QTextBlock();
    m_cursorPosition = position;
    const auto newBlock = document() ? document()->findBlock(position) : QTextBlock();
    if (oldBlock != newBlock) {
        // Only rehighlight blocks whose rendering actually depends on cursor activity
        // (tables, images, code fences, horizontal rules, front matter, callout headers).
        auto needsCursorRehighlight = [this](const QTextBlock &b) {
            if (!b.isValid()) return false;
            if (m_frontMatterEnd >= 0 && b.blockNumber() <= m_frontMatterEnd) return true;
            const auto *info = data(b);
            if (info && (info->inTable || info->inFrontMatter || info->inMermaid
                         || info->decoration == QLatin1String("image")
                         || info->decoration == QLatin1String("rule") || !info->alertKind.isEmpty())) return true;
            const QString t = b.text();
            if (t.contains(QLatin1Char('|')) || t.contains(QLatin1String("![")) || t.contains(QLatin1String("[!"))) return true;
            static const QRegularExpression fenceOrRule(QStringLiteral(R"(^\s*(`{3,}|~{3,}|-{3,}|\*{3,}))"));
            return fenceOrRule.match(t).hasMatch();
        };
        if (needsCursorRehighlight(oldBlock)) rehighlightTableAround(oldBlock);
        if (needsCursorRehighlight(newBlock)) rehighlightTableAround(newBlock);
    }
    emit cursorPositionChanged();
}

MarkdownHighlighter::DecorationBuckets MarkdownHighlighter::computeBuckets() const {
    DecorationBuckets out;
    if (!document() || m_rawMode) return out;
    int codeStart = -1, codeEnd = -1;
    QString codeLang;
    int quoteStart = -1, quoteEnd = -1, quoteDepth = 0;
    QString quoteAlert;
    int fmStart = -1, fmEnd = -1;

    auto flushCode = [&] {
        if (codeStart >= 0) {
            const QVariantMap item{
                {QStringLiteral("position"), codeStart},
                {QStringLiteral("endPosition"), codeEnd},
                {QStringLiteral("language"), codeLang},
                {QStringLiteral("kind"), QStringLiteral("code")}
            };
            out.codeBlocks.append(item);
            out.all.append(item);
        }
        codeStart = -1;
        codeLang.clear();
    };
    auto flushQuote = [&] {
        if (quoteStart >= 0) {
            const QVariantMap item{
                {QStringLiteral("position"), quoteStart},
                {QStringLiteral("endPosition"), quoteEnd},
                {QStringLiteral("depth"), quoteDepth},
                {QStringLiteral("alertKind"), quoteAlert},
                {QStringLiteral("frontMatter"), false},
                {QStringLiteral("kind"), QStringLiteral("quote")}
            };
            out.quotes.append(item);
            out.all.append(item);
        }
        quoteStart = -1;
        quoteDepth = 0;
        quoteAlert.clear();
    };
    auto flushFrontMatter = [&] {
        if (fmStart >= 0) {
            const QVariantMap item{
                {QStringLiteral("position"), fmStart},
                {QStringLiteral("endPosition"), fmEnd},
                {QStringLiteral("depth"), 1},
                {QStringLiteral("alertKind"), QString()},
                {QStringLiteral("frontMatter"), true},
                {QStringLiteral("kind"), QStringLiteral("frontMatter")}
            };
            out.quotes.append(item);
            out.all.append(item);
        }
        fmStart = -1;
    };

    for (auto block = document()->begin(); block.isValid(); block = block.next()) {
        const auto *info = data(block);
        if (info && info->inFrontMatter) {
            flushCode();
            flushQuote();
            if (fmStart < 0) fmStart = block.position();
            fmEnd = block.position() + block.length() - 1;
            continue;
        }
        flushFrontMatter();

        if (info && info->code) {
            flushQuote();
            if (codeStart < 0) {
                codeStart = block.position();
                codeLang = info->language;
            }
            codeEnd = block.position() + block.length() - 1;
            continue;
        }
        flushCode();

        if (info && info->quoteDepth > 0) {
            if (quoteStart >= 0 && quoteAlert != info->alertKind) {
                flushQuote();
            }
            if (quoteStart < 0) {
                quoteStart = block.position();
                quoteDepth = info->quoteDepth;
                quoteAlert = info->alertKind;
            }
            quoteEnd = block.position() + block.length() - 1;
        } else {
            flushQuote();
        }

        if (info && !info->decoration.isEmpty()) {
            const QString &kind = info->decoration;
            const int anchorPos = block.position() + (info->decorationAnchor > 0 ? info->decorationAnchor : info->decorationOffset);
            QVariantMap map{
                {QStringLiteral("position"), anchorPos},
                {QStringLiteral("kind"), kind}
            };
            if (kind == QLatin1String("bullet")) {
                map.insert(QStringLiteral("indent"), info->decorationIndent);
                map.insert(QStringLiteral("level"), info->listLevel);
                out.bullets.append(map);
                out.all.append(map);
            } else if (kind == QLatin1String("task")) {
                map.insert(QStringLiteral("indent"), info->decorationIndent);
                map.insert(QStringLiteral("level"), info->listLevel);
                map.insert(QStringLiteral("checked"), info->checked);
                map.insert(QStringLiteral("label"), info->taskLabel);
                out.tasks.append(map);
                out.all.append(map);
            } else if (kind == QLatin1String("rule")) {
                out.rules.append(map);
                out.all.append(map);
            } else if (kind == QLatin1String("image")) {
                map.insert(QStringLiteral("url"), info->image.url);
                map.insert(QStringLiteral("localPath"), info->image.localPath);
                map.insert(QStringLiteral("version"), info->image.version);
                map.insert(QStringLiteral("alt"), info->image.alt);
                map.insert(QStringLiteral("href"), info->image.href);
                map.insert(QStringLiteral("displayWidth"), info->image.displayWidth);
                map.insert(QStringLiteral("displayHeight"), info->image.displayHeight);
                map.insert(QStringLiteral("editPosition"), info->image.editPosition >= 0 ? info->image.editPosition : anchorPos);
                map.insert(QStringLiteral("blocked"), info->image.blocked);
                map.insert(QStringLiteral("loading"), info->image.loading);
                map.insert(QStringLiteral("missing"), info->image.missing);
                map.insert(QStringLiteral("isDiagram"), info->image.isDiagram);
                out.images.append(map);
                out.all.append(map);
            } else if (kind == QLatin1String("tableRow")) {
                map.insert(QStringLiteral("isHeader"), info->tableRow.isHeader);
                map.insert(QStringLiteral("isFirst"), info->tableRow.isFirst);
                map.insert(QStringLiteral("isLast"), info->tableRow.isLast);
                map.insert(QStringLiteral("rowHeight"), info->tableRow.rowHeight);
                map.insert(QStringLiteral("tableWidth"), info->tableRow.tableWidth);
                map.insert(QStringLiteral("cells"), info->tableRow.cells);
                out.tableRows.append(map);
                out.all.append(map);
            }
        }
    }
    flushFrontMatter();
    flushCode();
    flushQuote();
    return out;
}

int MarkdownHighlighter::moveCursor(int position, int direction) const {
    if (!document() || m_rawMode) return position;
    position = qBound(0, position, document()->characterCount() - 1);
    const auto block = document()->findBlock(position);
    const auto *info = data(block);
    if (!info) return position;
    if (info->decoration == QLatin1String("task") && position >= block.position() + info->decorationOffset
        && position < block.position() + info->taskContentStart)
        return direction < 0 ? qMax(0, block.position() - 1) : block.position() + info->taskContentStart;
    for (const auto &span : info->hidden) {
        const int start = block.position() + span.start;
        const int end = start + span.length;
        if (position >= start && position < end) {
            if (span.start == 0 && start == block.position()) return direction < 0 ? qMax(0, start - 1) : end;
            return direction < 0 ? start : end;
        }
    }
    return position;
}

int MarkdownHighlighter::editKey(int position, int start, int end, int key, int modifiers) {
    if (!document() || m_rawMode) return -1;

    const bool tab = key == Qt::Key_Tab || key == Qt::Key_Backtab;
    if (start == end && (tab || key == Qt::Key_Return || key == Qt::Key_Enter)) {
        const auto row = document()->findBlock(position);
        if (row.userState() <= 0 && row.previous().userState() <= 0 && row.blockNumber() > m_frontMatterEnd) {
            const auto table = findTableRange(row);
            if (table.valid) {
                const bool backwards = key == Qt::Key_Backtab || (modifiers & Qt::ShiftModifier);
                const int next = editTable(table, row, position, tab, backwards);
                // Clearing the last row exits the table without changing blocks.
                if (!tab && document()->findBlock(next).text().isEmpty()) rehighlightTableAround(table.first);
                return next;
            }
        }
    }

    // Tab / Shift+Tab indents or outdents list items cleanly (including multi-line selections).
    if (tab) {
        const bool outdent = (key == Qt::Key_Backtab) || (modifiers & Qt::ShiftModifier);
        const int lo = qBound(0, qMin(start, end), document()->characterCount() - 1);
        const int hi = qBound(0, qMax(start, end), document()->characterCount() - 1);
        const auto firstBlock = document()->findBlock(lo);
        const auto lastBlock = document()->findBlock(hi);
        static const QRegularExpression anyListRe(QStringLiteral(R"(^[ \t]*(?:[-*+]|\d+\.)\s)"));
        bool hasListLine = false;
        for (auto b = firstBlock; b.isValid(); b = b.next()) {
            if (b.userState() == 0 && anyListRe.match(b.text()).hasMatch()) {
                hasListLine = true;
                break;
            }
            if (b == lastBlock) break;
        }
        if (!hasListLine) return -1;

        QTextCursor cursor(document());
        cursor.beginEditBlock();
        int newPos = position;
        for (auto b = firstBlock; b.isValid(); b = b.next()) {
            const bool isLast = (b == lastBlock);
            const QString line = b.text();
            if (b.userState() == 0 && anyListRe.match(line).hasMatch()) {
                cursor.setPosition(b.position());
                if (outdent) {
                    int removeCount = 0;
                    if (line.startsWith(QLatin1Char('\t'))) removeCount = 1;
                    else if (line.startsWith(QLatin1String("  "))) removeCount = 2;
                    else if (line.startsWith(QLatin1Char(' '))) removeCount = 1;
                    if (removeCount > 0) {
                        cursor.setPosition(b.position() + removeCount, QTextCursor::KeepAnchor);
                        cursor.removeSelectedText();
                        if (b == firstBlock && start == end) newPos = qMax(b.position(), position - removeCount);
                    }
                } else {
                    cursor.insertText(QStringLiteral("  "));
                    if (b == firstBlock && start == end) newPos = position + 2;
                }
            }
            if (isLast) break;
        }
        cursor.endEditBlock();
        return newPos;
    }

    if (start != end) return -1;
    auto block = document()->findBlock(position);
    const auto text = block.text();
    const int offset = position - block.position();
    QTextCursor cursor(document());
    cursor.setPosition(position);
    const auto *info = data(block);

    // Backspace at the start of an indented list item outdents by one level;
    // at level 0 it removes the list/task/heading prefix cleanly.
    if (key == Qt::Key_Backspace && info && (info->decoration == QLatin1String("task") || info->decoration == QLatin1String("bullet"))) {
        const int contentOffset = (info->decoration == QLatin1String("task")) ? info->taskContentStart : info->decorationAnchor;
        if (offset == contentOffset) {
            cursor.beginEditBlock();
            if (info->decorationOffset > 0) {
                const int removeCount = text.startsWith(QLatin1Char('\t')) ? 1 : qMin(2, info->decorationOffset);
                cursor.setPosition(block.position());
                cursor.setPosition(block.position() + removeCount, QTextCursor::KeepAnchor);
                cursor.removeSelectedText();
                cursor.endEditBlock();
                return qMax(block.position(), position - removeCount);
            }
            cursor.setPosition(block.position());
            cursor.setPosition(position, QTextCursor::KeepAnchor);
            cursor.removeSelectedText();
            cursor.endEditBlock();
            return cursor.position();
        }
    }
    if (key == Qt::Key_Backspace && info) {
        for (const auto &span : info->hidden) {
            const int a = block.position() + span.start, b = a + span.length;
            if (position == b) {
                cursor.beginEditBlock();
                if (span.start == 0) {
                    cursor.setPosition(a);
                    cursor.setPosition(b, QTextCursor::KeepAnchor);
                    cursor.removeSelectedText();
                } else {
                    cursor.setPosition(a);
                    cursor.deletePreviousChar();
                }
                cursor.endEditBlock();
                return cursor.position();
            }
        }
    }
    if (key != Qt::Key_Return && key != Qt::Key_Enter) return -1;
    static const QRegularExpression fenceStartRe(QStringLiteral(R"(^\s*(`{3,}|~{3,}))"));
    if (block.userState() > 0 || fenceStartRe.match(text).hasMatch()) return -1;
    const auto task = taskExpression().match(text);
    if (task.hasMatch()) {
        const int contentStart = task.capturedStart(4) >= 0 ? task.capturedStart(4) : text.size();
        if (offset < contentStart) return -1;
        cursor.beginEditBlock();
        if (task.captured(4).trimmed().isEmpty()) {
            const QString indent = task.captured(1);
            if (!indent.isEmpty()) {
                // Outdent empty nested task by one level instead of clearing the whole line.
                const int removeCount = indent.startsWith(QLatin1Char('\t')) ? 1 : qMin(2, int(indent.size()));
                cursor.setPosition(block.position());
                cursor.setPosition(block.position() + removeCount, QTextCursor::KeepAnchor);
                cursor.removeSelectedText();
                cursor.endEditBlock();
                return block.position() + text.size() - removeCount;
            }
            cursor.setPosition(block.position());
            cursor.setPosition(block.position() + text.size(), QTextCursor::KeepAnchor);
            cursor.removeSelectedText();
        } else {
            cursor.insertText(QStringLiteral("\n") + task.captured(1) + task.captured(2) + QStringLiteral(" [ ] "));
        }
        cursor.endEditBlock();
        return cursor.position();
    }
    static const QRegularExpression list(QStringLiteral(R"(^(\s*)([-*+]|\d+\.) (.*)$)"));
    const auto match = list.match(text);
    if (!match.hasMatch()) return -1;
    cursor.beginEditBlock();
    if (match.captured(3).isEmpty()) {
        const QString indent = match.captured(1);
        if (!indent.isEmpty()) {
            const int removeCount = indent.startsWith(QLatin1Char('\t')) ? 1 : qMin(2, int(indent.size()));
            cursor.setPosition(block.position());
            cursor.setPosition(block.position() + removeCount, QTextCursor::KeepAnchor);
            cursor.removeSelectedText();
            cursor.endEditBlock();
            return block.position() + text.size() - removeCount;
        }
        cursor.setPosition(block.position());
        cursor.setPosition(block.position() + text.size(), QTextCursor::KeepAnchor);
        cursor.removeSelectedText();
    } else if (offset >= match.capturedStart(3)) {
        QString marker = match.captured(2);
        if (marker.endsWith(QLatin1Char('.'))) marker = QString::number(marker.chopped(1).toInt() + 1) + QLatin1Char('.');
        cursor.insertText(QStringLiteral("\n") + match.captured(1) + marker + QLatin1Char(' '));
    } else {
        cursor.endEditBlock();
        return -1;
    }
    cursor.endEditBlock();
    return cursor.position();
}

int MarkdownHighlighter::renumberList(int position) {
    if (!document() || m_rawMode) return -1;
    const auto current = document()->findBlock(position);
    static const QRegularExpression ordered(QStringLiteral(R"(^([ \t]*)([0-9]{1,9})\.[ \t]+)"));
    const auto item = ordered.match(current.text());
    if (!item.hasMatch() || current.userState() != 0 || current.blockNumber() <= m_frontMatterEnd) return -1;

    // Renumber siblings only. Deeper list items and indented continuations
    // belong to their parent and retain their original text.
    const QString indent = item.captured(1);
    auto sibling = [&](QTextBlock block, bool forward) {
        while (block.isValid()) {
            const auto line = block.text();
            if (block.userState() != 0 || block.blockNumber() <= m_frontMatterEnd ||
                line.trimmed().isEmpty() || !line.startsWith(indent)) break;
            if (!line.at(indent.size()).isSpace()) {
                if (ordered.match(line).hasMatch()) return block;
                break;
            }
            block = forward ? block.next() : block.previous();
        }
        return QTextBlock();
    };
    auto first = current;
    for (;;) {
        const auto previous = sibling(first.previous(), false);
        if (!previous.isValid()) break;
        first = previous;
    }
    int number = ordered.match(first.text()).captured(2).toInt();
    QTextCursor caret(document()), edit(document());
    caret.setPosition(position);
    edit.beginEditBlock();
    for (auto b = sibling(first.next(), true); b.isValid(); b = sibling(b.next(), true)) {
        const auto digits = ordered.match(b.text()).captured(2);
        const QString replacement = QString::number(++number);
        if (digits == replacement) continue;
        edit.setPosition(b.position() + indent.size());
        edit.setPosition(edit.position() + digits.size(), QTextCursor::KeepAnchor);
        edit.insertText(replacement);
    }
    edit.endEditBlock();
    return caret.position();
}

int MarkdownHighlighter::anchorPosition(const QString &fragment) const {
    if (!document()) return -1;
    QString target = fragment;
    if (target.startsWith(QLatin1Char('#'))) target.remove(0, 1);
    target = QUrl::fromPercentEncoding(target.toUtf8()).trimmed().toLower();
    if (target.isEmpty()) return 0;

    // Resolve only real, rendered footnotes. Escaped text and code have no anchor.
    if (target.startsWith(QLatin1String("fn-")) || target.startsWith(QLatin1String("fnref-"))) {
        for (auto block = document()->begin(); block.isValid(); block = block.next()) {
            for (const auto &range : block.layout()->formats()) {
                if (range.format.anchorNames().contains(target)) return block.position() + range.start;
            }
        }
    }

    static const QRegularExpression headingRe(QStringLiteral(R"(^#{1,6}\s+(.+)$)"));
    QHash<QString, int> seen;
    for (auto block = document()->begin(); block.isValid(); block = block.next()) {
        if (block.userState() > 0) continue; // Ignore headings inside fenced code blocks.
        const auto m = headingRe.match(block.text());
        if (!m.hasMatch()) continue;
        const QString base = headingSlug(m.captured(1));
        if (base.isEmpty()) continue;
        const int count = seen.value(base, 0);
        seen.insert(base, count + 1);
        const QString slug = count == 0 ? base : QStringLiteral("%1-%2").arg(base).arg(count);
        if (slug == target) return block.position();
    }
    return -1;
}

QString MarkdownHighlighter::linkAt(int position) const {
    if (!document() || m_rawMode) return {};
    const auto block = document()->findBlock(position);
    if (!block.isValid() || !block.layout()) return {};
    const int offset = position - block.position();
    for (const auto &range : block.layout()->formats()) {
        if (offset >= range.start && offset < range.start + range.length && range.format.isAnchor())
            return range.format.anchorHref();
    }
    return {};
}

bool MarkdownHighlighter::toggleTask(int position) {
    if (!document()) return false;
    const auto block = document()->findBlock(position);
    const auto *info = data(block);
    if (!info || info->decoration != QLatin1String("task")) return false;
    const auto match = taskExpression().match(block.text());
    if (!match.hasMatch()) return false;
    QTextCursor cursor(document());
    cursor.beginEditBlock();
    cursor.setPosition(block.position() + match.capturedStart(3));
    cursor.setPosition(cursor.position() + 1, QTextCursor::KeepAnchor);
    cursor.insertText(match.captured(3) == QLatin1String(" ") ? QStringLiteral("x") : QStringLiteral(" "));
    cursor.endEditBlock();
    return true;
}

int MarkdownHighlighter::taskContentPosition(int position) const {
    if (!document() || m_rawMode) return position;
    const auto block = document()->findBlock(position);
    const auto *info = data(block);
    if (!info || info->decoration != QLatin1String("task")) return position;
    const auto match = taskExpression().match(block.text());
    if (!match.hasMatch()) return position;
    const int content = match.capturedStart(4) >= 0 ? match.capturedStart(4) : block.text().size();
    return position >= block.position() + match.capturedLength(1) && position < block.position() + content
        ? block.position() + content : position;
}

QVariantMap MarkdownHighlighter::toggleWrap(int start, int end, const QString &marker) {
    if (!document() || marker.isEmpty()) return {{QStringLiteral("start"), start}, {QStringLiteral("end"), end}};
    const int lo = qBound(0, qMin(start, end), document()->characterCount() - 1);
    const int hi = qBound(0, qMax(start, end), document()->characterCount() - 1);
    const QString text = document()->toPlainText();
    const int mLen = marker.size();

    QTextCursor cursor(document());
    cursor.beginEditBlock();
    if (lo == hi) {
        if (lo >= mLen && lo + mLen <= text.size()
            && text.mid(lo - mLen, mLen) == marker && text.mid(lo, mLen) == marker) {
            cursor.setPosition(lo - mLen);
            cursor.setPosition(lo + mLen, QTextCursor::KeepAnchor);
            cursor.removeSelectedText();
            cursor.endEditBlock();
            return {{QStringLiteral("start"), lo - mLen}, {QStringLiteral("end"), lo - mLen}};
        }
        cursor.setPosition(lo);
        cursor.insertText(marker + marker);
        cursor.endEditBlock();
        return {{QStringLiteral("start"), lo + mLen}, {QStringLiteral("end"), lo + mLen}};
    }

    const QString selected = text.mid(lo, hi - lo);
    if (selected.startsWith(marker) && selected.endsWith(marker) && selected.size() >= mLen * 2) {
        cursor.setPosition(lo);
        cursor.setPosition(hi, QTextCursor::KeepAnchor);
        const QString inner = selected.mid(mLen, selected.size() - mLen * 2);
        cursor.insertText(inner);
        cursor.endEditBlock();
        return {{QStringLiteral("start"), lo}, {QStringLiteral("end"), lo + inner.size()}};
    }
    if (lo >= mLen && hi + mLen <= text.size()
        && text.mid(lo - mLen, mLen) == marker && text.mid(hi, mLen) == marker) {
        cursor.setPosition(hi);
        cursor.setPosition(hi + mLen, QTextCursor::KeepAnchor);
        cursor.removeSelectedText();
        cursor.setPosition(lo - mLen);
        cursor.setPosition(lo, QTextCursor::KeepAnchor);
        cursor.removeSelectedText();
        cursor.endEditBlock();
        return {{QStringLiteral("start"), lo - mLen}, {QStringLiteral("end"), hi - mLen}};
    }

    cursor.setPosition(lo);
    cursor.setPosition(hi, QTextCursor::KeepAnchor);
    cursor.insertText(marker + selected + marker);
    cursor.endEditBlock();
    return {{QStringLiteral("start"), lo + mLen}, {QStringLiteral("end"), hi + mLen}};
}

int MarkdownHighlighter::setHeadingLevel(int position, int level) {
    if (!document()) return position;
    level = qBound(0, level, 6);
    position = qBound(0, position, document()->characterCount() - 1);
    const auto block = document()->findBlock(position);
    const QString text = block.text();
    const int offset = position - block.position();

    static const QRegularExpression headingRe(QStringLiteral(R"(^(#{1,6}) )"));
    const auto match = headingRe.match(text);
    const int currentLevel = match.hasMatch() ? match.capturedLength(1) : 0;
    const int existingPrefixLen = match.hasMatch() ? match.capturedLength(0) : 0;
    const int targetLevel = (level == currentLevel) ? 0 : level;
    const QString newPrefix = targetLevel > 0 ? QString(targetLevel, QLatin1Char('#')) + QLatin1Char(' ') : QString();

    QTextCursor cursor(document());
    cursor.beginEditBlock();
    cursor.setPosition(block.position());
    cursor.setPosition(block.position() + existingPrefixLen, QTextCursor::KeepAnchor);
    cursor.insertText(newPrefix);
    cursor.endEditBlock();

    const int newOffset = qMax(newPrefix.size(), offset - existingPrefixLen + newPrefix.size());
    return block.position() + newOffset;
}

int MarkdownHighlighter::cycleHeading(int position) {
    if (!document()) return position;
    position = qBound(0, position, document()->characterCount() - 1);
    const auto block = document()->findBlock(position);
    static const QRegularExpression headingRe(QStringLiteral(R"(^(#{1,6}) )"));
    const auto match = headingRe.match(block.text());
    const int cur = match.hasMatch() ? match.capturedLength(1) : 0;
    const int next = (cur == 0) ? 1 : (cur < 3 ? cur + 1 : 0);
    return setHeadingLevel(position, next);
}

QVariantMap MarkdownHighlighter::toggleLinePrefix(int start, int end, const QString &prefix) {
    if (!document() || prefix.isEmpty()) return {{QStringLiteral("start"), start}, {QStringLiteral("end"), end}};
    const int lo = qBound(0, qMin(start, end), document()->characterCount() - 1);
    const int hi = qBound(0, qMax(start, end), document()->characterCount() - 1);

    const auto firstBlock = document()->findBlock(lo);
    const auto lastBlock = document()->findBlock(hi);
    bool allPrefixed = true;
    for (auto b = firstBlock; b.isValid(); b = b.next()) {
        if (!b.text().startsWith(prefix)) {
            allPrefixed = false;
            break;
        }
        if (b == lastBlock) break;
    }

    QTextCursor cursor(document());
    cursor.beginEditBlock();
    int deltaTotal = 0;
    int firstDelta = 0;
    int lineIdx = 0;
    for (auto b = firstBlock; b.isValid(); b = b.next()) {
        const bool isLast = (b == lastBlock);
        cursor.setPosition(b.position());
        if (allPrefixed) {
            cursor.setPosition(b.position() + prefix.size(), QTextCursor::KeepAnchor);
            cursor.removeSelectedText();
            if (lineIdx == 0) firstDelta = -prefix.size();
            deltaTotal -= prefix.size();
        } else if (!b.text().startsWith(prefix)) {
            cursor.insertText(prefix);
            if (lineIdx == 0) firstDelta = prefix.size();
            deltaTotal += prefix.size();
        }
        ++lineIdx;
        if (isLast) break;
    }
    cursor.endEditBlock();
    const int newStart = qMax(0, lo + firstDelta);
    const int newEnd = qMax(newStart, hi + deltaTotal);
    return {{QStringLiteral("start"), newStart}, {QStringLiteral("end"), newEnd}};
}

QVariantMap MarkdownHighlighter::insertLink(int start, int end) {
    if (!document()) return {{QStringLiteral("start"), start}, {QStringLiteral("end"), end}};
    const int lo = qBound(0, qMin(start, end), document()->characterCount() - 1);
    const int hi = qBound(0, qMax(start, end), document()->characterCount() - 1);
    const QString selected = document()->toPlainText().mid(lo, hi - lo);

    QTextCursor cursor(document());
    cursor.beginEditBlock();
    cursor.setPosition(lo);
    cursor.setPosition(hi, QTextCursor::KeepAnchor);
    if (selected.isEmpty()) {
        const QString snippet = QStringLiteral("[link text](https://)");
        cursor.insertText(snippet);
        cursor.endEditBlock();
        return {{QStringLiteral("start"), lo + 1}, {QStringLiteral("end"), lo + 10}};
    }
    const QString snippet = QStringLiteral("[%1](https://)").arg(selected);
    cursor.insertText(snippet);
    cursor.endEditBlock();
    const int urlStart = lo + 1 + selected.size() + 2;
    return {{QStringLiteral("start"), urlStart}, {QStringLiteral("end"), urlStart + 8}};
}

QVariantMap MarkdownHighlighter::insertCodeBlock(int start, int end) {
    if (!document()) return {{QStringLiteral("start"), start}, {QStringLiteral("end"), end}};
    const int lo = qBound(0, qMin(start, end), document()->characterCount() - 1);
    const int hi = qBound(0, qMax(start, end), document()->characterCount() - 1);
    const QString text = document()->toPlainText();
    const QString selected = text.mid(lo, hi - lo);
    const QString lead = (lo > 0 && text.at(lo - 1) != QLatin1Char('\n')) ? QStringLiteral("\n") : QString();
    const QString trail = (hi < text.size() && text.at(hi) != QLatin1Char('\n')) ? QStringLiteral("\n") : QString();

    QTextCursor cursor(document());
    cursor.beginEditBlock();
    cursor.setPosition(lo);
    cursor.setPosition(hi, QTextCursor::KeepAnchor);
    const QString block = lead + QStringLiteral("```\n") + selected + QStringLiteral("\n```") + trail;
    cursor.insertText(block);
    cursor.endEditBlock();
    const int bodyStart = lo + lead.size() + 4;
    return {{QStringLiteral("start"), bodyStart}, {QStringLiteral("end"), bodyStart + selected.size()}};
}

int MarkdownHighlighter::insertBlockText(int position, const QString &snippet) {
    if (!document() || snippet.isEmpty()) return position;
    position = qBound(0, position, document()->characterCount() - 1);
    const QString text = document()->toPlainText();
    const QString lead = (position > 0 && text.at(position - 1) != QLatin1Char('\n')) ? QStringLiteral("\n") : QString();
    const QString trail = (position < text.size() && text.at(position) != QLatin1Char('\n')) ? QStringLiteral("\n") : QString();
    QTextCursor cursor(document());
    cursor.beginEditBlock();
    cursor.setPosition(position);
    cursor.insertText(lead + snippet + trail);
    cursor.endEditBlock();
    return position + lead.size() + snippet.size() + trail.size();
}

void MarkdownHighlighter::highlightBlock(const QString &text) {
    auto *info = new BlockData;
    setCurrentBlockUserData(info);
    if (m_rawMode) {
        setCurrentBlockState(0);
        queueBlockMargin(currentBlock().blockNumber(), 0.0, 0.0);
        applySearchHighlights(text);
        scheduleDecorationsUpdate();
        return;
    }
    if (currentBlock().blockNumber() == 0 && (!document() || m_metaDocRevision != document()->revision())) {
        refreshDocumentMeta();
    }
    const auto cursorBlock = document()->findBlock(m_cursorPosition);
    const bool active = (cursorBlock == currentBlock());

    // YAML Front Matter (--- on line 0 closed by --- or ...).
    if (m_frontMatterEnd >= 0 && currentBlock().blockNumber() <= m_frontMatterEnd) {
        setCurrentBlockState(0);
        const bool fmActive = cursorBlock.isValid() && cursorBlock.blockNumber() <= m_frontMatterEnd;
        const bool isDelim = (currentBlock().blockNumber() == 0 || currentBlock().blockNumber() == m_frontMatterEnd);
        QTextCharFormat fmFmt = m_codeFormat;
        fmFmt.setForeground(m_muted);
        fmFmt.setProperty(QTextFormat::FontPixelSize, qMax(11, m_fontSize - 2));
        setFormat(0, text.size(), fmFmt);
        if (isDelim && !fmActive) {
            queueBlockMargin(currentBlock().blockNumber(), 0.0, 0.0);
            hide(0, text.size());
        } else {
            info->inFrontMatter = !isDelim || fmActive;
            queueBlockMargin(currentBlock().blockNumber(), 12.0, 0.0);
            if (!isDelim) {
                const int colon = text.indexOf(QLatin1Char(':'));
                if (colon > 0) {
                    QTextCharFormat keyFmt = fmFmt;
                    keyFmt.setForeground(m_accent);
                    keyFmt.setFontWeight(QFont::Bold);
                    setFormat(0, colon, keyFmt);
                }
            }
        }
        applySearchHighlights(text);
        scheduleDecorationsUpdate();
        return;
    }

    static const QRegularExpression fence(QStringLiteral(R"(^\s{0,3}(`{3,}|~{3,})(.*)$)"));
    const int previous = previousBlockState() > 0 ? previousBlockState() : 0;
    QRegularExpressionMatch match;
    int type = 0;
    int length = 0;
    if (previous || text.contains(QLatin1Char('`')) || text.contains(QLatin1Char('~'))) {
        match = fence.match(text);
        if (match.hasMatch()) {
            type = match.captured(1).startsWith(QLatin1Char('`')) ? 1 : 2;
            length = match.capturedLength(1);
        }
    }
    setCurrentBlockState(0);
    if (previous || type) {
        queueBlockMargin(currentBlock().blockNumber(), 0.0, 0.0);
        bool isFence = !previous;
        if (previous) {
            const bool closing = type == (previous & 3) && length >= ((previous & 0xffff) >> 2)
                && match.captured(2).trimmed().isEmpty();
            setCurrentBlockState(closing ? 0 : previous);
            isFence = closing;
            if (const auto *prev = data(currentBlock().previous())) {
                info->language = prev->language;
                info->scanState = prev->scanState;
                info->inMermaid = prev->inMermaid;
                info->mermaidStartBlock = prev->mermaidStartBlock;
                info->mermaidEndBlock = prev->mermaidEndBlock;
                info->mermaidCollapsed = prev->mermaidCollapsed;
            }
            if (info->mermaidCollapsed) {
                hide(0, text.size());
                scheduleDecorationsUpdate();
                return;
            }
        } else {
            setCurrentBlockState((length << 2) | type);
            info->language = match.captured(2).trimmed().toLower();
            if (m_mermaidRenderer != QLatin1String("off") && info->language == QLatin1String("mermaid")) {
                // Scan forward for the matching closing fence to collect diagram source.
                QStringList bodyLines;
                QTextBlock endBlock;
                for (auto b = currentBlock().next(); b.isValid(); b = b.next()) {
                    const QString bText = b.text();
                    if (bText.contains(QLatin1Char('`')) || bText.contains(QLatin1Char('~'))) {
                        const auto cm = fence.match(bText);
                        if (cm.hasMatch()) {
                            const int ct = cm.captured(1).startsWith(QLatin1Char('`')) ? 1 : 2;
                            if (ct == type && cm.capturedLength(1) >= length && cm.captured(2).trimmed().isEmpty()) {
                                endBlock = b;
                                break;
                            }
                        }
                    }
                    bodyLines.append(bText);
                }
                const QString mermaidSource = bodyLines.join(QLatin1Char('\n'));
                if (endBlock.isValid() && !mermaidSource.trimmed().isEmpty()) {
                    const int startNum = currentBlock().blockNumber();
                    const int endNum = endBlock.blockNumber();
                    info->inMermaid = true;
                    info->mermaidStartBlock = startNum;
                    info->mermaidEndBlock = endNum;
                    const bool mermaidActive = cursorBlock.isValid()
                        && cursorBlock.blockNumber() >= startNum
                        && cursorBlock.blockNumber() <= endNum;
                    if (!mermaidActive) {
                        const auto resolved = m_mermaid.resolve(mermaidSource, mermaidPalette(), m_mermaidRenderer);
                        if (resolved.valid && resolved.naturalSize.isValid()) {
                            const int availWidth = qMax(140, m_editorWidth - 32);
                            const double natW = resolved.naturalSize.width();
                            const double natH = resolved.naturalSize.height();
                            const double scaleW = std::min(1.0, double(availWidth) / std::max(1.0, natW));
                            int dispW = qMax(24, int(std::round(natW * scaleW)));
                            int dispH = qMax(24, int(std::round(natH * scaleW)));
                            constexpr int kMaxDiagramHeight = 640;
                            if (dispH > kMaxDiagramHeight) {
                                const double scaleH = double(kMaxDiagramHeight) / double(dispH);
                                dispH = kMaxDiagramHeight;
                                dispW = qMax(24, int(std::round(dispW * scaleH)));
                            }
                            info->mermaidCollapsed = true;
                            info->decoration = QStringLiteral("image");
                            info->decorationOffset = 0;
                            info->image.alt = QStringLiteral("Mermaid diagram");
                            info->image.url = resolved.url;
                            info->image.localPath = resolved.localPath;
                            info->image.displayWidth = dispW;
                            info->image.displayHeight = dispH;
                            info->image.editPosition = currentBlock().next().position();
                            info->image.isDiagram = true;

                            const int hiddenLines = endNum - startNum;
                            const int spacerPx = qMax(24, dispH + 8 - qMin(dispH / 2, hiddenLines));
                            QTextCharFormat spacer;
                            spacer.setProperty(QTextFormat::FontPixelSize, spacerPixelSizeForHeight(spacerPx));
                            spacer.setForeground(Qt::transparent);
                            spacer.setBackground(Qt::transparent);
                            setFormat(0, 1, spacer);
                            if (text.size() > 1) hide(1, text.size() - 1);
                            info->hidden.prepend({0, 1});
                            scheduleDecorationsUpdate();
                            return;
                        }
                    }
                }
            }
        }
        setFormat(0, text.size(), m_codeFormat);
        if (isFence) {
            if (!active) hide(0, text.size());
        } else {
            info->code = true;
            if (!info->language.isEmpty()) {
                if (const auto *lang = markyd_code_lookup_language(info->language.toUtf8().constData())) {
                    struct Context { MarkdownHighlighter *renderer; QList<int> offsets; } context{this, {0}};
                    context.offsets.reserve(text.size() + 1);
                    for (const auto point : text.toUcs4())
                        context.offsets.append(context.offsets.last() + (point > 0xffff ? 2 : 1));
                    markyd_code_scan_line(lang,
                        text.toUtf8().constData(), &info->scanState,
                        [](gint start, gint end, const gchar *tag, gpointer opaque) {
                            auto *ctx = static_cast<Context *>(opaque);
                            if (start < 0 || end < start || end >= ctx->offsets.size()) return;
                            const int a = ctx->offsets.at(start);
                            const int b = ctx->offsets.at(end);
                            QTextCharFormat style;
                            const auto headings = ctx->renderer->headingColors();
                            const QColor c0(headings.value(0).toString());
                            const QColor c1(headings.value(1).toString());
                            const QColor c2(headings.value(2).toString());
                            const QColor accent = ctx->renderer->accent();
                            const QString tok = QString::fromUtf8(tag);
                            if (tok == QLatin1String(MARKYD_TAG_CODE_KW_A)) {
                                style.setForeground(c1.isValid() ? c1 : accent);
                                style.setFontWeight(QFont::Bold);
                            } else if (tok == QLatin1String(MARKYD_TAG_CODE_KW_B) || tok == QLatin1String(MARKYD_TAG_CODE_KW_C)) {
                                style.setForeground(c0.isValid() ? c0 : accent.lighter(120));
                                style.setFontWeight(QFont::Bold);
                            } else {
                                style.setForeground(c2.isValid() ? c2 : accent.lighter(115));
                            }
                            ctx->renderer->mergeSpan(a, b - a, style);
                        }, &context);
                }
            }
            if (currentBlockState() > 0)
                setCurrentBlockState((currentBlockState() & 0xffff) | (int(info->scanState.flags) << 16));
            applySearchHighlights(text);
        }
        scheduleDecorationsUpdate();
        return;
    }

    if (text.isEmpty()) {
        queueBlockMargin(currentBlock().blockNumber(), 0.0, 0.0);
        scheduleDecorationsUpdate();
        return;
    }

    // Markdown pipe table (including side-by-side images and linked images!)
    if (text.contains(QLatin1Char('|'))) {
        const TableRange table = findTableRange(currentBlock());
        if (table.valid) {
            queueBlockMargin(currentBlock().blockNumber(), 0.0, 0.0);
            info->inTable = true;
            const bool tableActive = cursorBlock.isValid()
                && cursorBlock.blockNumber() >= table.first.blockNumber()
                && cursorBlock.blockNumber() <= table.last.blockNumber();
            if (tableActive) {
                setFormat(0, text.size(), m_codeFormat);
                QTextCharFormat pipeFmt;
                pipeFmt.setForeground(m_accent);
                for (int i = 0; i < text.size(); ++i) {
                    if (text.at(i) == QLatin1Char('|')) setFormat(i, 1, pipeFmt);
                }
                applySearchHighlights(text);
                scheduleDecorationsUpdate();
                return;
            }

            if (currentBlock() == table.delimiter) {
                hide(0, text.size());
                scheduleDecorationsUpdate();
                return;
            }

            const auto cells = tableCells(text);
            const int colCount = qMax(1, int(table.aligns.size()));
            const int availWidth = qMax(200, m_editorWidth - 16);
            const int cellPadX = 12;
            const int cellPadY = 8;
            const int colWidth = qMax(48, (availWidth - colCount - 1) / colCount);
            const int imgMaxW = qMax(36, colWidth - cellPadX);
            const bool isHeader = (currentBlock() == table.first);
            const bool isLast = (currentBlock() == table.last)
                || (currentBlock() == table.first && table.last == table.delimiter);

            QVariantList cellList;
            int rowHeight = m_fontSize + cellPadY * 2 + 4;
            bool rowHasImage = false;

            for (int c = 0; c < colCount; ++c) {
                const Span cell = cells.value(c, Span{int(text.size()), 0});
                const QString raw = cellText(text, cell);
                const QString align = c < table.aligns.size() ? table.aligns.at(c) : QStringLiteral("left");
                const auto imgMatch = raw.contains(QLatin1String("![")) ? standaloneImageExpression().match(raw) : QRegularExpressionMatch();
                QVariantMap cellMap;
                cellMap.insert(QStringLiteral("offset"), cellOffset(text, cell));
                cellMap.insert(QStringLiteral("align"), align);
                cellMap.insert(QStringLiteral("colWidth"), colWidth);

                if (imgMatch.hasMatch()) {
                    rowHasImage = true;
                    const bool linked = !imgMatch.captured(2).isEmpty();
                    const QString alt = linked ? imgMatch.captured(1) : imgMatch.captured(4);
                    const QString src = linked ? imgMatch.captured(2) : imgMatch.captured(5);
                    const QString href = linked ? imgMatch.captured(3) : QString();
                    const auto resolved = m_images.resolve(src, m_documentDirectory, m_loadRemoteImages);

                    int dispW = qMin(imgMaxW, 240);
                    int dispH = 36;
                    if (resolved.valid && resolved.naturalSize.isValid()) {
                        const double natW = resolved.naturalSize.width();
                        const double natH = resolved.naturalSize.height();
                        const double scaleW = std::min(1.0, double(imgMaxW) / std::max(1.0, natW));
                        dispW = qMax(24, int(std::round(natW * scaleW)));
                        dispH = qMax(24, int(std::round(natH * scaleW)));
                        constexpr int kMaxCellImgH = 380;
                        if (dispH > kMaxCellImgH) {
                            const double scaleH = double(kMaxCellImgH) / double(dispH);
                            dispH = kMaxCellImgH;
                            dispW = qMax(24, int(std::round(dispW * scaleH)));
                        }
                    }
                    rowHeight = qMax(rowHeight, dispH + cellPadY * 2);
                    cellMap.insert(QStringLiteral("kind"), QStringLiteral("image"));
                    cellMap.insert(QStringLiteral("alt"), alt);
                    cellMap.insert(QStringLiteral("href"), href);
                    cellMap.insert(QStringLiteral("url"), resolved.url);
                    cellMap.insert(QStringLiteral("version"), resolved.version);
                    cellMap.insert(QStringLiteral("displayWidth"), dispW);
                    cellMap.insert(QStringLiteral("displayHeight"), dispH);
                    cellMap.insert(QStringLiteral("blocked"), resolved.blocked);
                    cellMap.insert(QStringLiteral("loading"), resolved.loading);
                    cellMap.insert(QStringLiteral("missing"), !resolved.valid && !resolved.blocked && !resolved.loading);
                } else {
                    cellMap.insert(QStringLiteral("kind"), QStringLiteral("text"));
                    cellMap.insert(QStringLiteral("html"), formatCellRichText(raw, m_accent, m_codeBackground, m_inlineCodeColor, m_boldColor));
                    cellMap.insert(QStringLiteral("plain"), raw);
                    const int charsPerLine = qMax(10, (colWidth - cellPadX) / qMax(6, int(m_fontSize * 0.55)));
                    const int lines = qMax(1, int(std::ceil(double(raw.size()) / double(charsPerLine))));
                    rowHeight = qMax(rowHeight, lines * (m_fontSize + 6) + cellPadY * 2);
                }
                cellList.append(cellMap);
            }

            info->decoration = QStringLiteral("tableRow");
            info->decorationOffset = 0;
            info->tableRow.isHeader = isHeader && !rowHasImage;
            info->tableRow.isFirst = (currentBlock() == table.first);
            info->tableRow.isLast = isLast;
            info->tableRow.rowHeight = rowHeight;
            info->tableRow.tableWidth = availWidth;
            info->tableRow.cells = cellList;

            QTextCharFormat spacer;
            spacer.setProperty(QTextFormat::FontPixelSize, spacerPixelSizeForHeight(rowHeight));
            spacer.setForeground(Qt::transparent);
            spacer.setBackground(Qt::transparent);
            setFormat(0, 1, spacer);
            if (text.size() > 1) hide(1, text.size() - 1);
            info->hidden.prepend({0, 1});
            scheduleDecorationsUpdate();
            return;
        }
    }

    // Standalone image line: ![alt](src) or [![alt](src)](href)
    if (text.contains(QLatin1String("!["))) {
        const auto imgMatch = standaloneImageExpression().match(text);
        if (imgMatch.hasMatch()) {
            queueBlockMargin(currentBlock().blockNumber(), 0.0, 0.0);
            const bool linked = !imgMatch.captured(2).isEmpty();
            const QString alt = linked ? imgMatch.captured(1) : imgMatch.captured(4);
            const QString src = linked ? imgMatch.captured(2) : imgMatch.captured(5);
            const QString href = linked ? imgMatch.captured(3) : QString();
            const auto resolved = m_images.resolve(src, m_documentDirectory, m_loadRemoteImages);

            if (active) {
                QTextCharFormat syntax = m_codeFormat;
                syntax.setForeground(m_accent);
                setFormat(0, text.size(), syntax);
                applySearchHighlights(text);
            } else {
                info->decoration = QStringLiteral("image");
                info->decorationOffset = 0;
                info->image.alt = alt;
                info->image.href = href;
                info->image.url = resolved.url;
                info->image.localPath = resolved.localPath;
                info->image.version = resolved.version;
                info->image.blocked = resolved.blocked;
                info->image.loading = resolved.loading;
                info->image.missing = !resolved.valid && !resolved.blocked && !resolved.loading;

                const int availWidth = qMax(140, m_editorWidth - 32);
                int dispW = qMin(availWidth, 320);
                int dispH = 38;
                if (resolved.valid && resolved.naturalSize.isValid()) {
                    const double natW = resolved.naturalSize.width();
                    const double natH = resolved.naturalSize.height();
                    const double scaleW = std::min(1.0, double(availWidth) / std::max(1.0, natW));
                    dispW = qMax(24, int(std::round(natW * scaleW)));
                    dispH = qMax(24, int(std::round(natH * scaleW)));
                    constexpr int kMaxImageHeight = 520;
                    if (dispH > kMaxImageHeight) {
                        const double scaleH = double(kMaxImageHeight) / double(dispH);
                        dispH = kMaxImageHeight;
                        dispW = qMax(24, int(std::round(dispW * scaleH)));
                    }
                }
                info->image.displayWidth = dispW;
                info->image.displayHeight = dispH;

                QTextCharFormat spacer;
                spacer.setProperty(QTextFormat::FontPixelSize, spacerPixelSizeForHeight(dispH + 8));
                spacer.setForeground(Qt::transparent);
                spacer.setBackground(Qt::transparent);
                setFormat(0, 1, spacer);
                if (text.size() > 1) hide(1, text.size() - 1);
                info->hidden.prepend({0, 1});
            }
            scheduleDecorationsUpdate();
            return;
        }
    }

    static const QRegularExpression heading(QStringLiteral(R"(^(#{1,6}) (.*)$)"));
    static const QRegularExpression bulletRe(QStringLiteral(R"(^([ \t]*)([-*+])\s+)"));
    static const QRegularExpression orderedRe(QStringLiteral(R"(^([ \t]*)(\d+\.) )"));
    static const QRegularExpression ruleRe(QStringLiteral(R"(^\s*(-{3,}|\*{3,})\s*$)"));

    const QChar firstChar = text.at(0);
    int contentStart = 0;
    qreal desiredLeftMargin = 0.0;
    qreal desiredTextIndent = 0.0;

    auto measurePrefix = [&](const QString &prefix) -> qreal {
        QFont f = document() ? document()->defaultFont() : QFont();
        f.setPixelSize(m_fontSize);
        if (m_cachedMetricsSize != m_fontSize || m_cachedMetricsFamily != f.family()) {
            m_cachedMetricsSize = m_fontSize;
            m_cachedMetricsFamily = f.family();
            m_cachedDigitWidth = QFontMetricsF(f).horizontalAdvance(QStringLiteral("0"));
        }
        if (prefix.size() == 3 && prefix.at(1) == QLatin1Char('.') && prefix.at(2) == QLatin1Char(' ') && prefix.at(0).isDigit()) {
            // Fast path for single-digit ordered lists ("1. " .. "9. ")
            static qreal cachedSingleDigitPrefix = -1.0;
            static int cachedSingleSize = -1;
            static QString cachedSingleFamily;
            if (cachedSingleSize != m_fontSize || cachedSingleFamily != m_cachedMetricsFamily) {
                cachedSingleSize = m_fontSize;
                cachedSingleFamily = m_cachedMetricsFamily;
                cachedSingleDigitPrefix = QFontMetricsF(f).horizontalAdvance(QStringLiteral("1. "));
            }
            return cachedSingleDigitPrefix;
        }
        return QFontMetricsF(f).horizontalAdvance(prefix);
    };

    if (firstChar == QLatin1Char('#')) {
        const auto h = heading.match(text);
        if (h.hasMatch()) {
            QTextCharFormat style;
            const int headingLevel = h.capturedLength(1);
            const QColor headingColor(m_headingColors.value((headingLevel - 1) % 3).toString());
            style.setForeground(headingColor.isValid() ? headingColor : m_accent);
            style.setFontWeight(QFont::Bold);
            const double scale = headingLevel == 1 ? 1.85 : headingLevel == 2 ? 1.5 : headingLevel == 3 ? 1.25 : 1.1;
            style.setProperty(QTextFormat::FontPixelSize, int(std::round(m_fontSize * scale)));
            setFormat(0, text.size(), style);
            contentStart = h.capturedStart(2);
            info->hidden.append({0, contentStart});
        }
    } else if (firstChar == QLatin1Char('>')) {
        static const QRegularExpression quoteRe(QStringLiteral(R"(^((?:>[ \t]?)+)(.*)$)"));
        static const QRegularExpression alertRe(QStringLiteral(R"(^\[!(NOTE|TIP|IMPORTANT|WARNING|CAUTION)\]\s*$)"), QRegularExpression::CaseInsensitiveOption);
        const auto qm = quoteRe.match(text);
        if (qm.hasMatch()) {
            const QString prefix = qm.captured(1);
            const QString body = qm.captured(2);
            const int depth = prefix.count(QLatin1Char('>'));
            info->quoteDepth = depth;
            contentStart = qm.capturedStart(2);
            info->hidden.append({0, contentStart});
            desiredLeftMargin = depth * 16.0;

            const auto *prevData = data(currentBlock().previous());
            const auto am = alertRe.match(body.trimmed());
            if (am.hasMatch() && (!prevData || prevData->quoteDepth == 0)) {
                info->alertKind = am.captured(1).toLower();
                const QColor alertCol = alertAccentColor(info->alertKind, m_accent, m_darkTheme);
                QTextCharFormat hdr;
                hdr.setForeground(alertCol);
                hdr.setFontWeight(QFont::Bold);
                setFormat(contentStart, text.size() - contentStart, hdr);
                if (!active) {
                    const int openBracket = text.indexOf(QLatin1String("[!"), contentStart);
                    const int closeBracket = text.indexOf(QLatin1Char(']'), openBracket + 2);
                    if (openBracket >= contentStart && closeBracket > openBracket + 2) {
                        info->hidden.append({openBracket, 2});
                        info->hidden.append({closeBracket, 1});
                    }
                }
            } else {
                if (prevData && prevData->quoteDepth > 0 && !prevData->alertKind.isEmpty()) {
                    info->alertKind = prevData->alertKind;
                }
                QTextCharFormat quote;
                if (info->alertKind.isEmpty()) {
                    quote.setForeground(m_muted);
                    quote.setFontItalic(true);
                }
                setFormat(contentStart, text.size() - contentStart, quote);
            }
        }
    } else if (firstChar == QLatin1Char('[') && text.contains(QLatin1String("]:"))) {
        static const QRegularExpression refDefRe(QStringLiteral(R"(^\s{0,3}\[([^\]]+)\]:\s*<?(\S+?)>?(?:\s+["'(].*["')])?\s*$)"));
        const auto rm = refDefRe.match(text);
        if (rm.hasMatch() && !rm.captured(1).startsWith(QLatin1Char('^'))) {
            queueBlockMargin(currentBlock().blockNumber(), 0.0, 0.0);
            QTextCharFormat defFmt = m_codeFormat;
            defFmt.setForeground(m_muted);
            defFmt.setProperty(QTextFormat::FontPixelSize, qMax(11, m_fontSize - 2));
            setFormat(0, text.size(), defFmt);
            QTextCharFormat urlFmt = defFmt;
            urlFmt.setForeground(m_accent);
            urlFmt.setFontUnderline(true);
            urlFmt.setAnchor(true);
            urlFmt.setAnchorHref(rm.captured(2));
            setFormat(rm.capturedStart(2), rm.capturedLength(2), urlFmt);
            applySearchHighlights(text);
            scheduleDecorationsUpdate();
            return;
        }
    } else if (firstChar == QLatin1Char('-') || firstChar == QLatin1Char('*') || firstChar == QLatin1Char('+')
               || firstChar == QLatin1Char(' ') || firstChar == QLatin1Char('\t') || firstChar.isDigit()) {
        if (!active && currentBlock().next().isValid() && ruleRe.match(text).hasMatch()) {
            queueBlockMargin(currentBlock().blockNumber(), 0.0, 0.0);
            info->decoration = QStringLiteral("rule");
            hide(0, text.size());
            scheduleDecorationsUpdate();
            return;
        }
        const auto task = text.contains(QLatin1Char('[')) ? taskExpression().match(text) : QRegularExpressionMatch();
        if (task.hasMatch()) {
            const int marker = task.capturedLength(1);
            contentStart = task.capturedStart(4) >= 0 ? task.capturedStart(4) : text.size();
            const int level = leadingIndentLevel(task.captured(1));
            const qreal stepPx = qMax(20.0, m_fontSize * 1.35);
            const qreal leadPx = level * stepPx;
            const qreal slotPx = qMax(24.0, m_fontSize * 1.55);
            desiredLeftMargin = leadPx + slotPx;
            info->decoration = QStringLiteral("task");
            info->decorationOffset = marker;
            info->decorationAnchor = contentStart;
            info->listLevel = level;
            info->decorationIndent = leadPx;
            info->checked = task.captured(3) != QLatin1String(" ");
            info->taskContentStart = contentStart;
            info->taskLabel = task.captured(4);
            info->hidden.append({0, contentStart});
            if (info->checked) {
                QTextCharFormat completed;
                completed.setFontStrikeOut(true);
                completed.setForeground(m_muted);
                setFormat(contentStart, text.size() - contentStart, completed);
            }
        } else if (const auto bMatch = bulletRe.match(text); bMatch.hasMatch()) {
            const int marker = bMatch.capturedLength(1);
            contentStart = bMatch.capturedLength();
            const int level = leadingIndentLevel(bMatch.captured(1));
            const qreal stepPx = qMax(20.0, m_fontSize * 1.35);
            const qreal leadPx = level * stepPx;
            const qreal slotPx = qMax(18.0, m_fontSize * 1.2);
            desiredLeftMargin = leadPx + slotPx;
            info->decoration = QStringLiteral("bullet");
            info->decorationOffset = marker;
            info->decorationAnchor = contentStart;
            info->listLevel = level;
            info->decorationIndent = leadPx;
            info->hidden.append({0, contentStart});
        } else if (const auto marker = orderedRe.match(text); marker.hasMatch()) {
            const int leadLen = marker.capturedLength(1);
            const int level = leadingIndentLevel(marker.captured(1));
            const qreal stepPx = qMax(20.0, m_fontSize * 1.35);
            const qreal leadPx = level * stepPx;
            contentStart = marker.capturedLength();
            if (leadLen > 0) info->hidden.append({0, leadLen});
            QTextCharFormat number;
            number.setForeground(m_accent);
            setFormat(leadLen, contentStart - leadLen, number);
            const qreal numW = measurePrefix(text.mid(leadLen, contentStart - leadLen));
            desiredLeftMargin = leadPx + numW;
            desiredTextIndent = -numW;
        }
    }
    queueBlockMargin(currentBlock().blockNumber(), desiredLeftMargin, desiredTextIndent);

    static const QRegularExpression linkRe(QStringLiteral(R"(\[([^\]]+)\]\(([^)]+)\))"));
    static const QRegularExpression footnoteRe(QStringLiteral(R"(\[\^([^\s\[\]]+)\])"));
    static const QRegularExpression refLinkRe(QStringLiteral(R"(\[([^\]]+)\]\[([^\]]*)\])"));
    static const QRegularExpression urlRe(QStringLiteral(R"((https?://[^\s<>()]+|www\.[^\s<>()]+))"));

    const int n = text.size();
    for (int pos = contentStart; pos < n;) {
        const QChar ch = text.at(pos);
        if (ch == QLatin1Char('\\') && pos + 1 < n && isAsciiPunctuation(text.at(pos + 1))) {
            info->hidden.append({pos, 1});
            pos += 2;
            continue;
        }
        if (ch != QLatin1Char('*') && ch != QLatin1Char('_') && ch != QLatin1Char('~')
            && ch != QLatin1Char('`') && ch != QLatin1Char('[') && ch != QLatin1Char('h')
            && ch != QLatin1Char('w')) {
            ++pos;
            continue;
        }
        const QStringView rest = QStringView(text).mid(pos);
        QStringView delimiter;
        QTextCharFormat style;
        bool isUnderscore = false;
        if (rest.startsWith(u"***")) {
            delimiter = u"***";
            style.setFontWeight(QFont::Bold);
            style.setFontItalic(true);
            if (m_boldColor.isValid()) style.setForeground(m_boldColor);
        } else if (rest.startsWith(u"**")) {
            delimiter = u"**";
            style.setFontWeight(QFont::Bold);
            if (m_boldColor.isValid()) style.setForeground(m_boldColor);
        } else if (rest.startsWith(u"__")) {
            delimiter = u"__";
            isUnderscore = true;
            style.setFontWeight(QFont::Bold);
            if (m_boldColor.isValid()) style.setForeground(m_boldColor);
        } else if (ch == QLatin1Char('*')) {
            delimiter = u"*";
            style.setFontItalic(true);
        } else if (ch == QLatin1Char('_')) {
            delimiter = u"_";
            isUnderscore = true;
            style.setFontItalic(true);
        } else if (rest.startsWith(u"~~")) {
            delimiter = u"~~";
            style.setFontStrikeOut(true);
        } else if (ch == QLatin1Char('`')) {
            delimiter = u"`";
            style = m_codeFormat;
            style.setBackground(m_codeBackground);
            if (m_inlineCodeColor.isValid()) style.setForeground(m_inlineCodeColor);
        }

        if (!delimiter.isEmpty()) {
            // CommonMark: intraword underscores (e.g. foo_bar_baz) do not trigger emphasis.
            const bool validOpen = !isUnderscore || pos == contentStart || !text.at(pos - 1).isLetterOrNumber();
            if (validOpen) {
                int searchFrom = pos + delimiter.size();
                int end = -1;
                while ((end = text.indexOf(delimiter, searchFrom)) > pos + delimiter.size()) {
                    const int afterEnd = end + delimiter.size();
                    const bool validClose = !isUnderscore || afterEnd >= n || !text.at(afterEnd).isLetterOrNumber();
                    if (validClose) break;
                    searchFrom = end + 1;
                }
                if (end > pos + delimiter.size()) {
                    mergeSpan(pos + delimiter.size(), end - pos - delimiter.size(), style);
                    info->hidden.append({pos, int(delimiter.size())});
                    info->hidden.append({end, int(delimiter.size())});
                    pos = end + delimiter.size();
                    continue;
                }
            }
        }
        if (ch == QLatin1Char('[')) {
            const auto link = linkRe.match(text, pos, QRegularExpression::NormalMatch, QRegularExpression::AnchorAtOffsetMatchOption);
            if (link.hasMatch()) {
                style.setForeground(m_accent);
                style.setFontUnderline(true);
                style.setAnchor(true);
                style.setAnchorHref(link.captured(2));
                mergeSpan(pos + 1, link.capturedLength(1), style);
                info->hidden.append({pos, 1});
                info->hidden.append({pos + 1 + int(link.capturedLength(1)), int(link.capturedLength() - link.capturedLength(1) - 1)});
                pos += link.capturedLength();
                continue;
            }
            if (rest.startsWith(u"[^")) {
                const auto note = footnoteRe.match(text, pos, QRegularExpression::NormalMatch, QRegularExpression::AnchorAtOffsetMatchOption);
                if (note.hasMatch()) {
                    const int after = note.capturedEnd();
                    const bool definition = pos <= 3 && text.left(pos).trimmed().isEmpty()
                        && after < n && text.at(after) == QLatin1Char(':');
                    const QString id = note.captured(1).toLower();
                    const QString name = (definition ? QStringLiteral("fn-") : QStringLiteral("fnref-")) + id;
                    const QString target = (definition ? QStringLiteral("#fnref-") : QStringLiteral("#fn-")) + id;
                    style.setAnchor(true);
                    style.setAnchorNames({name});
                    style.setAnchorHref(target);
                    style.setForeground(m_accent);
                    style.setFontUnderline(true);
                    if (!definition) style.setVerticalAlignment(QTextCharFormat::AlignSuperScript);
                    mergeSpan(pos + 2, note.capturedLength(1), style);
                    info->hidden.append({pos, 2});
                    info->hidden.append({after - 1, 1});
                    pos = after;
                    continue;
                }
            }
            if (!m_refLinks.isEmpty()) {
                const auto ref = refLinkRe.match(text, pos, QRegularExpression::NormalMatch, QRegularExpression::AnchorAtOffsetMatchOption);
                if (ref.hasMatch()) {
                    const QString label = ref.captured(1);
                    const QString key = (ref.captured(2).isEmpty() ? label : ref.captured(2)).simplified().toLower();
                    const auto it = m_refLinks.constFind(key);
                    if (it != m_refLinks.constEnd()) {
                        style.setForeground(m_accent);
                        style.setFontUnderline(true);
                        style.setAnchor(true);
                        style.setAnchorHref(it.value());
                        mergeSpan(pos + 1, int(label.size()), style);
                        info->hidden.append({pos, 1});
                        info->hidden.append({pos + 1 + int(label.size()), int(ref.capturedLength() - label.size() - 1)});
                        pos += ref.capturedLength();
                        continue;
                    }
                }
            }
        }
        if ((ch == QLatin1Char('h') && (rest.startsWith(u"http://") || rest.startsWith(u"https://")))
            || (ch == QLatin1Char('w') && rest.startsWith(u"www."))) {
            const auto url = urlRe.match(text, pos, QRegularExpression::NormalMatch, QRegularExpression::AnchorAtOffsetMatchOption);
            if (url.hasMatch()) {
                auto target = url.captured();
                while (!target.isEmpty() && QStringLiteral(".,;:!?]}\"'").contains(target.back())) target.chop(1);
                style.setForeground(m_accent);
                style.setFontUnderline(true);
                style.setAnchor(true);
                style.setAnchorHref(target.startsWith(QLatin1String("www.")) ? QStringLiteral("https://") + target : target);
                mergeSpan(pos, target.size(), style);
                pos += url.capturedLength();
                continue;
            }
        }
        ++pos;
    }

    applySearchHighlights(text);

    // Hide leading indentation spaces from folded soft-wrapped list continuations
    // so reflowed list items never display double/triple spaces between joined lines.
    if (document()) {
        const QVariantList folded = document()->property("deskmdFoldedIndents").toList();
        if (folded.size() >= 2) {
            const int blockStart = currentBlock().position();
            const int blockEnd = blockStart + n;
            for (int i = 0; i + 1 < folded.size(); i += 2) {
                const int sStart = folded.at(i).toInt();
                const int sLen = folded.at(i + 1).toInt();
                if (sStart >= blockEnd) break;
                if (sStart + sLen <= blockStart) continue;
                const int localStart = qMax(0, sStart - blockStart);
                const int localEnd = qMin(n, sStart + sLen - blockStart);
                if (localEnd > localStart) {
                    bool allSpaces = true;
                    for (int k = localStart; k < localEnd; ++k) {
                        const QChar ch = text.at(k);
                        if (ch != QLatin1Char(' ') && ch != QLatin1Char('\t')) {
                            allSpaces = false;
                            break;
                        }
                    }
                    if (allSpaces) {
                        info->hidden.append({localStart, localEnd - localStart});
                    }
                }
            }
        }
    }

    const auto hidden = info->hidden;
    info->hidden.clear();
    for (const auto &span : hidden) hide(span.start, span.length);
    // A marker-only row still needs a normal font ascent and descent. Keep the
    // final character transparent and narrow without shrinking the line to 1px.
    if (contentStart == n && n > 0 && (info->decoration == QLatin1String("bullet") || info->decoration == QLatin1String("task"))) {
        auto spacer = m_hiddenFormat;
        spacer.clearProperty(QTextFormat::FontPixelSize);
        setFormat(n - 1, 1, spacer);
    }
    scheduleDecorationsUpdate();
}
