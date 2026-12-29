#include "keybindings.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSet>
#include <QSettings>
#include <QStandardPaths>

namespace {
const QVariantMap defaults{
    {QStringLiteral("new_note"), QStringLiteral("Ctrl+N")},
    {QStringLiteral("open_file"), QStringLiteral("Ctrl+O")},
    {QStringLiteral("close_file"), QStringLiteral("Ctrl+W")},
    {QStringLiteral("save"), QStringLiteral("Ctrl+S")},
    {QStringLiteral("find"), QStringLiteral("Ctrl+F")},
    {QStringLiteral("replace"), QStringLiteral("Ctrl+H")},
    {QStringLiteral("toggle_sidebar"), QStringLiteral("Ctrl+\\")},
    {QStringLiteral("toggle_raw"), QStringLiteral("Ctrl+Shift+M")},
    {QStringLiteral("older_note"), QStringLiteral("Alt+Up")},
    {QStringLiteral("newer_note"), QStringLiteral("Alt+Down")},
    {QStringLiteral("settings"), QStringLiteral("Ctrl+,")},
    {QStringLiteral("delete_note"), QStringLiteral("Ctrl+Shift+Del")},
    {QStringLiteral("bold"), QStringLiteral("Ctrl+B")},
    {QStringLiteral("italic"), QStringLiteral("Ctrl+I")},
    {QStringLiteral("link"), QStringLiteral("Ctrl+K")},
    {QStringLiteral("inline_code"), QStringLiteral("Ctrl+E")},
    {QStringLiteral("strikethrough"), QStringLiteral("Ctrl+Shift+X")},
    {QStringLiteral("renumber_list"), QStringLiteral("Ctrl+Shift+R")},
    {QStringLiteral("toggle_task"), QStringLiteral("Ctrl+Shift+T")},
    {QStringLiteral("zoom_in"), QStringLiteral("Ctrl+=")},
    {QStringLiteral("zoom_out"), QStringLiteral("Ctrl+-")},
    {QStringLiteral("zoom_reset"), QStringLiteral("Ctrl+0")}
};
}

Keybindings::Keybindings(const QString &path, QObject *parent) : QObject(parent),
    m_path(path.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation)
        + QStringLiteral("/deskmd/shortcuts.ini") : path) {
    if (!QFile::exists(m_path) && QDir().mkpath(QFileInfo(m_path).absolutePath())) {
        QSettings settings(m_path, QSettings::IniFormat);
        settings.beginGroup(QStringLiteral("shortcuts"));
        for (auto i = defaults.begin(); i != defaults.end(); ++i) settings.setValue(i.key(), i.value());
        settings.sync();
    }
    m_reload.setSingleShot(true);
    m_reload.setInterval(80);
    connect(&m_reload, &QTimer::timeout, this, &Keybindings::reload);
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, [this] { m_reload.start(); });
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, [this] { m_reload.start(); });
    reload();
    if (m_shortcuts.isEmpty()) {
        for (auto i = defaults.begin(); i != defaults.end(); ++i) {
            m_shortcuts[i.key()] = i.value();
            m_sequences[i.key()] = QKeySequence::fromString(i.value().toString(), QKeySequence::PortableText);
        }
    }
}

void Keybindings::reload() {
    const auto watched = m_watcher.files() + m_watcher.directories();
    if (!watched.isEmpty()) m_watcher.removePaths(watched);
    const QStringList paths{m_path, QFileInfo(m_path).absolutePath()};
    for (const auto &path : paths) if (QFile::exists(path)) m_watcher.addPath(path);
    m_error.clear();
    QFile file(m_path);
    if (!file.open(QIODevice::ReadOnly)) {
        m_error = QStringLiteral("Cannot read shortcut settings: ") + m_path;
        emit changed();
        return;
    }
    file.close();
    QSettings settings(m_path, QSettings::IniFormat);
    settings.beginGroup(QStringLiteral("shortcuts"));
    QVariantMap names;
    QMap<QString, QKeySequence> sequences;
    QSet<int> used;
    for (auto i = defaults.begin(); i != defaults.end(); ++i) {
        const auto value = settings.value(i.key(), i.value()).toString().trimmed();
        const auto sequence = QKeySequence::fromString(value, QKeySequence::PortableText);
        if (!value.isEmpty()) {
            if (sequence.count() != 1 || sequence[0].key() == Qt::Key_unknown || sequence[0].key() == 0) {
                m_error = QStringLiteral("Invalid shortcut for ") + i.key() + QStringLiteral(" in shortcuts.ini");
                break;
            }
            if (sequence[0].key() == Qt::Key_Escape) {
                m_error = QStringLiteral("Escape is reserved for closing dialogs and search.");
                break;
            }
            if (used.contains(sequence[0].toCombined())) {
                m_error = QStringLiteral("Duplicate shortcut in shortcuts.ini: ") + value;
                break;
            }
            used.insert(sequence[0].toCombined());
        }
        names[i.key()] = value.isEmpty() ? QString() : sequence.toString(QKeySequence::PortableText);
        sequences[i.key()] = sequence;
    }
    if (settings.status() != QSettings::NoError) {
        m_error = QStringLiteral("Invalid shortcut settings in shortcuts.ini");
    }
    if (m_error.isEmpty()) {
        m_shortcuts = names;
        m_sequences = sequences;
    }
    emit changed();
}

bool Keybindings::matches(const QString &action, int key, int modifiers) const {
    const auto sequence = m_sequences.value(action);
    if (sequence.isEmpty()) return false;
    constexpr int relevant = Qt::ShiftModifier | Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier;
    return sequence[0] == QKeyCombination(Qt::KeyboardModifiers(modifiers & relevant), Qt::Key(key));
}
