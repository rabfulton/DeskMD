#pragma once

#include <QObject>
#include <QString>

class AppSettings : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString notesDirectory READ notesDirectory WRITE setNotesDirectory NOTIFY notesDirectoryChanged)
    Q_PROPERTY(QString defaultNotesDirectory READ defaultNotesDirectory CONSTANT)
    Q_PROPERTY(int fontSize READ fontSize WRITE setFontSize NOTIFY changed)
    Q_PROPERTY(QString themeMode READ themeMode WRITE setThemeMode NOTIFY changed)
    Q_PROPERTY(bool readableWidth READ readableWidth WRITE setReadableWidth NOTIFY changed)
    Q_PROPERTY(bool loadRemoteImages READ loadRemoteImages WRITE setLoadRemoteImages NOTIFY changed)
    Q_PROPERTY(bool sidebarVisible READ sidebarVisible WRITE setSidebarVisible NOTIFY changed)
    Q_PROPERTY(int sidebarWidth READ sidebarWidth WRITE setSidebarWidth NOTIFY changed)
    Q_PROPERTY(int windowWidth READ windowWidth WRITE setWindowWidth NOTIFY changed)
    Q_PROPERTY(int windowHeight READ windowHeight WRITE setWindowHeight NOTIFY changed)
    Q_PROPERTY(bool showToolbar READ showToolbar WRITE setShowToolbar NOTIFY changed)
    Q_PROPERTY(bool confirmDelete READ confirmDelete WRITE setConfirmDelete NOTIFY changed)
public:
    explicit AppSettings(QObject *parent = nullptr);

    QString notesDirectory() const { return m_notesDirectory; }
    void setNotesDirectory(const QString &directory);
    QString defaultNotesDirectory() const;

    int fontSize() const { return m_fontSize; }
    void setFontSize(int size);

    QString themeMode() const { return m_themeMode; }
    void setThemeMode(const QString &mode);

    bool readableWidth() const { return m_readableWidth; }
    void setReadableWidth(bool enabled);

    bool loadRemoteImages() const { return m_loadRemoteImages; }
    void setLoadRemoteImages(bool enabled);

    bool sidebarVisible() const { return m_sidebarVisible; }
    void setSidebarVisible(bool visible);

    int sidebarWidth() const { return m_sidebarWidth; }
    void setSidebarWidth(int width);

    int windowWidth() const { return m_windowWidth; }
    void setWindowWidth(int width);

    int windowHeight() const { return m_windowHeight; }
    void setWindowHeight(int height);

    bool showToolbar() const { return m_showToolbar; }
    void setShowToolbar(bool visible);

    bool confirmDelete() const { return m_confirmDelete; }
    void setConfirmDelete(bool enabled);

    Q_INVOKABLE void resetNotesDirectory();
    Q_INVOKABLE void zoomIn();
    Q_INVOKABLE void zoomOut();
    Q_INVOKABLE void resetZoom();

signals:
    void notesDirectoryChanged();
    void changed();

private:
    void save();
    QString m_notesDirectory;
    int m_fontSize = 15;
    QString m_themeMode = QStringLiteral("system");
    bool m_readableWidth = true;
    bool m_loadRemoteImages = false;
    bool m_sidebarVisible = true;
    int m_sidebarWidth = 260;
    int m_windowWidth = 1080;
    int m_windowHeight = 720;
    bool m_showToolbar = true;
    bool m_confirmDelete = true;
};
