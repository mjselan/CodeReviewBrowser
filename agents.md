You are an expert C++/Qt developer. Build `CodeReviewBrowser`, a desktop software-project file browser, lightweight text editor, and context-bundle (`codetree.txt`) exporter using Qt 6 (6.11+ recommended) and CMake. Target Windows, macOS, and Linux.



\## Purpose \& Core Workflow



\- Quickly browse and review software project files (Qt, Visual Studio, VS Code, PlatformIO, etc.).

\- Windows Explorer-inspired left navigation/selection area paired with an editable text editor on the right.

\- Tri-state checkboxes on both folders and files select eligible text files for review/export; selected paths are concatenated in sorted tree/alphabetical order into a single text bundle (e.g. `codetree.txt`) or copied to the clipboard for sharing/LLM workflows.



\## Build environment, packaging, and agent skills



\- Do NOT hard-code Qt/tool install paths (e.g. `$HOME/Qt/<version>/<kit>`, `C:\\Qt\\<version>\\...`) in commands, docs, or scripts, and do not hard-code a Qt version where the repo minimum (parsed from `CMakeLists.txt`: Qt 6.x+, CMake 3.21+) suffices.

\- Preferred Qt location, once per machine: `python tools/find\_env.py --write-cmake` (`python3` on Linux/macOS). It probes `$QT\_DIR`/`$Qt6\_DIR`/`$CMAKE\_PREFIX\_PATH`/`qmake` on PATH, then well-known roots globbed version-agnostically, validates each kit, and writes `build/dev-env.cmake` listing every suitable kit best-first with only the selected block uncommented. The top-level `CMakeLists.txt` includes that file (top-level builds only) before `find\_package(Qt6)`, so afterwards plain `cmake --preset debug` works with no env. Re-pick a kit by moving the `#` comments in that file and reconfiguring; regenerate it after installing/removing Qt; never commit it (`build/` is gitignored); deleting it opts out. One-off probing without a file: `python tools/find\_env.py --check|--json|--verbose|--shell|--qt-dir`; an explicitly set `QT\_DIR` still has highest precedence. Note: `cmake -C build/dev-env.cmake --preset ...` does NOT work here (the preset's `CMAKE\_PREFIX\_PATH=$env{QT\_DIR}` overrides a `-C` file) — do not suggest it. Unit tests: `python tests/test\_find\_env.py`.

\- Linux/macOS packaging scripts (`Installer/Linux/linuxdeploy.sh`, `Installer/MacOS/macdeploy.sh`) and Windows `tools/windows/devcmd.bat` already call the locator, falling back to env/PATH/well-known probes; keep that pattern and demote any literal path to a last resort.

\- Before platform build/packaging work, load the matching project skill from `.opencode/skills/` by ID (index: `docs/skills.md`): build — `build-environment-windows`, `build-environment-linux`, `build-environment-macos`; packaging — `packaging-windows`, `packaging-linux`, `packaging-macos`. Treat the scripts, `CMakeLists.txt`/`CMakePresets.json`, and `docs/packaging.md` + `docs/packagingGeneral.md` as the source of truth; if a skill and the repo disagree, fix the skill in the same change.

\- GitHub Actions: `.github/workflows/ci.yml` builds and runs `ctest` on pushes only (pull requests do not trigger CI); `.github/workflows/release.yml` builds all three platform installers for pushed `v*` tags and attaches them to the GitHub Release. CI artifacts are kept only 1 day. A commit whose message contains `[skip ci]` / `[ci skip]` suppresses every push-triggered workflow, including the tag-triggered release, so never tag such a commit; use `[skip ci]` for docs/skill-only commits.



\## Architecture



Use Qt Widgets (`QMainWindow`-based), not QML. Separate concerns into distinct, testable classes (do not accumulate I/O, selection, or export logic in `MainWindow`):



\- \*\*UI (`src/ui/`)\*\*

&#x20; - `MainWindow` — menus, toolbars, address/path bar (Open Folder, Back/Forward/Up, Refresh), splitters, status bar, drag-and-drop handling, unsaved-change prompts, theme switching, and wiring signals/slots between panes and core services.

&#x20; - `FolderTreePane` — left-most directory tree view with tri-state checkboxes on folders and quick navigation.

&#x20; - `FileListPane` — Explorer-style detail list for the active folder (Name, Date modified, Type, Size) with checkboxes synced to the shared selection state. Binary files remain visible for navigation but clearly indicate they are non-editable / excluded from text export.

&#x20; - `SelectionSummaryPane` (dockable/collapsible or tabbed panel) — shows the flat list of selected relative paths, quick remove/clear actions, save/load selection list actions, and live totals (file count, total size, total line count).

&#x20; - `TextEditorPane` — editable monospace `QPlainTextEdit`-based editor (with line-number gutter, zoom controls, optional lightweight syntax highlighting) for text files, plus a clean read-only non-preview placeholder when a binary or unreadable file is clicked.

\- \*\*Core / Services (`src/core/`)\*\*

&#x20; - `TextFileIO` — content-based binary detection, encoding/BOM detection, line-ending detection (`CRLF` / `LF` / `CR` / mixed), and lossless load/save using Qt 6 `QStringDecoder`/`QStringEncoder` (never rely on removed `QTextCodec`).

&#x20; - `FileSelectionModel` — single source of truth for checked files across tree and detail views. Manages canonical paths relative to the opened root, tri-state (`Qt::Unchecked`, `Qt::PartiallyChecked`, `Qt::Checked`) folder computation, recursive folder check/uncheck of eligible text files only, live stats aggregation (count, bytes, lines), JSON save/load of selection lists, and auto-persistence of checked files per root folder.

&#x20; - `CodeTreeExporter` — deterministically orders selected text files in sorted tree/alphabetical path order, builds the `codetree.txt` bundle (ASCII/Unicode tree header + grouped file sections), supports both writing to file and copying to clipboard, and reports skipped/unreadable files.

&#x20; - `FileWatchService` — wraps `QFileSystemWatcher` with debouncing to auto-refresh directory views and detect external changes to the currently edited file.

&#x20; - `ThemeManager` — applies `System`, `Light`, or `Dark` themes cleanly using palette-aware colors (never hard-code light-only or dark-only text/background colors).



\## Functional Requirements \& Edge Cases



\### Navigation \& Tri-State Selection

\- Use a 3-pane `QSplitter` layout: left folder tree | middle file detail list | right text editor (with resizable/collapsible panes and saved splitter state).

\- Support `Open Folder`, recent folders, editable path bar, Back/Forward/Up navigation, and \*\*drag-and-drop\*\* (dropping a folder opens it as root; dropping a file opens/selects it).

\- Checking a folder recursively selects all eligible \*\*text\*\* files beneath it; unchecking removes them.

\- \*\*Lazy-loading caveat:\*\* Do not compute recursive folder selection purely from expanded `QFileSystemModel` UI indices. Resolve descendant files directly via filesystem traversal (cancelable / async with progress feedback for very large directories so the UI never freezes).

\- Folders display accurate tri-state check status based on eligible text descendants (`Checked` = all, `PartiallyChecked` = some, `Unchecked` = none).

\- Persist window geometry, splitter sizes, last root folder, recent folders, editor zoom/font, theme preference, and per-root checked file selections via `QSettings` (or app data JSON for larger selection manifests).

\- Support explicit \*\*Save Selection\*\* / \*\*Load Selection\*\* actions.



\### Binary Detection \& Text Editing

\- \*\*Any text file\*\* may be previewed, edited, and included in export — do not rely on a hard-coded extension allowlist alone.

\- Detect binary files by inspecting file contents (e.g., NUL bytes and control-character heuristics / invalid UTF-8 check on an initial chunk), with binary extensions only as a fast hint. Do not preview, edit, or export binary files; display a non-editable info placeholder (name, type, size, "Binary file — preview/editing disabled").

\- Guard very large text files against freezing the UI (e.g., configurable size warning or read-only/skip threshold before loading into `QPlainTextEdit` or summing full line counts).

\- \*\*Preserve encoding, BOM, and line endings on save:\*\* record detected encoding (UTF-8, UTF-8 BOM, UTF-16 LE/BE BOM, Latin-1/Windows-1252 fallback) and line-ending style (`CRLF`, `LF`, `CR`) per loaded document. Convert internally for `QPlainTextEdit` if needed, then write back using the original encoding, BOM, and line endings unless the user explicitly changes them.

\- Track modified (dirty) state clearly and prompt Save / Discard / Cancel before switching files, changing root folder, or closing.

\- External edits detected by `QFileSystemWatcher`: reload silently if clean; prompt the user before replacing unsaved edits if dirty.

\- \*\*Status bar\*\* displays: cursor position (`Ln X, Col Y`), total line count, encoding (+ BOM), line endings (`CRLF`/`LF`/`CR`), file size, zoom percentage, and active selection summary (`N files | size | lines`).



\### `codetree.txt` Export Format

Match the following deterministic structure (default save filename: `codetree.txt`, also available via \*\*Copy to Clipboard\*\*):



1\. \*\*Tree header\*\* showing selected folders/files relative to the root, using `📁` for directories, `📄` for files, and consistent box-drawing connectors (`├──`, `└──`, `│`):

&#x20;  ```text

&#x20;  📁 src

&#x20;  ├── 📁 api

&#x20;  │   ├── 📄 api\\ConversationModel.cpp

&#x20;  │   └── 📄 api\\ConversationModel.h

&#x20;  ├── 📄 main.cpp

&#x20;  └── 📁 ui

&#x20;      ├── 📄 ui\\MainWindow.cpp

&#x20;      └── 📄 ui\\MainWindow.h

&#x20;  ```

&#x20;  \*(Ensure consistent indentation across levels; keep path separator formatting consistent between the tree and `// File:` headers.)\*

2\. \*\*File sections\*\* ordered deterministically (sorted tree/alphabetical path order), optionally preceded by `// Directory: <relDir>` when entering a new directory, and formatted as:

&#x20;  ```markdown

&#x20;  // File: src\\api\\ConversationModel.cpp



&#x20;  ```cpp

&#x20;  <file contents>

&#x20;  ```

&#x20;  ```

&#x20;  - Map file extensions to Markdown fence language tags (e.g. `cpp`, `h`, `cmake`, `json`, `ini`, `py`, `xml`, `md`, `txt`, etc.; empty tag if unknown).

&#x20;  - If a file's contents already contain a triple-backtick sequence (```` ``` ````), dynamically use a longer fence (e.g. ````` ```` `````) so the exported Markdown remains valid.

3\. Show live and pre-export totals: \*\*selected file count, total byte size, and total line count\*\* (and notify the user if any previously checked files were missing, unreadable, or binary and skipped).



\### Theme \& Cross-Platform Standards

\- Follow the OS light/dark theme by default and provide an explicit `System` / `Light` / `Dark` theme toggle persisted in `QSettings`.

\- Ensure custom delegates, gutters, syntax highlighting colors, and placeholders remain legible in both light and dark modes.

\- Use `QDir`, `QFileInfo`, and `QDir::cleanPath` for cross-platform path operations; handle Windows/macOS/Linux case-sensitivity and separators cleanly.

\- Use standard C++ (17/20), Qt parent-child ownership or smart pointers, and avoid compiler- or OS-specific APIs without `#ifdef` guards.



\## Testing



\- Use \*\*Qt Test\*\* integrated with \*\*CTest\*\* (`find\_package(Qt6 COMPONENTS Test)`) so tests build and run directly with the existing CMake presets and zero extra dependencies.

\- Keep existing locator tests working: `python tests/test\_find\_env.py`.

\- Prioritize headless unit tests for core classes:

&#x20; - `TextFileIO`: binary detection, UTF-8/BOM/UTF-16/Latin-1 round-trips, `CRLF`/`LF`/`CR` preservation.

&#x20; - `FileSelectionModel`: recursive folder check/uncheck (skipping binaries), tri-state propagation, save/load manifest serialization, path normalization.

&#x20; - `CodeTreeExporter`: deterministic alphabetical/tree ordering, consistent tree header rendering, language-tag mapping, backtick-fence collision escaping, and accurate file/byte/line totals.

