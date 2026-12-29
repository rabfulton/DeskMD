#pragma once

#include <QHash>
#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>
#include <QSet>
#include <QSize>
#include <QTemporaryDir>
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
        QSize naturalSize;
    };

    ResolvedImage resolve(const QString &src, const QString &documentDir, bool allowRemote);
    void cancelRemoteFetches();

signals:
    void remoteImageReady(const QString &remoteUrl);

private:
    struct LocalSizeEntry {
        qint64 mtimeMs = 0;
        qint64 fileSize = 0;
        QSize size;
    };

    static bool isRemoteHttpUrl(const QString &src);
    static QString resolveLocalPath(const QString &src, const QString &documentDir);
    QSize readImageSizeCached(const QString &localPath);
    static QSize readImageSizeUncached(const QString &localPath);
    void startRemoteFetch(const QString &url);

    QNetworkAccessManager *m_network = nullptr;
    std::unique_ptr<QTemporaryDir> m_cacheDir;
    QHash<QString, LocalSizeEntry> m_localSizeCache;
    QHash<QString, QString> m_remoteCache; // remoteUrl -> cached local file path
    QSet<QString> m_remoteFailed;
    QHash<QString, QPointer<QNetworkReply>> m_inflight;
};
