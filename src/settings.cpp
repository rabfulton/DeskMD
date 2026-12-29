#include "settings.h"
#include "mermaidhelper.h"

#include <QDir>
#include <QGuiApplication>
#include <QScreen>
#include <QSettings>
#include <QTimer>
#include <QStandardPaths>
#include <QUrl>

namespace {
const QStringList &validThemeModes() {
    static const QStringList modes{
        QStringLiteral("system"),
        QStringLiteral("dark"),
        QStringLiteral("light"),
        QStringLiteral("cappuccino"),
        QStringLiteral("forest"),
        QStringLiteral("tokyo-night"),
        QStringLiteral("nord"),
        QStringLiteral("gruvbox-dark"),
        QStringLiteral("dracula"),
        QStringLiteral("solarized-light"),
        QStringLiteral("latte-cream")
    };
    return modes;
}

QString normalizeThemeMode(const QString &mode) {
    if (mode == QLatin1String("catppuccin-mocha")) return QStringLiteral("cappuccino");
    if (mode == QLatin1String("catppuccin-latte")) return QStringLiteral("latte-cream");
    return validThemeModes().contains(mode) ? mode : QStringLiteral("system");
}

QString normalizeMermaidRenderer(const QString &renderer) {
    if (renderer == QLatin1String("mmdr") || renderer == QLatin1String("mmdc")) return renderer;
    return QStringLiteral("off");
}

QString normalizePath(QString path) {
    path = path.trimmed();
    if (path.startsWith(QStringLiteral("file://"))) {
        path = QUrl(path).toLocalFile();
    }
    if (path.startsWith(QStringLiteral("~/"))) {
        path.replace(0, 1, QDir::homePath());
    }
    return path.isEmpty() ? QString() : QDir::cleanPath(path);
}
}

AppSettings::AppSettings(QObject *parent) : QObject(parent) {
    QSettings s(QSettings::IniFormat, QSettings::UserScope, QStringLiteral("deskmd"), QStringLiteral("settings"));
    m_notesDirectory = normalizePath(s.value(QStringLiteral("notesDirectory")).toString());
    if (m_notesDirectory.isEmpty()) {
        m_notesDirectory = defaultNotesDirectory();
    }
    m_fontSize = qBound(10, s.value(QStringLiteral("fontSize"), 15).toInt(), 36);
    const QString mode = s.value(QStringLiteral("themeMode"), QStringLiteral("system")).toString();
    m_themeMode = normalizeThemeMode(mode);
    m_readableWidth = s.value(QStringLiteral("readableWidth"), true).toBool();
    m_loadRemoteImages = s.value(QStringLiteral("loadRemoteImages"), false).toBool();
    if (s.contains(QStringLiteral("mermaidRenderer"))) {
        m_mermaidRenderer = normalizeMermaidRenderer(s.value(QStringLiteral("mermaidRenderer")).toString());
    } else if (s.value(QStringLiteral("renderMermaid"), false).toBool()) {
        m_mermaidRenderer = QStringLiteral("mmdr");
    }
    m_sidebarVisible = s.value(QStringLiteral("sidebarVisible"), true).toBool();
    m_sidebarWidth = qBound(180, s.value(QStringLiteral("sidebarWidth"), 260).toInt(), 520);
    m_showToolbar = s.value(QStringLiteral("showToolbar"), true).toBool();
    m_confirmDelete = s.value(QStringLiteral("confirmDelete"), true).toBool();

    m_windowSize = QSize(s.value(QStringLiteral("windowWidth"), 1080).toInt(),
                         s.value(QStringLiteral("windowHeight"), 720).toInt());
    if (auto *screen = QGuiApplication::primaryScreen()) {
        const QSize extra = s.value(QStringLiteral("windowFrameExtra")).toSize().expandedTo(QSize(0, 0));
        m_windowSize = m_windowSize.boundedTo(screen->availableGeometry().size() - extra);
    }
    m_windowSize = m_windowSize.expandedTo(QSize(560, 400));
}

QString AppSettings::defaultNotesDirectory() const {
    QString docs = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    if (docs.isEmpty()) {
        docs = QDir::homePath() + QStringLiteral("/Documents");
    }
    return QDir::cleanPath(docs + QStringLiteral("/DeskMD"));
}

void AppSettings::save() {
    QSettings s(QSettings::IniFormat, QSettings::UserScope, QStringLiteral("deskmd"), QStringLiteral("settings"));
    s.setValue(QStringLiteral("notesDirectory"), m_notesDirectory);
    s.setValue(QStringLiteral("fontSize"), m_fontSize);
    s.setValue(QStringLiteral("themeMode"), m_themeMode);
    s.setValue(QStringLiteral("readableWidth"), m_readableWidth);
    s.setValue(QStringLiteral("loadRemoteImages"), m_loadRemoteImages);
    s.setValue(QStringLiteral("mermaidRenderer"), m_mermaidRenderer);
    s.setValue(QStringLiteral("sidebarVisible"), m_sidebarVisible);
    s.setValue(QStringLiteral("sidebarWidth"), m_sidebarWidth);
    s.setValue(QStringLiteral("showToolbar"), m_showToolbar);
    s.setValue(QStringLiteral("confirmDelete"), m_confirmDelete);
    s.sync();
}

void AppSettings::setNotesDirectory(const QString &directory) {
    QString normalized = normalizePath(directory);
    if (normalized.isEmpty()) normalized = defaultNotesDirectory();
    if (!QDir::isAbsolutePath(normalized) || normalized == m_notesDirectory) return;
    m_notesDirectory = normalized;
    save();
    emit notesDirectoryChanged();
    emit changed();
}

void AppSettings::resetNotesDirectory() {
    setNotesDirectory(defaultNotesDirectory());
}

