# CodeReviewBrowser

![CodeReviewBrowser screenshot](docs/image.png)

CodeReviewBrowser is a Qt 6 Widgets desktop file browser, lightweight text
editor, and `codetree.txt` context-bundle exporter for software projects.

- Browse a project root with a left folder tree, an Explorer-style file detail
  list (Name, Date modified, Type, Size), and an editable text editor.
- Tri-state checkboxes on folders and files select eligible **text** files;
  binary files stay visible for navigation but are marked `Binary (excluded)`
  and cannot be previewed, edited, or exported.
- Selection summaries show file count, total bytes, and total lines, with
  Save/Load Selection JSON manifests and per-root auto-persistence.
- The editor preserves encoding, BOM, and line endings (`CRLF`/`LF`/`CR`),
  guards oversized text files, and tracks unsaved changes.
- `codetree.txt` export (to file or clipboard) renders a deterministic tree
  header followed by fenced file sections in sorted path order.

## Building from source

Requirements: C++20 compiler, CMake 3.21+, Ninja, Qt 6.5+
(`Core`, `Gui`, `Widgets`; `Test` for unit tests).

Locate Qt once per machine without exporting `QT_DIR`:

```bat
python tools\find_env.py --write-cmake
```

```bash
python3 tools/find_env.py --write-cmake
```

That writes `build/dev-env.cmake` (gitignored); afterwards plain
`cmake --preset release` works with no environment variables. The steps below
build the release preset into `build/release`.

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
./build/release/CodeReviewBrowser.app/Contents/MacOS/CodeReviewBrowser
```

### Windows

`tools\windows\devcmd.bat` initializes MSVC + Qt + Ninja for any command:

```bat
tools\windows\devcmd.bat cmake --preset release
tools\windows\devcmd.bat cmake --build --preset release
build\release\codereviewbrowser.exe
```

A post-build step copies the Qt runtime DLLs and platform plugins next to
`codereviewbrowser.exe`, so local runs do not depend on `QT_DIR\bin` being on
`PATH`.

Python locator tests: `python tests/test_find_env.py`
(`python3 tests/test_find_env.py` on Linux/macOS).

## Packaging & installation

See [Installer/README.md](Installer/README.md) for the platform scripts,
[docs/packaging.md](docs/packaging.md) for exact staged contents and
troubleshooting, and [docs/packagingGeneral.md](docs/packagingGeneral.md) for
the cross-platform rules. Agent skills live in `.opencode/skills/`
(index: [docs/skills.md](docs/skills.md)).

| Platform | Command | Output |
|---|---|---|
| Windows | `tools\windows\devcmd.bat Installer\Windows\windeploy.bat` then `...\make-installer.bat` | `Installer/Windows/CodeReviewBrowser-<version>-offline.exe` |
| macOS | `./Installer/MacOS/macdeploy.sh` then `./Installer/MacOS/make-installer.sh` | `Installer/MacOS/CodeReviewBrowser-<version>.dmg` (or `-offline.dmg` with `--ifw`) |
| Linux | `./Installer/Linux/linuxdeploy.sh` then `./Installer/Linux/make-installer.sh` | `Installer/Linux/CodeReviewBrowser-<version>-offline.run` |

The version comes from `project(VERSION ...)` in `CMakeLists.txt` (currently
0.1.0); `Installer/sync-versions.cmake` propagates it to the installer
metadata. Associations cover folders/projects and plain-text files, not
Markdown document types.
