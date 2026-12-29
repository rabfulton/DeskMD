#pragma once

#include <QFileSystemWatcher>
#include <QHash>
#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>
#include <QSet>
#include <QSize>
#include <QTemporaryDir>
#include <QTimer>
#include <memory>

class QNetworkReply;

class ImageHelper : public QObject {
    Q_OBJECT
public:
    explicit ImageHelper(QObject *parent = nullptr);
    ~ImageHelper() override;

    struct ResolvedImage {
        bool valid = false;
        bool remote = false;
        bool blocked = false;
        bool loading = false;
        QString url;
        QString localPath;
        QString version;
        QSize naturalSize;
    };

    ResolvedImage resolve(const QString &src, const QString &documentDir, bool allowRemote);
    void cancelRemoteFetches();
    void clearWatchedLocalImages();

signals:
    void remoteImageReady(const QString &remoteUrl);
    void localImageChanged();

private:
    struct LocalSizeEntry {
        qint64 mtimeMs = 0;
        qint64 fileSize = 0;
        QSize size;
    };

    static bool isRemoteHttpUrl(const QString &src);
    static QString resolveLocalPath(const QString &src, const QString &documentDir);
    QSize readImageSizeCached(const QString &localPath, QString *outVersion = nullptr);
    static QSize readImageSizeUncached(const QString &localPath);
    void watchLocalPath(const QString &localPath);
    void onWatchedPathChanged();
    void startRemoteFetch(const QString &url);

    QNetworkAccessManager *m_network = nullptr;
    std::unique_ptr<QTemporaryDir> m_cacheDir;
    std::unique_ptr<QFileSystemWatcher> m_watcher;
    QTimer m_localChangeTimer;
    QSet<QString> m_watchedImages;
    QHash<QString, LocalSizeEntry> m_localSizeCache;
    QHash<QString, QString> m_remoteCache; // remoteUrl -> cached local file path
    QSet<QString> m_remoteFailed;
    QHash<QString, QPointer<QNetworkReply>> m_inflight;
};
