# DeskMD

A lightweight, native Qt 6 standalone Markdown editor for Linux. Write in plain
Markdown with live in-place formatting, inline image previews, a collapsible
sidebar for your notes folder, and persistent open project files across
restarts — with no webview and no system tray required.

## Features

- **Collapsible & resizable sidebar** (`Ctrl+\` or `F9`) with instant filtering
- **Persistent Open Files** — open Markdown files from any project folder (`Ctrl+O`, drag-and-drop, or `deskmd path/to/file.md`); they remain in your sidebar across restarts until you explicitly close them
- **Configurable notes folder** — defaults to `~/Documents/DeskMD` (not hidden), changeable anytime in Settings, with rename and recoverable `.trash` deletion
- **Live in-place Markdown editing** — headings (`#`–`######`), bold, italic, strikethrough, inline code, blockquotes, bullet/numbered lists, clickable task checkboxes, horizontal rules, clickable links (`Ctrl+click`), and fenced code blocks with syntax highlighting (`c`, `java`, `python`)
- **Inline image previews** — renders local `![alt](path)` images right inside the editor with automatic scaling, HiDPI/SVG crispness, EXIF orientation, `%20` unescaping, click-to-edit syntax, and optional remote `http(s)` image loading (disabled by default for privacy)
- **Paste & drag-and-drop images** — pasting a clipboard image or dropping an image onto the editor saves it to `assets/` and inserts the Markdown link automatically
- **Formatting toolbar & shortcuts** — bold, italic, strikethrough, headings, code, blockquotes, lists, tasks, links, images, and zoom
- **In-document Find & Replace** (`Ctrl+F` / `Ctrl+H`) with match highlighting and case sensitivity
- **Safe autosave & live file watching** — preserves original Markdown (no HTML round-trip), watches external edits, and prompts cleanly with Reload or Overwrite if a file changes on disk while you have unsaved edits
- **Native Qt 6 theming** — automatically follows your desktop's light/dark theme and fonts (with optional Light/Dark overrides), targeting **Qt 6.4+**

## Keyboard Shortcuts

| Shortcut | Action |
| --- | --- |
| `Ctrl+N` | New note in notes folder |
| `Ctrl+O` | Open external Markdown file |
| `Ctrl+W` | Close active external file |
| `Ctrl+S` | Save immediately |
| `Ctrl+F` / `Ctrl+H` | Find / Find & Replace |
| `Ctrl+\` or `F9` | Toggle sidebar |
| `Alt+Up` / `Alt+Down` | Previous / next file in sidebar |
| `Ctrl+B` / `Ctrl+I` | Bold / Italic |
| `Ctrl+Shift+X` | Strikethrough |
| `Ctrl+E` | Inline code |
| `Ctrl+K` | Insert link |
| `Ctrl+Shift+T` | Toggle task checkbox |
| `Ctrl+=` / `Ctrl+-` / `Ctrl+0` | Zoom in / out / reset |
| `Ctrl+,` | Settings |
| `Ctrl+Shift+Del` | Move current note to `.trash` |

Shortcuts can be customized in `~/.config/deskmd/shortcuts.ini` (changes apply
without restarting).

## Files

| Location | Purpose |
| --- | --- |
| `~/Documents/DeskMD/` | Default notes folder (configurable in Settings) |
| `~/Documents/DeskMD/.trash/` | Recoverable deleted notes |
| `~/.config/deskmd/settings.ini` | App preferences and notes folder path |
| `~/.config/deskmd/session.ini` | Remembered open external files and active file |
| `~/.config/deskmd/shortcuts.ini` | Customizable keyboard shortcuts |

## Building From Source

Requires **CMake 3.21+**, a **C++17** compiler, and **Qt 6.4+** (`Qt6Core`,
`Qt6Gui`, `Qt6Network`, `Qt6Qml`, `Qt6Quick`, `Qt6QuickControls2`, plus
`Qt6Svg` at runtime for icons/SVG images).

### Dependencies

**Arch Linux:**
```bash
sudo pacman -S cmake gcc qt6-base qt6-declarative qt6-svg
```

**Ubuntu 24.04+ / Debian 12+:**
```bash
sudo apt install build-essential cmake qt6-base-dev qt6-declarative-dev libgl1-mesa-dev libqt6svg6 \
  qml6-module-qtquick qml6-module-qtquick-controls qml6-module-qtquick-dialogs \
  qml6-module-qtquick-layouts qml6-module-qtquick-window
```

**Fedora:**
```bash
sudo dnf install cmake gcc-c++ qt6-qtbase-devel qt6-qtdeclarative-devel qt6-qtsvg
```

### Build, Test & Install

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build build --parallel
ctest --test-dir build --output-on-failure
sudo cmake --install build --prefix /usr
```

## Packaging

- **GitHub Releases:** `.github/workflows/package.yml` builds `.deb` (Ubuntu 24.04 / Qt 6.4) and `.rpm` (Fedora 41) packages and attaches them to each release.
- **Arch Linux (AUR):** `packaging/arch/PKGBUILD`

## License

[MIT](LICENSE)
