# DeskMD

A fast, native Qt 6 Markdown editor for Linux — no Electron, no webview, and no
split preview pane. Keep your notes folder and Markdown files from across your
projects together in one clean sidebar.

![DeskMD showing live Markdown rendering, side-by-side images in a table, internal links, persistent open files in the sidebar, and the top-right raw mode switch](screenshots/Screenshot.png)

## Features

- **Native Qt 6, zero webview** — instant startup, low memory, crisp desktop scrolling, and Qt 6.4+ compatibility across Linux distros
- **Live in-place editing, pure Markdown on disk** — headings, lists, checkboxes, tables, syntax-highlighted code blocks, and inline images render right as you type without an HTML round-trip or noisy line-wrap diffs
- **Notes and project files in one sidebar** — combines your configurable notes folder (`~/Documents/DeskMD`) with Markdown files opened from any project repo, remembering open files across restarts until you close them
- **Per-file Raw plain-text switch** — flip any document between rendered Markdown and literal plain text from the top-right switch (`Ctrl+Shift+M`), remembered per file
- **Inline images & internal links** — renders local images (standalone or side-by-side in tables), saves pasted/dropped images into `assets/`, jumps to `#heading` anchors, and opens relative `.md` links directly inside DeskMD
- **Safe alongside git and other editors** — automatically reloads external edits (including atomic saves) and prompts with Reload or Overwrite if a file changes on disk while you have unsaved edits
- **11 distinct color schemes** — Follow System, Midnight Dark, Clean Light, Cappuccino, Deep Forest, Tokyo Night, Nord, Gruvbox Dark, Dracula, Solarized Light, and Latte Cream

## Installation

### Arch Linux (AUR)

Install [deskmd-git](https://aur.archlinux.org/packages/deskmd-git) from the AUR (for example with `yay`):

```bash
yay -S deskmd-git
```

### Debian / Ubuntu (`.deb`)

Download the `.deb` package from [GitHub Releases](https://github.com/rabfulton/DeskMD/releases) and install it:

```bash
sudo apt install ./deskmd_*.deb
```

### Fedora / RHEL (`.rpm`)

Download the `.rpm` package from [GitHub Releases](https://github.com/rabfulton/DeskMD/releases) and install it:

```bash
sudo dnf install ./deskmd-*.rpm
```

## Files

| Location | Purpose |
| --- | --- |
| `~/Documents/DeskMD/` | Default notes folder (configurable in Settings) |
| `~/Documents/DeskMD/.trash/` | Recoverable deleted notes |
| `~/.config/deskmd/settings.ini` | App preferences, color scheme, and notes folder |
| `~/.config/deskmd/session.ini` | Remembered open external files and per-file raw mode |
| `~/.config/deskmd/shortcuts.ini` | Customizable keyboard shortcuts |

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
