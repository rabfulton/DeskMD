#pragma once

#include <QColor>
#include <QHash>
#include <QObject>
#include <QPointer>
#include <QSet>
#include <QSize>
#include <QTemporaryDir>
#include <memory>

class QProcess;

class MermaidHelper : public QObject {
    Q_OBJECT
public:
    explicit MermaidHelper(QObject *parent = nullptr);
    ~MermaidHelper() override;

    struct ThemePalette {
        bool dark = true;
        QColor background;
        QColor surface;
        QColor secondary;
        QColor tertiary;
        QColor text;
        QColor accent;
        QColor border;
        QString fontFamily;
        int fontSize = 14;
    };

    struct ResolvedDiagram {
        bool valid = false;
        bool loading = false;
        bool unavailable = false;
        QString url;
        QString localPath;
        QSize naturalSize;
    };

    static QString findRendererExecutable(const QString &renderer = QStringLiteral("mmdr"));

    ResolvedDiagram resolve(const QString &source, const ThemePalette &palette, const QString &renderer);
    void cancelPending();

signals:
    void diagramReady(const QString &cacheKey);

private:
    struct CacheEntry {
        QString localPath;
        QSize size;
    };

    QString ensureThemeConfig(const ThemePalette &palette, const QString &renderer, QString *outThemeHash);
    void startRender(const QString &cacheKey, const QString &renderer, const QString &executable,
                     const QString &source, const ThemePalette &palette, const QString &configPath);
    static QSize readSvgSize(const QString &svgPath);

    QHash<QString, QString> m_executables;
    std::unique_ptr<QTemporaryDir> m_cacheDir;
    QHash<QString, CacheEntry> m_cache;
    QSet<QString> m_failed;
    QSet<QString> m_writtenConfigs;
    QHash<QString, QPointer<QProcess>> m_inflight;
};
