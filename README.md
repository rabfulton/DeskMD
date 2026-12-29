# DeskMD

A lightweight, native Qt 6 standalone Markdown editor for Linux. Write in plain
Markdown with live in-place formatting, inline image previews, Markdown tables,
a collapsible sidebar for your notes folder, and persistent open project files
across restarts — with no webview and no system tray required.

![DeskMD showing live Markdown rendering, side-by-side images in a table, internal links, persistent open files in the sidebar, and the top-right raw mode switch](screenshots/Screenshot.png)

## Features

- **Collapsible & resizable sidebar** (`Ctrl+\` or `F9`) with instant filtering
- **Persistent Open Files** — open Markdown files from any project folder (`Ctrl+O`, drag-and-drop, or `deskmd path/to/file.md`); they remain in your sidebar across restarts until you explicitly close them
- **Configurable notes folder** — defaults to `~/Documents/DeskMD` (not hidden), changeable anytime in Settings, with rename and recoverable `.trash` deletion
- **Live in-place Markdown editing** — headings (`#`–`######`), bold, italic, strikethrough, inline code, blockquotes, nested bullet/numbered lists with hanging indents and `Tab`/`Shift+Tab` indenting, clickable task checkboxes, horizontal rules, Markdown tables, and fenced code blocks with syntax highlighting (`c`, `java`, `python`)
- **Inline images & tables** — renders local `![alt](path)` images (standalone or side-by-side inside tables) with automatic scaling, HiDPI/SVG crispness, EXIF orientation, `%20` unescaping, click-to-edit syntax, and optional remote `http(s)` image loading (disabled by default for privacy)
- **Internal & external links** — `Ctrl+click` jumps to same-document `#heading` anchors, opens relative `.md` links directly inside DeskMD, and launches web/external links in your default browser
- **Per-file Raw plain-text toggle** — unobtrusive switch in the top-right of the editor (`Ctrl+Shift+M`) toggles between rendered Markdown and literal plain text, remembered per file while tracked in the sidebar
- **Paste & drag-and-drop images** — pasting a clipboard image or dropping an image onto the editor saves it to `assets/` and inserts the Markdown link automatically
- **Formatting toolbar & shortcuts** — bold, italic, strikethrough, headings, code, blockquotes, lists, tasks, links, images, and `Ctrl+Wheel` zoom
- **In-document Find & Replace** (`Ctrl+F` / `Ctrl+H`) with match highlighting and case sensitivity
- **Safe autosave & live file watching** — preserves original Markdown (no HTML round-trip or noisy line-wrap diffs), watches external edits including atomic saves, and prompts cleanly with Reload or Overwrite on conflicts
- **11 built-in color schemes** — Follow System, Midnight Dark, Clean Light, Cappuccino, Deep Forest, Tokyo Night, Nord, Gruvbox Dark, Dracula, Solarized Light, and Latte Cream, targeting **Qt 6.4+**

## Keyboard Shortcuts

| Shortcut | Action |
| --- | --- |
| `Ctrl+N` | New note in notes folder |
| `Ctrl+O` | Open external Markdown file |
| `Ctrl+W` | Close active external file |
| `Ctrl+S` | Save immediately |
| `Ctrl+F` / `Ctrl+H` | Find / Find & Replace |
| `Ctrl+\` or `F9` | Toggle sidebar |
| `Ctrl+Shift+M` | Toggle Rendered / Raw plain text (per file) |
| `Alt+Up` / `Alt+Down` | Previous / next file in sidebar |
| `Tab` / `Shift+Tab` | Indent / outdent list items |
| `Ctrl+B` / `Ctrl+I` | Bold / Italic |
| `Ctrl+Shift+X` | Strikethrough |
| `Ctrl+E` | Inline code |
| `Ctrl+K` | Insert link |
| `Ctrl+Shift+T` | Toggle task checkbox |
| `Ctrl+=` / `Ctrl+-` / `Ctrl+0` | Zoom in / out / reset (or `Ctrl+Wheel`) |
| `Ctrl+,` | Settings |
| `Ctrl+Shift+Del` | Move current note to `.trash` |

Shortcuts can be customized in `~/.config/deskmd/shortcuts.ini` (changes apply
without restarting).

## Files

| Location | Purpose |
| --- | --- |
| `~/Documents/DeskMD/` | Default notes folder (configurable in Settings) |
| `~/Documents/DeskMD/.trash/` | Recoverable deleted notes |
| `~/.config/deskmd/settings.ini` | App preferences, color scheme, and notes folder |
| `~/.config/deskmd/session.ini` | Remembered open external files and per-file raw mode |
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
  qml6-module-qtqml-workerscript qml6-module-qtquick \
  qml6-module-qtquick-controls qml6-module-qtquick-dialogs \
  qml6-module-qtquick-layouts qml6-module-qtquick-templates qml6-module-qtquick-window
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
