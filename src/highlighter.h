#pragma once

#include <QColor>
#include <QMap>
#include <QPointer>
#include <QQuickTextDocument>
#include <QSyntaxHighlighter>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>
#include "imagehelper.h"
#include "mermaidhelper.h"

class MarkdownHighlighter : public QSyntaxHighlighter {
    Q_OBJECT
    Q_PROPERTY(QQuickTextDocument *textDocument READ textDocument WRITE setTextDocument NOTIFY textDocumentChanged)
    Q_PROPERTY(QColor accent READ accent WRITE setAccent NOTIFY paletteChanged)
    Q_PROPERTY(QColor boldColor READ boldColor WRITE setBoldColor NOTIFY paletteChanged)
    Q_PROPERTY(QColor muted READ muted WRITE setMuted NOTIFY paletteChanged)
    Q_PROPERTY(QColor codeBackground READ codeBackground WRITE setCodeBackground NOTIFY paletteChanged)
    Q_PROPERTY(QColor inlineCodeColor READ inlineCodeColor WRITE setInlineCodeColor NOTIFY paletteChanged)
    Q_PROPERTY(QColor textColor READ textColor WRITE setTextColor NOTIFY paletteChanged)
    Q_PROPERTY(QColor surfaceColor READ surfaceColor WRITE setSurfaceColor NOTIFY paletteChanged)
    Q_PROPERTY(QColor editorBackground READ editorBackground WRITE setEditorBackground NOTIFY paletteChanged)
    Q_PROPERTY(QColor windowBackground READ windowBackground WRITE setWindowBackground NOTIFY paletteChanged)
    Q_PROPERTY(QColor codeBorderColor READ codeBorderColor WRITE setCodeBorderColor NOTIFY paletteChanged)
    Q_PROPERTY(QString fontFamily READ fontFamily WRITE setFontFamily NOTIFY paletteChanged)
    Q_PROPERTY(QColor searchHighlight READ searchHighlight WRITE setSearchHighlight NOTIFY paletteChanged)
    Q_PROPERTY(QColor activeSearchHighlight READ activeSearchHighlight WRITE setActiveSearchHighlight NOTIFY paletteChanged)
    Q_PROPERTY(int fontSize READ fontSize WRITE setFontSize NOTIFY paletteChanged)
    Q_PROPERTY(int cursorPosition READ cursorPosition WRITE setCursorPosition NOTIFY cursorPositionChanged)
    Q_PROPERTY(int cursorLine READ cursorLine NOTIFY cursorPositionChanged)
    Q_PROPERTY(int cursorColumn READ cursorColumn NOTIFY cursorPositionChanged)
    Q_PROPERTY(int editorWidth READ editorWidth WRITE setEditorWidth NOTIFY layoutChanged)
    Q_PROPERTY(QString documentDirectory READ documentDirectory WRITE setDocumentDirectory NOTIFY layoutChanged)
    Q_PROPERTY(bool loadRemoteImages READ loadRemoteImages WRITE setLoadRemoteImages NOTIFY layoutChanged)
    Q_PROPERTY(QString mermaidRenderer READ mermaidRenderer WRITE setMermaidRenderer NOTIFY layoutChanged)
    Q_PROPERTY(bool rawMode READ rawMode WRITE setRawMode NOTIFY rawModeChanged)
    Q_PROPERTY(bool darkTheme READ darkTheme WRITE setDarkTheme NOTIFY paletteChanged)
    Q_PROPERTY(QVariantList decorations READ decorations NOTIFY decorationsChanged)
    Q_PROPERTY(QVariantList codeBlocks READ codeBlocks NOTIFY codeBlocksChanged)
    Q_PROPERTY(QVariantList quotes READ quotes NOTIFY quotesChanged)
    Q_PROPERTY(QVariantList bullets READ bullets NOTIFY bulletsChanged)
    Q_PROPERTY(QVariantList tasks READ tasks NOTIFY tasksChanged)
    Q_PROPERTY(QVariantList rules READ rules NOTIFY rulesChanged)
    Q_PROPERTY(QVariantList images READ images NOTIFY imagesChanged)
    Q_PROPERTY(QVariantList tableRows READ tableRows NOTIFY tableRowsChanged)
    Q_PROPERTY(QVariantList headingColors READ headingColors WRITE setHeadingColors NOTIFY paletteChanged)
    Q_PROPERTY(QString searchQuery READ searchQuery WRITE setSearchQuery NOTIFY searchChanged)
    Q_PROPERTY(bool searchCaseSensitive READ searchCaseSensitive WRITE setSearchCaseSensitive NOTIFY searchChanged)
    Q_PROPERTY(int activeSearchIndex READ activeSearchIndex WRITE setActiveSearchIndex NOTIFY searchChanged)
    Q_PROPERTY(int searchMatchCount READ searchMatchCount NOTIFY searchChanged)
public:
    explicit MarkdownHighlighter(QObject *parent = nullptr);
    QQuickTextDocument *textDocument() const { return m_quickDocument; }
    void setTextDocument(QQuickTextDocument *document);

