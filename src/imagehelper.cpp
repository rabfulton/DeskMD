#include "imagehelper.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QUrl>

namespace {
constexpr qint64 kMaxRemoteBytes = 10 * 1024 * 1024;
constexpr int kMaxRemoteCacheEntries = 128;
constexpr int kRemoteTimeoutMs = 10000;
}

ImageHelper::ImageHelper(QObject *parent) : QObject(parent) {
    m_localChangeTimer.setSingleShot(true);
    m_localChangeTimer.setInterval(150);
    connect(&m_localChangeTimer, &QTimer::timeout, this, &ImageHelper::onWatchedPathChanged);
}

ImageHelper::~ImageHelper() {
    cancelRemoteFetches();
}

bool ImageHelper::isRemoteHttpUrl(const QString &src) {
    return src.startsWith(QLatin1String("http://"), Qt::CaseInsensitive)
        || src.startsWith(QLatin1String("https://"), Qt::CaseInsensitive);
}

QString ImageHelper::resolveLocalPath(const QString &src, const QString &documentDir) {
    if (src.isEmpty()) return {};
    if (src.startsWith(QLatin1String("file://"), Qt::CaseInsensitive)) {
        const QString local = QUrl(src).toLocalFile();
        return (!local.isEmpty() && QFileInfo::exists(local)) ? QDir::cleanPath(local) : QString();
    }
    if (src.contains(QLatin1String("://"))) return {};

    auto tryCandidate = [&](const QString &candidate) -> QString {
        QString path = candidate;
        if (path.startsWith(QLatin1String("~/"))) {
            path.replace(0, 1, QDir::homePath());
        } else if (!QDir::isAbsolutePath(path) && !documentDir.isEmpty()) {
            path = QDir(documentDir).filePath(path);
        }
        path = QDir::cleanPath(path);
        const QFileInfo fi(path);
        return fi.exists() && fi.isFile() ? path : QString();
    };

    if (const QString direct = tryCandidate(src); !direct.isEmpty()) return direct;
    if (src.contains(QLatin1Char('%'))) {
        const QString unescaped = QUrl::fromPercentEncoding(src.toUtf8());
        if (unescaped != src) {
            if (const QString alt = tryCandidate(unescaped); !alt.isEmpty()) return alt;
        }
    }
    return {};
}

QSize ImageHelper::readImageSizeUncached(const QString &localPath) {
    QImageReader reader(localPath);
    reader.setAutoTransform(true);
    QSize sz = reader.size();
    if (!sz.isValid() || sz.isEmpty()) {
        const QImage img = reader.read();
        if (!img.isNull()) sz = img.size();
    }
    return sz;
}

QSize ImageHelper::readImageSizeCached(const QString &localPath, QString *outVersion) {
    const QFileInfo fi(localPath);
    if (!fi.exists()) return {};
    const qint64 mtime = fi.lastModified().toMSecsSinceEpoch();
    const qint64 fsize = fi.size();
    if (outVersion) *outVersion = QStringLiteral("%1_%2").arg(mtime).arg(fsize);
    const auto it = m_localSizeCache.constFind(localPath);
    if (it != m_localSizeCache.constEnd() && it->mtimeMs == mtime && it->fileSize == fsize) {
        return it->size;
    }
    const QSize sz = readImageSizeUncached(localPath);
    m_localSizeCache.insert(localPath, LocalSizeEntry{mtime, fsize, sz});
    return sz;
}

void ImageHelper::clearWatchedLocalImages() {
    m_localChangeTimer.stop();
    m_watchedImages.clear();
    if (m_watcher) {
        const QStringList all = m_watcher->files() + m_watcher->directories();
        if (!all.isEmpty()) m_watcher->removePaths(all);
    }
}

void ImageHelper::watchLocalPath(const QString &localPath) {
    if (localPath.isEmpty()) return;
    if (!m_watcher) {
        m_watcher = std::make_unique<QFileSystemWatcher>();
        connect(m_watcher.get(), &QFileSystemWatcher::fileChanged, this, [this] { m_localChangeTimer.start(); });
        connect(m_watcher.get(), &QFileSystemWatcher::directoryChanged, this, [this] { m_localChangeTimer.start(); });
    }
    m_watchedImages.insert(localPath);
    if (QFileInfo::exists(localPath) && !m_watcher->files().contains(localPath)) {
        m_watcher->addPath(localPath);
    }
    const QString parentDir = QFileInfo(localPath).absolutePath();
    if (QFileInfo::exists(parentDir) && !m_watcher->directories().contains(parentDir)) {
        m_watcher->addPath(parentDir);
    }
}

