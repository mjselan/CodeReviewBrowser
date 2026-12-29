# CodeReviewBrowser

![CodeReviewBrowser](docs/image.png)

Double-clicking a source file shouldn't launch a heavy IDE, and you shouldn't have to re-associate dozens of extensions just to peek at code. **CodeReviewBrowser** is a fast, native Qt 6 Widgets desktop browser and lightweight editor for Windows, Linux, and macOS — with tri-state checkboxes to package exactly the files you need into a single `codetree.txt` bundle.

## Features

- **Fast 3-pane browsing:** Folder tree, Explorer-style file list (`Name`, `Size`, `Type`, `Date Modified`), and text editor/preview in resizable splitters — with Back/Forward/Up navigation, editable path bar, recent folders, and drag-and-drop opening for folders and files.
- **Read-Only by default, lossless when unlocked:** Opens files in **Read-Only** mode (`RO`) to prevent accidental edits while reviewing. Unlock with one click to edit while preserving original encoding/BOM (`UTF-8`, `UTF-8 BOM`, `UTF-16 LE/BE BOM`, `Latin-1` / Windows-1252 fallback) and line endings (`LF`, `CRLF`, `CR`, and `Mixed`).
- **Syntax highlighting:** Theme-aware `QSyntaxHighlighter` with a line-number gutter and zoom (`Ctrl+Wheel` / trackpad pinch, `Ctrl++`/`Ctrl+-`/`Ctrl+0`; on macOS `⌘`/`⌃`+scroll and pinch also zoom) for C/C++, C#, Rust, Go, Java, CMake, `.pro`, JSON, INI/CFG/TOML, Python, XML/HTML, Shell/Batch/PowerShell, JS/TS/QML, CSS, SQL, YAML, and Markdown. Guards against huge files and long minified lines.
- **Safe handling of non-text files:** Content-based binary detection keeps binary and unreadable files visible for navigation (`Binary (excluded)` / `Unreadable (excluded)`) without previewing, editing, or exporting them.
- **Smart tri-state selection:** Check folders or individual text files to build a selection queue (automatically pruning `.gitignore` matches and common build/VCS folders such as `.git`, `build`, `out`, `node_modules`, `.vs`, `.qtcreator`, `__pycache__`, and virtualenvs). Folder scans, stats, and exports run off the UI thread.
- **Selection management:** Collapsible **Selection Summary** dock with `Remove`, `Clear`, `Save...`, and `Load...` JSON manifests, live `files | bytes | lines` totals, and per-root auto-persistence.
- **`codetree.txt` export:** Save to file or copy straight to the clipboard in deterministic sorted path order, with a Unicode tree header and Markdown-fenced file sections (automatically widening fences if a file contains ```` ``` ````). Reports any skipped files.
- **Themes & live refresh:** `System` / `Light` / `Dark` theme toggle, unsaved-change prompts, and debounced `QFileSystemWatcher` auto-refresh for external changes.

## Downloads

Prebuilt installers (when tagged) are published on the [GitHub Releases](https://github.com/mjselan/CodeReviewBrowser/releases) page:

- **Windows:** `CodeReviewBrowser-<version>-windows-offline.exe`
- **macOS:** `CodeReviewBrowser-<version>-macos.dmg` (native drag-and-drop) or `-macos-offline.dmg` (IFW)
- **Linux (Ubuntu 24.04+ x86_64):** `CodeReviewBrowser-<version>-linux-offline.run`

## Building from source

**Requirements:** C++20 compiler, CMake 3.21+, Ninja, and Qt 6.5+ (`Core`, `Gui`, `Widgets`; `Test` for unit tests). On Qt 6.8+ the native color-scheme API is used for theme switching; Qt 6.5–6.7 falls back to palette-based Light/Dark themes.

Locate Qt once per machine without exporting `QT_DIR`:

- **Linux / macOS:**
  ```bash
  python3 tools/find_env.py --write-cmake
  ```
- **Windows:**
  ```bat
  python tools\find_env.py --write-cmake
  ```

This writes `build/dev-env.cmake` (gitignored), letting the CMake presets find your Qt kit automatically.

### Linux

```bash
cmake --preset release
cmake --build --preset release
./build/release/codereviewbrowser
```

### macOS

```bash
cmake --preset release
cmake --build --preset release
open build/release/CodeReviewBrowser.app
```

For an Intel + Apple Silicon universal bundle (requires a universal Qt kit and macOS 13.0+):

```bash
cmake --preset macos-universal
cmake --build --preset macos-universal
```

### Windows

`tools\windows\devcmd.bat` initializes MSVC, Qt, and Ninja for any command:

```bat
tools\windows\devcmd.bat cmake --preset release
tools\windows\devcmd.bat cmake --build --preset release
build\release\codereviewbrowser.exe
```

On Windows, a post-build step copies the Qt runtime DLLs and platform plugins next to `codereviewbrowser.exe` and `test_core.exe`, so local runs and `ctest` do not depend on `QT_DIR\bin` being on `PATH`.

## Running tests

- **Linux / macOS:**
  ```bash
  cmake --preset debug
  cmake --build --preset debug
  ctest --preset debug
  python3 tests/test_find_env.py
  ```
- **Windows:**
  ```bat
  tools\windows\devcmd.bat cmake --preset debug
  tools\windows\devcmd.bat cmake --build --preset debug
  tools\windows\devcmd.bat ctest --preset debug
  python tests\test_find_env.py
  ```

## Packaging & installation

See [Installer/README.md](Installer/README.md) for the platform scripts, [docs/packaging.md](docs/packaging.md) for exact staged contents and troubleshooting, and [docs/packagingGeneral.md](docs/packagingGeneral.md) for cross-platform packaging rules. Agent build/packaging skills live in `.opencode/skills/` (index: [docs/skills.md](docs/skills.md)).

| Platform | Command | Output |
|---|---|---|
| Windows | `tools\windows\devcmd.bat Installer\Windows\windeploy.bat` then `tools\windows\devcmd.bat Installer\Windows\make-installer.bat` | `Installer/Windows/CodeReviewBrowser-<version>-windows-offline.exe` |
| macOS | `./Installer/MacOS/macdeploy.sh` then `./Installer/MacOS/make-installer.sh` | `Installer/MacOS/CodeReviewBrowser-<version>-macos.dmg` (or `-macos-offline.dmg` with `--ifw`) |
| Linux | `./Installer/Linux/linuxdeploy.sh` then `./Installer/Linux/make-installer.sh` | `Installer/Linux/CodeReviewBrowser-<version>-linux-offline.run` |

The version comes from `project(VERSION ...)` in `CMakeLists.txt` (currently `0.1.0`); `Installer/sync-versions.cmake` propagates it to the installer metadata automatically. Shell/file associations cover folders/projects and plain-text files (no Markdown document claims).

## License

Licensed under the **GNU General Public License v3.0 (GPL-3.0)**. Copyright (C) 2026 Martin Selan. See the license text included in the installer metadata (`Installer/*/packages/com.mjselan.codereviewbrowser/meta/gpl-3.0.txt`).