    QColor accent() const { return m_accent; }
    QColor boldColor() const { return m_boldColor; }
    QColor muted() const { return m_muted; }
    QColor codeBackground() const { return m_codeBackground; }
    QColor inlineCodeColor() const { return m_inlineCodeColor; }
    QColor textColor() const { return m_textColor; }
    QColor surfaceColor() const { return m_surfaceColor; }
    QColor editorBackground() const { return m_editorBackground; }
    QColor windowBackground() const { return m_windowBackground; }
    QColor codeBorderColor() const { return m_codeBorderColor; }
    QString fontFamily() const { return m_fontFamily; }
    QColor searchHighlight() const { return m_searchHighlight; }
    QColor activeSearchHighlight() const { return m_activeSearchHighlight; }
    int fontSize() const { return m_fontSize; }
    void setAccent(const QColor &color);
    void setBoldColor(const QColor &color);
    void setMuted(const QColor &color);
    void setCodeBackground(const QColor &color);
    void setInlineCodeColor(const QColor &color);
    void setTextColor(const QColor &color);
    void setSurfaceColor(const QColor &color);
    void setEditorBackground(const QColor &color);
    void setWindowBackground(const QColor &color);
    void setCodeBorderColor(const QColor &color);
    void setFontFamily(const QString &family);
    void setSearchHighlight(const QColor &color);
    void setActiveSearchHighlight(const QColor &color);
    void setFontSize(int size);

    int cursorPosition() const { return m_cursorPosition; }
    void setCursorPosition(int position);
    int cursorLine() const;
    int cursorColumn() const;

    int editorWidth() const { return m_editorWidth; }
    void setEditorWidth(int width);

    QString documentDirectory() const { return m_documentDirectory; }
    void setDocumentDirectory(const QString &directory);
    Q_INVOKABLE void setDocumentDirectoryQuiet(const QString &directory);

    bool loadRemoteImages() const { return m_loadRemoteImages; }
    void setLoadRemoteImages(bool enabled);

    QString mermaidRenderer() const { return m_mermaidRenderer; }
    void setMermaidRenderer(const QString &renderer);

    bool rawMode() const { return m_rawMode; }
    void setRawMode(bool enabled);

    bool darkTheme() const { return m_darkTheme; }
    void setDarkTheme(bool dark);

    QVariantList decorations() const;
    QVariantList codeBlocks() const;
    QVariantList quotes() const;
    QVariantList bullets() const;
    QVariantList tasks() const;
    QVariantList rules() const;
    QVariantList images() const;
    QVariantList tableRows() const;

    QVariantList headingColors() const { return m_headingColors; }
    void setHeadingColors(const QVariantList &colors);

    QString searchQuery() const { return m_searchQuery; }
    void setSearchQuery(const QString &query);
    bool searchCaseSensitive() const { return m_searchCaseSensitive; }
    void setSearchCaseSensitive(bool sensitive);
    int activeSearchIndex() const { return m_activeSearchIndex; }
    void setActiveSearchIndex(int index);
    int searchMatchCount() const { return m_searchMatches.size(); }

    Q_INVOKABLE int moveCursor(int position, int direction) const;
    Q_INVOKABLE int editKey(int position, int start, int end, int key, int modifiers = 0);
    Q_INVOKABLE QString linkAt(int position) const;
    Q_INVOKABLE int anchorPosition(const QString &fragment) const;
    Q_INVOKABLE int renumberList(int position);
    Q_INVOKABLE bool toggleTask(int position);
    Q_INVOKABLE int taskContentPosition(int position) const;
    Q_INVOKABLE void copyCodeBlock(int startPos, int endPos) const;

    // Formatting helpers (single undo block each).
    Q_INVOKABLE QVariantMap toggleWrap(int start, int end, const QString &marker);
    Q_INVOKABLE int setHeadingLevel(int position, int level);
    Q_INVOKABLE int cycleHeading(int position);
    Q_INVOKABLE QVariantMap toggleLinePrefix(int start, int end, const QString &prefix);
    Q_INVOKABLE QVariantMap insertLink(int start, int end);
    Q_INVOKABLE QVariantMap insertCodeBlock(int start, int end);
    Q_INVOKABLE int insertBlockText(int position, const QString &text);