void ImageHelper::onWatchedPathChanged() {
    bool anyChanged = false;
    for (const QString &path : std::as_const(m_watchedImages)) {
        const QFileInfo fi(path);
        const auto it = m_localSizeCache.constFind(path);
        if (!fi.exists()) {
            if (it != m_localSizeCache.constEnd()) {
                m_localSizeCache.remove(path);
                anyChanged = true;
            }
            continue;
        }
        // Re-attach watch if the file was atomically replaced (new inode).
        if (m_watcher && !m_watcher->files().contains(path)) {
            m_watcher->addPath(path);
        }
        const qint64 mtime = fi.lastModified().toMSecsSinceEpoch();
        const qint64 fsize = fi.size();
        if (it == m_localSizeCache.constEnd() || it->mtimeMs != mtime || it->fileSize != fsize) {
            anyChanged = true;
        }
    }
    if (anyChanged) {
        emit localImageChanged();
    }
}

void ImageHelper::cancelRemoteFetches() {
    const auto replies = m_inflight.values();
    m_inflight.clear();
    for (const auto &reply : replies) {
        if (reply) {
            reply->abort();
            reply->deleteLater();
        }
    }
}

void ImageHelper::startRemoteFetch(const QString &url) {
    if (m_inflight.contains(url) || m_remoteCache.contains(url) || m_remoteFailed.contains(url)) return;
    if (m_remoteCache.size() >= kMaxRemoteCacheEntries) return;

    const QUrl parsed(url);
    if (!parsed.isValid() || (parsed.scheme() != QLatin1String("http") && parsed.scheme() != QLatin1String("https"))) {
        m_remoteFailed.insert(url);
        return;
    }

    if (!m_cacheDir) m_cacheDir = std::make_unique<QTemporaryDir>();
    if (!m_cacheDir->isValid()) return;
    if (!m_network) m_network = new QNetworkAccessManager(this);

    QNetworkRequest request(parsed);
    request.setTransferTimeout(kRemoteTimeoutMs);
    request.setMaximumRedirectsAllowed(5);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("DeskMD/1.0"));

    QNetworkReply *reply = m_network->get(request);
    m_inflight.insert(url, reply);

    connect(reply, &QNetworkReply::downloadProgress, this, [reply](qint64 received, qint64 total) {
        if (received > kMaxRemoteBytes || total > kMaxRemoteBytes) {
            reply->abort();
        }
    });

    connect(reply, &QNetworkReply::finished, this, [this, url, reply] {
        m_inflight.remove(url);
        reply->deleteLater();

        if (reply->error() != QNetworkReply::NoError) {
            m_remoteFailed.insert(url);
            emit remoteImageReady(url);
            return;
        }
        const QByteArray bytes = reply->readAll();
        if (bytes.isEmpty() || bytes.size() > kMaxRemoteBytes) {
            m_remoteFailed.insert(url);
            emit remoteImageReady(url);
            return;
        }

        const QByteArray hash = QCryptographicHash::hash(url.toUtf8(), QCryptographicHash::Sha256).toHex().left(16);
        QString ext = QFileInfo(QUrl(url).path()).suffix().toLower();
        if (ext.isEmpty() || ext.size() > 5) ext = QStringLiteral("img");
        const QString cachedPath = m_cacheDir->filePath(QString::fromLatin1(hash) + QLatin1Char('.') + ext);
        QFile out(cachedPath);
        if (!out.open(QIODevice::WriteOnly) || out.write(bytes) != bytes.size()) {
            m_remoteFailed.insert(url);
            emit remoteImageReady(url);
            return;
        }
        out.close();

        if (!readImageSizeCached(cachedPath).isValid()) {
            QFile::remove(cachedPath);
            m_remoteFailed.insert(url);
            emit remoteImageReady(url);
            return;
        }

        m_remoteCache.insert(url, cachedPath);
        emit remoteImageReady(url);
    });
}

ImageHelper::ResolvedImage ImageHelper::resolve(const QString &src, const QString &documentDir, bool allowRemote) {
    ResolvedImage result;
    if (isRemoteHttpUrl(src)) {
        result.remote = true;
        if (!allowRemote) {
            result.blocked = true;
            result.url = src;
            return result;
        }
        if (m_remoteCache.contains(src)) {
            const QString cached = m_remoteCache.value(src);
            QString version;
            const QSize sz = readImageSizeCached(cached, &version);
            if (sz.isValid() && !sz.isEmpty()) {
                result.valid = true;
                result.localPath = cached;
                result.url = QUrl::fromLocalFile(cached).toString();
                result.version = version;
                result.naturalSize = sz;
                return result;
            }
        }
        if (!m_remoteFailed.contains(src)) {
            result.loading = true;
            result.url = src;
            startRemoteFetch(src);
        }
        return result;
    }

    const QString localPath = resolveLocalPath(src, documentDir);
    if (localPath.isEmpty()) return result;
    watchLocalPath(localPath);
    QString version;
    const QSize sz = readImageSizeCached(localPath, &version);
    if (!sz.isValid() || sz.isEmpty()) return result;

    result.valid = true;
    result.localPath = localPath;
    result.url = QUrl::fromLocalFile(localPath).toString();
    result.version = version;
    result.naturalSize = sz;
    return result;
}
