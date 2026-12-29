#include "mermaidhelper.h"

#include <QCryptographicHash>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTimer>
#include <QUrl>
#include <cmath>

namespace {
constexpr int kMaxCacheEntries = 128;
constexpr int kMaxInflightMmdr = 4;
constexpr int kMaxInflightMmdc = 2;
constexpr int kRenderTimeoutMmdrMs = 8000;
constexpr int kRenderTimeoutMmdcMs = 20000;
constexpr int kMmdcScale = 2;
constexpr qint64 kMaxSvgBytes = 8 * 1024 * 1024;

// Qt6Svg ignores x/y/dx/dy repositioning on <tspan> children inside <text>,
// causing multi-line labels and class members to collapse onto a single line.
// Flatten each <text>...<tspan>...</tspan>...</text> into standalone <text>
// elements with explicit absolute coordinates so QtSvg lays out every line cleanly.
QString flattenSvgTextTspans(const QString &svg) {
    if (!svg.contains(QLatin1String("<tspan"))) return svg;

    static const QRegularExpression textBlockRe(QStringLiteral(R"(<text\b([^>]*)>(.*?)</text>)"),
                                                QRegularExpression::DotMatchesEverythingOption);
    static const QRegularExpression tspanRe(QStringLiteral(R"(<tspan\b([^>]*)>(.*?)</tspan>)"),
                                            QRegularExpression::DotMatchesEverythingOption);
    static const QRegularExpression attrRe(QStringLiteral(R"re(([A-Za-z_][A-Za-z0-9_:-]*)\s*=\s*"([^"]*)")re"));

    auto parseAttrs = [&](const QString &str) {
        QList<QPair<QString, QString>> list;
        auto it = attrRe.globalMatch(str);
        while (it.hasNext()) {
            const auto m = it.next();
            list.append({m.captured(1), m.captured(2)});
        }
        return list;
    };

    auto getAttr = [](const QList<QPair<QString, QString>> &attrs, const QString &name, bool *found = nullptr) -> QString {
        for (const auto &kv : attrs) {
            if (kv.first == name) {
                if (found) *found = true;
                return kv.second;
            }
        }
        if (found) *found = false;
        return {};
    };

    QString out;
    out.reserve(svg.size() + 512);
    int lastPos = 0;
    auto it = textBlockRe.globalMatch(svg);
    while (it.hasNext()) {
        const auto m = it.next();
        out.append(QStringView(svg).mid(lastPos, m.capturedStart() - lastPos));
        lastPos = m.capturedEnd();

        const QString body = m.captured(2);
        if (!body.contains(QLatin1String("<tspan"))) {
            out.append(m.captured(0));
            continue;
        }

        const auto baseAttrs = parseAttrs(m.captured(1));
        bool hasBaseX = false, hasBaseY = false;
        double curX = getAttr(baseAttrs, QStringLiteral("x"), &hasBaseX).toDouble();
        double curY = getAttr(baseAttrs, QStringLiteral("y"), &hasBaseY).toDouble();

        QString replacement;
        auto tit = tspanRe.globalMatch(body);
        bool matchedAny = false;
        while (tit.hasNext()) {
            matchedAny = true;
            const auto tm = tit.next();
            const auto spanAttrs = parseAttrs(tm.captured(1));

            bool hasX = false, hasY = false, hasDx = false, hasDy = false;
            const QString xStr = getAttr(spanAttrs, QStringLiteral("x"), &hasX);
            const QString yStr = getAttr(spanAttrs, QStringLiteral("y"), &hasY);
            const QString dxStr = getAttr(spanAttrs, QStringLiteral("dx"), &hasDx);
            const QString dyStr = getAttr(spanAttrs, QStringLiteral("dy"), &hasDy);

            if (hasX) curX = xStr.toDouble();
            if (hasY) curY = yStr.toDouble();
            if (hasDx) curX += dxStr.toDouble();
            if (hasDy) curY += dyStr.toDouble();

            replacement.append(QStringLiteral("<text"));
            if (hasBaseX || hasX || hasDx) {
                replacement.append(QStringLiteral(" x=\"%1\"").arg(curX, 0, 'f', 2));
            }
            if (hasBaseY || hasY || hasDy) {
                replacement.append(QStringLiteral(" y=\"%1\"").arg(curY, 0, 'f', 2));
            }

            // Emit base attributes not overridden by the tspan.
            for (const auto &kv : baseAttrs) {
                if (kv.first == QLatin1String("x") || kv.first == QLatin1String("y")
                    || kv.first == QLatin1String("dx") || kv.first == QLatin1String("dy")) continue;
                bool overridden = false;
                getAttr(spanAttrs, kv.first, &overridden);
                if (!overridden) {
                    replacement.append(QStringLiteral(" %1=\"%2\"").arg(kv.first, kv.second));
                }
            }
            for (const auto &kv : spanAttrs) {
                if (kv.first == QLatin1String("x") || kv.first == QLatin1String("y")
                    || kv.first == QLatin1String("dx") || kv.first == QLatin1String("dy")) continue;
                replacement.append(QStringLiteral(" %1=\"%2\"").arg(kv.first, kv.second));
            }
            replacement.append(QLatin1Char('>'));
            replacement.append(tm.captured(2));
            replacement.append(QStringLiteral("</text>"));
        }

        out.append(matchedAny ? replacement : m.captured(0));
    }
    out.append(QStringView(svg).mid(lastPos));
    return out;
}
}

MermaidHelper::MermaidHelper(QObject *parent) : QObject(parent) {}

MermaidHelper::~MermaidHelper() {
    cancelPending();
}

QString MermaidHelper::findRendererExecutable(const QString &renderer) {
    const QString name = renderer.isEmpty() ? QStringLiteral("mmdr") : renderer;
    return QStandardPaths::findExecutable(name);
}

void MermaidHelper::cancelPending() {
    const auto procs = m_inflight.values();
    m_inflight.clear();
    for (const auto &proc : procs) {
        if (!proc) continue;
        proc->disconnect(this);
        if (proc->state() != QProcess::NotRunning) {
            proc->kill();
            proc->waitForFinished(250);
        }
        proc->deleteLater();
    }
}

QSize MermaidHelper::readSvgSize(const QString &svgPath) {
    QFile file(svgPath);
    if (!file.open(QIODevice::ReadOnly)) return {};
    const qint64 fileSize = file.size();
    if (fileSize <= 0 || fileSize > kMaxSvgBytes) return {};

    const QByteArray head = file.read(1024);
    const QString snippet = QString::fromUtf8(head);
    const int svgPos = snippet.indexOf(QLatin1String("<svg"));
    if (svgPos < 0) return {};
    const int tagEnd = snippet.indexOf(QLatin1Char('>'), svgPos);
    if (tagEnd > svgPos) {
        const QString openTag = snippet.mid(svgPos, tagEnd - svgPos + 1);
        static const QRegularExpression widthRe(QStringLiteral(R"(\bwidth="([0-9]+(?:\.[0-9]+)?))"));
        static const QRegularExpression heightRe(QStringLiteral(R"(\bheight="([0-9]+(?:\.[0-9]+)?))"));
        const auto wm = widthRe.match(openTag);
        const auto hm = heightRe.match(openTag);
        if (wm.hasMatch() && hm.hasMatch()) {
            const int w = int(std::ceil(wm.captured(1).toDouble()));
            const int h = int(std::ceil(hm.captured(1).toDouble()));
            if (w > 0 && h > 0) return QSize(w, h);
        }
        static const QRegularExpression viewBoxRe(QStringLiteral(R"(\bviewBox="[-0-9.]+\s+[-0-9.]+\s+([0-9]+(?:\.[0-9]+)?)\s+([0-9]+(?:\.[0-9]+)?))"));
        const auto vbm = viewBoxRe.match(openTag);
        if (vbm.hasMatch()) {
            const int w = int(std::ceil(vbm.captured(1).toDouble()));
            const int h = int(std::ceil(vbm.captured(2).toDouble()));
            if (w > 0 && h > 0) return QSize(w, h);
        }
    }
    file.close();

    QImageReader reader(svgPath, "svg");
    const QSize sz = reader.size();
    return (sz.isValid() && !sz.isEmpty()) ? sz : QSize();
}

QString MermaidHelper::ensureThemeConfig(const ThemePalette &palette, const QString &renderer, QString *outThemeHash) {
    const bool isMmdc = (renderer == QLatin1String("mmdc"));

    QJsonObject vars;
    if (isMmdc) {
        vars.insert(QStringLiteral("darkMode"), palette.dark);
    }
    if (palette.background.isValid()) {
        vars.insert(QStringLiteral("background"), palette.background.name());
        vars.insert(QStringLiteral("edgeLabelBackground"), palette.background.name());
    }
    if (palette.surface.isValid()) {
        vars.insert(QStringLiteral("primaryColor"), palette.surface.name());
        vars.insert(QStringLiteral("actorBkg"), palette.surface.name());
        vars.insert(QStringLiteral("labelBoxBkgColor"), palette.surface.name());
        vars.insert(QStringLiteral("noteBkgColor"), palette.surface.name());
    }
    if (palette.secondary.isValid()) vars.insert(QStringLiteral("secondaryColor"), palette.secondary.name());
    if (palette.tertiary.isValid()) {
        vars.insert(QStringLiteral("tertiaryColor"), palette.tertiary.name());
        vars.insert(QStringLiteral("clusterBkg"), palette.tertiary.name());
    }
    if (palette.text.isValid()) {
        vars.insert(QStringLiteral("primaryTextColor"), palette.text.name());
        vars.insert(QStringLiteral("actorTextColor"), palette.text.name());
        vars.insert(QStringLiteral("signalTextColor"), palette.text.name());
        vars.insert(QStringLiteral("labelTextColor"), palette.text.name());
        vars.insert(QStringLiteral("noteTextColor"), palette.text.name());
    }
    if (palette.accent.isValid()) {
        vars.insert(QStringLiteral("primaryBorderColor"), palette.accent.name());
        vars.insert(QStringLiteral("lineColor"), palette.accent.name());
        vars.insert(QStringLiteral("actorBorder"), palette.accent.name());
        vars.insert(QStringLiteral("signalColor"), palette.accent.name());
        vars.insert(QStringLiteral("labelBoxBorderColor"), palette.accent.name());
        vars.insert(QStringLiteral("noteBorderColor"), palette.accent.name());
    }
    if (palette.border.isValid()) {
        vars.insert(QStringLiteral("clusterBorder"), palette.border.name());
        vars.insert(QStringLiteral("actorLineColor"), palette.border.name());
    }
    if (!palette.fontFamily.isEmpty()) {
        vars.insert(QStringLiteral("fontFamily"), palette.fontFamily + QStringLiteral(", sans-serif"));
    }
    const int fontPx = qBound(10, palette.fontSize, 24);
    if (isMmdc) {
        vars.insert(QStringLiteral("fontSize"), QString::number(fontPx) + QStringLiteral("px"));
    } else {
        vars.insert(QStringLiteral("fontSize"), fontPx);
    }

    QJsonObject root;
    if (isMmdc) {
        root.insert(QStringLiteral("theme"), QStringLiteral("base"));
        root.insert(QStringLiteral("securityLevel"), QStringLiteral("strict"));
    }
    root.insert(QStringLiteral("themeVariables"), vars);
    const QByteArray jsonBytes = QJsonDocument(root).toJson(QJsonDocument::Compact);

    const QString themeHash = QString::fromLatin1(
        QCryptographicHash::hash(
            renderer.toUtf8() + (palette.dark ? QByteArrayLiteral(":dark:") : QByteArrayLiteral(":light:")) + jsonBytes,
            QCryptographicHash::Sha256).toHex().left(16));
    if (outThemeHash) *outThemeHash = themeHash;

    if (!m_cacheDir) m_cacheDir = std::make_unique<QTemporaryDir>();
    if (!m_cacheDir->isValid()) return {};

    const QString cfgPath = m_cacheDir->filePath(QStringLiteral("theme_") + themeHash + QStringLiteral(".json"));
    if (!m_writtenConfigs.contains(themeHash)) {
        QFile f(cfgPath);
        if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate) || f.write(jsonBytes) != jsonBytes.size()) {
            return {};
        }
        f.close();
        m_writtenConfigs.insert(themeHash);
    }
    return cfgPath;
}

void MermaidHelper::startRender(const QString &cacheKey, const QString &renderer, const QString &executable,
                                const QString &source, const ThemePalette &palette, const QString &configPath) {
    const bool isMmdc = (renderer == QLatin1String("mmdc"));
    const int maxInflight = isMmdc ? kMaxInflightMmdc : kMaxInflightMmdr;
    if (m_inflight.contains(cacheKey) || m_cache.contains(cacheKey) || m_failed.contains(cacheKey)) return;
    if (m_inflight.size() >= maxInflight) return;
    if (m_cache.size() >= kMaxCacheEntries) {
        for (const auto &entry : m_cache) QFile::remove(entry.localPath);
        m_cache.clear();
    }
    if (!m_cacheDir || !m_cacheDir->isValid() || executable.isEmpty()) return;

    const QString ext = isMmdc ? QStringLiteral(".png") : QStringLiteral(".svg");
    const QString outPath = m_cacheDir->filePath(cacheKey + ext);
    const QString tmpPath = m_cacheDir->filePath(cacheKey + QStringLiteral(".tmp") + ext);
    QString inputPath;
    QFile::remove(tmpPath);

    if (isMmdc) {
        inputPath = m_cacheDir->filePath(cacheKey + QStringLiteral(".mmd"));
        QFile inFile(inputPath);
        if (!inFile.open(QIODevice::WriteOnly | QIODevice::Truncate) || inFile.write(source.toUtf8()) < 0) {
            m_failed.insert(cacheKey);
            return;
        }
        inFile.close();
    }

    auto *proc = new QProcess(this);
    m_inflight.insert(cacheKey, proc);

    auto *timeout = new QTimer(proc);
    timeout->setSingleShot(true);
    timeout->setInterval(isMmdc ? kRenderTimeoutMmdcMs : kRenderTimeoutMmdrMs);
    connect(timeout, &QTimer::timeout, proc, [proc] {
        if (proc->state() != QProcess::NotRunning) proc->kill();
    });

    connect(proc, &QProcess::errorOccurred, this, [this, cacheKey, tmpPath, inputPath, proc](QProcess::ProcessError) {
        if (m_inflight.value(cacheKey) != proc) return;
        m_inflight.remove(cacheKey);
        QFile::remove(tmpPath);
        if (!inputPath.isEmpty()) QFile::remove(inputPath);
        m_failed.insert(cacheKey);
        proc->deleteLater();
        emit diagramReady(cacheKey);
    });

    connect(proc, &QProcess::finished, this, [this, cacheKey, isMmdc, outPath, tmpPath, inputPath, proc](int exitCode, QProcess::ExitStatus exitStatus) {
        if (m_inflight.value(cacheKey) != proc) return;
        m_inflight.remove(cacheKey);
        proc->deleteLater();
        if (!inputPath.isEmpty()) QFile::remove(inputPath);

        if (exitStatus != QProcess::NormalExit || exitCode != 0) {
            QFile::remove(tmpPath);
            m_failed.insert(cacheKey);
            emit diagramReady(cacheKey);
            return;
        }

        QSize sz;
        if (isMmdc) {
            QImageReader reader(tmpPath, "png");
            const QSize rawSize = reader.size();
            if (rawSize.isValid() && !rawSize.isEmpty()) {
                sz = QSize(qMax(1, int(std::round(double(rawSize.width()) / kMmdcScale))),
                           qMax(1, int(std::round(double(rawSize.height()) / kMmdcScale))));
            }
        } else {
            sz = readSvgSize(tmpPath);
        }

        if (!sz.isValid() || sz.isEmpty()) {
            QFile::remove(tmpPath);
            m_failed.insert(cacheKey);
            emit diagramReady(cacheKey);
            return;
        }

        if (!isMmdc) {
            QFile inFile(tmpPath);
            if (inFile.open(QIODevice::ReadOnly)) {
                const QString rawSvg = QString::fromUtf8(inFile.readAll());
                inFile.close();
                const QString fixedSvg = flattenSvgTextTspans(rawSvg);
                if (fixedSvg != rawSvg) {
                    QFile outFile(tmpPath);
                    if (outFile.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
                        outFile.write(fixedSvg.toUtf8());
                        outFile.close();
                    }
                }
            }
        }

        QFile::remove(outPath);
        if (!QFile::rename(tmpPath, outPath)) {
            QFile::remove(tmpPath);
            m_failed.insert(cacheKey);
            emit diagramReady(cacheKey);
            return;
        }
        m_cache.insert(cacheKey, CacheEntry{outPath, sz});
        emit diagramReady(cacheKey);
    });

    QStringList args;
    if (isMmdc) {
        const QString bg = palette.background.isValid() ? palette.background.name() : QStringLiteral("transparent");
        args << QStringLiteral("-i") << inputPath
             << QStringLiteral("-o") << tmpPath
             << QStringLiteral("-b") << bg
             << QStringLiteral("-s") << QString::number(kMmdcScale);
        if (!configPath.isEmpty()) {
            args << QStringLiteral("-c") << configPath;
        }
        timeout->start();
        proc->start(executable, args, QIODevice::ReadOnly);
    } else {
        args << QStringLiteral("-i") << QStringLiteral("-")
             << QStringLiteral("-o") << tmpPath
             << QStringLiteral("-e") << QStringLiteral("svg")
             << QStringLiteral("-t") << (palette.dark ? QStringLiteral("dark") : QStringLiteral("default"));
        if (!configPath.isEmpty()) {
            args << QStringLiteral("-c") << configPath;
        }
        timeout->start();
        proc->start(executable, args, QIODevice::ReadWrite);
        proc->write(source.toUtf8());
        proc->closeWriteChannel();
    }
}

MermaidHelper::ResolvedDiagram MermaidHelper::resolve(const QString &source, const ThemePalette &palette, const QString &renderer) {
    ResolvedDiagram result;
    if (renderer.isEmpty() || renderer == QLatin1String("off")) return result;
    const QString trimmed = source.trimmed();
    if (trimmed.isEmpty()) return result;

    QString executable = m_executables.value(renderer);
    if (executable.isEmpty() || !QFileInfo::exists(executable)) {
        executable = findRendererExecutable(renderer);
        m_executables.insert(renderer, executable);
    }
    if (executable.isEmpty()) {
        result.unavailable = true;
        return result;
    }

    QString themeHash;
    const QString configPath = ensureThemeConfig(palette, renderer, &themeHash);
    if (configPath.isEmpty()) return result;

    QCryptographicHash hasher(QCryptographicHash::Sha256);
    hasher.addData(renderer.toUtf8());
    hasher.addData(QByteArrayView("\0", 1));
    hasher.addData(executable.toUtf8());
    hasher.addData(QByteArrayView("\0", 1));
    hasher.addData(themeHash.toUtf8());
    hasher.addData(QByteArrayView("\0", 1));
    hasher.addData(trimmed.toUtf8());
    const QString cacheKey = QString::fromLatin1(hasher.result().toHex().left(24));

    const auto it = m_cache.constFind(cacheKey);
    if (it != m_cache.constEnd() && QFileInfo::exists(it->localPath)) {
        result.valid = true;
        result.localPath = it->localPath;
        result.url = QUrl::fromLocalFile(it->localPath).toString();
        result.naturalSize = it->size;
        return result;
    }

    if (m_failed.contains(cacheKey)) {
        return result;
    }

    result.loading = true;
    startRender(cacheKey, renderer, executable, trimmed, palette, configPath);
    return result;
}