    // Find & Replace helpers.
    Q_INVOKABLE QVariantMap findNext(int fromPosition = -1);
    Q_INVOKABLE QVariantMap findPrevious(int fromPosition = -1);
    Q_INVOKABLE QVariantMap replaceCurrent(const QString &replacement);
    Q_INVOKABLE int replaceAll(const QString &replacement);

signals:
    void textDocumentChanged();
    void paletteChanged();
    void cursorPositionChanged();
    void decorationsChanged();
    void codeBlocksChanged();
    void quotesChanged();
    void bulletsChanged();
    void tasksChanged();
    void rulesChanged();
    void imagesChanged();
    void tableRowsChanged();
    void layoutChanged();
    void rawModeChanged();
    void searchChanged();

protected:
    void highlightBlock(const QString &text) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    struct MatchSpan { int start; int length; };
    struct DecorationBuckets {
        QVariantList all;
        QVariantList codeBlocks;
        QVariantList quotes;
        QVariantList bullets;
        QVariantList tasks;
        QVariantList rules;
        QVariantList images;
        QVariantList tableRows;
    };
    struct PendingMargin {
        int blockNumber = 0;
        qreal leftMargin = 0.0;
        qreal textIndent = 0.0;
    };
    void mergeSpan(int start, int length, const QTextCharFormat &style);
    void hide(int start, int length);
    void queueBlockMargin(int blockNumber, qreal leftMargin, qreal textIndent);
    void applyPendingMargins();
    void updateSearchMatches(bool rehighlightNow = true);
    void applySearchHighlights(const QString &text);
    void scheduleRehighlight();
    void scheduleDecorationsUpdate();
    void flushDecorations();
    void ensureBucketsFresh() const;
    DecorationBuckets computeBuckets() const;
    void rehighlightTableAround(const QTextBlock &block);
    void rehighlightMermaidBlocks();
    void rehighlightImageBlocks();
    void rehighlightWidthDependentBlocks();
    void refreshDocumentMeta();
    int spacerPixelSizeForHeight(int targetPx) const;
    MermaidHelper::ThemePalette mermaidPalette() const;
    int frontMatterEndBlock() const { return m_frontMatterEnd; }

    QPointer<QQuickTextDocument> m_quickDocument;
    QColor m_accent{QStringLiteral("#3584e4")};
    QColor m_boldColor;
    QColor m_muted{QStringLiteral("#707880")};
    QColor m_codeBackground{QStringLiteral("#24283b")};
    QColor m_inlineCodeColor;
    QColor m_textColor;
    QColor m_surfaceColor;
    QColor m_editorBackground;
    QColor m_windowBackground;
    QColor m_codeBorderColor;
    QString m_fontFamily;
    QColor m_searchHighlight{QStringLiteral("#66f6d32d")};
    QColor m_activeSearchHighlight{QStringLiteral("#ccf6a623")};
    int m_fontSize = 15;
    int m_cursorPosition = 0;
    int m_editorWidth = 720;
    QString m_documentDirectory;
    bool m_loadRemoteImages = false;
    QString m_mermaidRenderer = QStringLiteral("off");
    bool m_rawMode = false;
    bool m_darkTheme = true;
    QVariantList m_headingColors;
    QString m_searchQuery;
    bool m_searchCaseSensitive = false;
    int m_activeSearchIndex = -1;
    QList<MatchSpan> m_searchMatches;
    ImageHelper m_images;
    MermaidHelper m_mermaid;
    QTextCharFormat m_hiddenFormat;
    QTextCharFormat m_codeFormat;
    mutable DecorationBuckets m_buckets;
    mutable bool m_decorationsDirty = true;
    bool m_decorationsQueued = false;
    bool m_rehighlightQueued = false;
    bool m_applyingMargins = false;
    QMap<int, PendingMargin> m_pendingMargins;
    QHash<QString, QString> m_refLinks;
    int m_frontMatterEnd = -1;
    int m_metaDocRevision = -1;
    QString m_cachedMetricsFamily;
    int m_cachedMetricsSize = -1;
    qreal m_cachedDigitWidth = 0.0;
    mutable QString m_cachedSpacerFamily;
    mutable qreal m_cachedLineHeightRatio = 0.0;
    QTimer m_resizeTimer;
};