void AppSettings::setFontSize(int size) {
    size = qBound(10, size, 36);
    if (size == m_fontSize) return;
    m_fontSize = size;
    save();
    emit changed();
}

void AppSettings::setThemeMode(const QString &mode) {
    const QString normalized = normalizeThemeMode(mode);
    if (normalized == m_themeMode) return;
    m_themeMode = normalized;
    save();
    emit changed();
}

void AppSettings::setReadableWidth(bool enabled) {
    if (enabled == m_readableWidth) return;
    m_readableWidth = enabled;
    save();
    emit changed();
}

void AppSettings::setLoadRemoteImages(bool enabled) {
    if (enabled == m_loadRemoteImages) return;
    m_loadRemoteImages = enabled;
    save();
    emit changed();
}

void AppSettings::setMermaidRenderer(const QString &renderer) {
    const QString normalized = normalizeMermaidRenderer(renderer);
    if (normalized == m_mermaidRenderer) return;
    m_mermaidRenderer = normalized;
    save();
    emit changed();
}

QString AppSettings::mermaidRendererPath(const QString &renderer) const {
    const QString target = normalizeMermaidRenderer(renderer.isEmpty() ? m_mermaidRenderer : renderer);
    if (target == QLatin1String("off")) return {};
    return MermaidHelper::findRendererExecutable(target);
}

void AppSettings::setSidebarVisible(bool visible) {
    if (visible == m_sidebarVisible) return;
    m_sidebarVisible = visible;
    save();
    emit changed();
}

void AppSettings::setSidebarWidth(int width) {
    width = qBound(180, width, 520);
    if (width == m_sidebarWidth) return;
    m_sidebarWidth = width;
    save();
    emit changed();
}

void AppSettings::restoreWindow(QWindow *window) {
    QSettings s(QSettings::IniFormat, QSettings::UserScope, QStringLiteral("deskmd"), QStringLiteral("settings"));
    m_windowSize = QSize(s.value("windowWidth", 1080).toInt(), s.value("windowHeight", 720).toInt());
    const bool x11 = QGuiApplication::platformName() == QLatin1String("xcb");
    const auto savedPosition = s.value("windowFramePosition");
    QScreen *screen = window->screen();
    if (x11 && savedPosition.canConvert<QPoint>()) {
        m_framePosition = savedPosition.toPoint();
        m_frameExtra = s.value("windowFrameExtra").toSize().expandedTo(QSize(0, 0));
        if (auto *savedScreen = QGuiApplication::screenAt(*m_framePosition)) screen = savedScreen;
        else m_framePosition.reset(); // A disconnected monitor leaves placement to the WM.
    }

    // Qt sizes the client area. Account for the X11 title bar and borders
    // when fitting it into the current desktop's usable area.
    const QRect area = screen->availableGeometry();
    m_windowSize = m_windowSize.boundedTo(area.size() - m_frameExtra).expandedTo(window->minimumSize());
    if (window->size() != m_windowSize) {
        window->resize(m_windowSize);
    }
    if (m_framePosition) {
        const QSize room = (area.size() - m_windowSize - m_frameExtra).expandedTo(QSize(0, 0));
        m_framePosition->setX(qBound(area.x(), m_framePosition->x(), area.x() + room.width()));
        m_framePosition->setY(qBound(area.y(), m_framePosition->y(), area.y() + room.height()));
        window->setFramePosition(*m_framePosition);
    }
    if (s.value("windowMaximized", false).toBool()) window->setWindowState(Qt::WindowMaximized);

    // Window managers can send a resize before the maximize notification.
    // Wait for the transition to settle and keep normal geometry in memory.
    auto *settled = new QTimer(window);
    settled->setSingleShot(true);
    settled->setInterval(150);
    const auto schedule = [settled] { settled->start(); };
    connect(window, &QWindow::xChanged, settled, schedule);
    connect(window, &QWindow::yChanged, settled, schedule);
    connect(window, &QWindow::widthChanged, settled, schedule);
    connect(window, &QWindow::heightChanged, settled, schedule);
    connect(settled, &QTimer::timeout, this, [this, window] { rememberNormalGeometry(window); });
}

void AppSettings::rememberNormalGeometry(QWindow *window) {
    if (window->windowStates() != Qt::WindowNoState || window->size().isEmpty()) return;
    m_windowSize = window->size();
    if (QGuiApplication::platformName() == QLatin1String("xcb")) {
        m_framePosition = window->framePosition();
        m_frameExtra = window->frameGeometry().size() - m_windowSize;
    }
}

void AppSettings::saveWindow(QWindow *window) {
    rememberNormalGeometry(window);
    QSettings s(QSettings::IniFormat, QSettings::UserScope, QStringLiteral("deskmd"), QStringLiteral("settings"));
    s.setValue("windowWidth", m_windowSize.width());
    s.setValue("windowHeight", m_windowSize.height());
    s.setValue("windowMaximized", window->windowStates().testFlag(Qt::WindowMaximized));
    if (m_framePosition) {
        s.setValue("windowFramePosition", *m_framePosition);
        s.setValue("windowFrameExtra", m_frameExtra);
    }
}

void AppSettings::setShowToolbar(bool visible) {
    if (visible == m_showToolbar) return;
    m_showToolbar = visible;
    save();
    emit changed();
}

void AppSettings::setConfirmDelete(bool enabled) {
    if (enabled == m_confirmDelete) return;
    m_confirmDelete = enabled;
    save();
    emit changed();
}

void AppSettings::zoomIn() { setFontSize(m_fontSize + 1); }
void AppSettings::zoomOut() { setFontSize(m_fontSize - 1); }
void AppSettings::resetZoom() { setFontSize(15); }
