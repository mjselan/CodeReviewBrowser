# Packaging details

This page holds the implementation details behind the installer flows
summarized in the [README](../README.md). Build the installers with the
commands there; come here to understand (or debug) what gets staged.
For the reusable, cross-platform rules behind these scripts (versioning,
tag-driven releases, payload staging, upgrade behavior), see
[packagingGeneral.md](packagingGeneral.md).

All three platforms use **Qt Installer Framework 4.11** with the same
component id (`com.mjselan.codereviewbrowser`) and separate `packages/.../data`
payload directories, so staging one platform never overwrites another's.
Each installer presents the app's GPL-3.0 license text (from the package
`meta/` directory) for acceptance during setup.

## Installer wizard styling and overwrite protection

All three Qt Installer Framework wizards share two `config/` files (kept
as identical copies per platform, canonical source
`Installer/Windows/config/`):

- `style.qss` — explicit widget colors so wizard text stays readable under
  OS dark themes (fixes white-on-white labels and buttons).
- `controlscript.qs` — on the target-directory page, detects an existing
  installation via its `maintenancetool` (`maintenancetool.exe` on Windows,
  `maintenancetool.app/...` on macOS, `maintenancetool` on Linux) and asks
  before overwriting; answering Yes purges the old install (`purge -c`),
  answering No re-arms the directory-in-use protection. The script already
  branches on `systemInfo.productType`, so the same file runs everywhere.

Wired per platform via `<StyleSheet>` / `<ControlScript>` in that
platform's `config/config.xml`. The native macOS DMG has no IFW wizard, so
it is unaffected (only `--ifw` builds use these files).

## Windows: what `windeploy.bat` stages

Into `Installer\Windows\packages\com.mjselan.codereviewbrowser\data` (gitignored):

| Content | Source |
|---|---|
| `codereviewbrowser.exe` + `Qt6*.dll`, platform/style/imageformat plugins | Release build + `windeployqt6` |
| MSVC CRT DLLs | VS redist under the Visual Studio install |

The installed app needs no environment variables. No `vc_redist` bootstrapper is needed — the CRT DLLs (`vcruntime140.dll`, `vcruntime140_1.dll`, `msvcp140.dll`) are bundled next to the exe.

The package `installscript.qs` registers plain-text files (`RegisterFileType`
under the shared `com.mjselan.codereviewbrowser.txt` ProgId), so double-click
and "Open With" launch the app; it makes no `.md`/Markdown document claims.
The operation reverses automatically on uninstall and on controller-script purge.

### Windows CI and releases

Every push builds the Windows installer on GitHub Actions (pull requests do
not trigger CI; `build-test-windows` in `.github/workflows/ci.yml`: MSVC via
`ilammy/msvc-dev-cmd`, Qt via `install-qt-action`,
Installer Framework via `aqtinstall`). Windows pins Qt **6.10.3** while Linux
and macOS use 6.11.1: Qt 6.11+ ships the Windows repo in a per-arch split
layout (`qt6_6111/qt6_6111_msvc2022_64`, no flat `Updates.xml`) which
aqtinstall ≤ 3.3.0 cannot read, so the 6.11 install fails outright
([upstream issue](https://github.com/miurahr/aqtinstall/issues/1007)).
Revisit a uniform Qt once that is fixed; the app itself only requires Qt 6.5+. The scripts detect that environment automatically:
`windeploy.bat` calls `cmake` directly when `VSCMD_VER` is set, honors
`QT_DIR` / `VC_REDIST_ROOT` overrides, and discovers the Visual Studio
redist, `windeployqt`, and `binarycreator` instead of assuming fixed
`C:\Qt` paths. The resulting `CodeReviewBrowser-<version>-windows-offline.exe` is kept
as a CI artifact for 1 day; the permanent copy is the asset on the GitHub
Release.

Pushing a version tag builds all three platform installers and attaches them
to the matching release automatically (`.github/workflows/release.yml`).
The full release procedure is: bump `VERSION` in `CMakeLists.txt`, add a
`CHANGELOG.md` entry, commit, then tag and push:

```bash
git tag v0.1.0 && git push origin v0.1.0
```

The installer filename carries the tag version (`CODEREVIEWBROWSER_VERSION`,
falling back to `CMakeLists.txt` when unset). The IFW `config.xml` /
`package.xml` `<Version>` and `<ReleaseDate>` tags are synced from
`CMakeLists.txt` automatically by each `make-installer` script
(`Installer/sync-versions.cmake`), so the version bump never touches the
`Installer/` tree by hand.

Note: a tagged commit whose message contains `[skip ci]` / `[ci skip]`
suppresses the tag-triggered release workflow too, so tag a commit without it.

Deleting a GitHub Release does not delete its tag. To rebuild the assets
for a deleted release, delete and re-push the tag (this re-runs the whole
release workflow) or cut a new version:

```bash
git push --delete origin v0.1.0 && git push origin v0.1.0
```

Note a re-pushed tag rebuilds the code as tagged; commits made since the
tag need a new version tag to ship. To re-attach or replace a Windows
asset manually:

```powershell
gh release upload v0.1.0 `
  Installer/Windows/CodeReviewBrowser-0.1.0-windows-offline.exe --clobber
```

## macOS: `macdeploy.sh` steps and formats

`macdeploy.sh` performs these steps:

1. Configures and builds the `release` CMake preset.
2. Stages the `CodeReviewBrowser.app` bundle in
   `Installer/MacOS/packages/com.mjselan.codereviewbrowser/data/`.
3. Registers folder/project roots (`public.folder`, Viewer role) and
   plain-text files (`public.plain-text`, Editor role) in the staged
   `Info.plist` at Alternate handler rank, so Finder double-click and
   "Open With" reach the app via `QEvent::FileOpen` without claiming the
   default handler. No exported Markdown UTIs or `.md`/`.markdown`/`.mdown`
   document types are declared.
4. Runs `macdeployqt6` to copy the Qt frameworks, plugins, and platform
   dependencies into the bundle. The resulting app is self-contained and
   does not require a Qt installation on the target Mac.

`make-installer.sh` has two supported formats:

* **Native drag-and-drop DMG (default)** — use `--dmg` or
  `INSTALLER_FORMAT=dmg`. It uses macOS's built-in `hdiutil` and `ditto`
  tools, with no Qt Installer Framework requirement, and produces
  `Installer/MacOS/CodeReviewBrowser-<version>-macos.dmg`. The disk image contains the
  app and an `/Applications` symlink.
* **Qt Installer Framework DMG (optional)** — use `--ifw` or
  `INSTALLER_FORMAT=ifw`. It requires Qt Installer Framework 4.x
  (`binarycreator`); the output is
  `Installer/MacOS/CodeReviewBrowser-<version>-macos-offline.dmg`. Set `IFW_BIN` if
  `binarycreator` is not on `PATH` (the script prefers IFW 4.11; override
  with `IFW_VERSION`), and set `IFW_SIGN_IDENTITY` to sign the generated
  installer application with a Developer ID identity. Without that variable
  the IFW wrapper is unsigned; the native DMG is the convenient local-test
  path. This is an IFW wizard wrapped in a DMG, not an Apple `.pkg`; the app
  is installed under the target directory
  (`/Applications/CodeReviewBrowser` by
  default).

Both formats contain the same deployed app bundle. Windows and macOS use
separate IFW package data directories, so their staging jobs do not overwrite
one another. The default `release` build follows the host architecture. For
a DMG that runs natively on both Intel and Apple Silicon Macs, use the
`macos-universal` preset:

```bash
CODEREVIEWBROWSER_PRESET=macos-universal \
QT_DIR=/path/to/Qt/6.11.1/macos ./Installer/MacOS/macdeploy.sh
./Installer/MacOS/make-installer.sh
```

Both scripts are invoked as `./Installer/MacOS/*.sh` locally and by the
release workflow, so they must stay executable (git mode `100755`). A
`Permission denied` error means the mode was lost; restore it with
`chmod +x Installer/MacOS/*.sh` and commit the mode change.

That preset builds `arm64;x86_64` with a macOS 13.0 deployment target. The
Qt 6.11 kit used for the release must itself contain both architectures. A
release built only for x86_64 requires Rosetta 2 on Apple Silicon; Apple
Metal is a graphics API supplied by macOS/Qt and does not require a separate
runtime installation. Set `CMAKE_OSX_DEPLOYMENT_TARGET` to the oldest macOS
release you intend to support when using another preset. Ad-hoc signing is
sufficient for local testing; public distribution needs a Developer ID
signature and notarization (`CODESIGN_IDENTITY` is passed through to
`macdeployqt6` when set).

### Publishing the DMG to an existing GitHub release

Pushing a `v*` tag attaches the DMG (plus the Windows and Linux installers)
to the matching release automatically via `.github/workflows/release.yml`.
GitHub CLI is only needed by the release maintainer when (re-)attaching the
generated DMG manually:

```bash
brew install gh
gh auth login
gh release upload v0.1.0 \
  Installer/MacOS/CodeReviewBrowser-0.1.0-macos.dmg --clobber
```

The universal build avoids requiring Rosetta 2 on Apple Silicon. Its Qt
runtime is bundled by `macdeployqt6`; users only need a compatible macOS
version (macOS 13.0 or newer for this preset). The macOS CI job keeps its
Actions artifact for 1 day, which is useful for recent-run debugging but
is not permanent storage. GitHub Actions artifacts cannot be retained
forever; the GitHub Release asset is the permanent distribution copy.

## Linux: what `linuxdeploy.sh` stages

Into `Installer/Linux/packages/com.mjselan.codereviewbrowser/data` (gitignored):

| Content | Source |
|---|---|
| `codereviewbrowser` (launcher wrapper: system-lib preflight + exec), `codereviewbrowser.bin` (real binary), `lib/libQt6*.so*` (Core/Gui/Widgets/DBus + XcbQpa/WaylandClient/WlShellIntegration/OpenGL/Network/Svg plugin support libs), `lib/libicu*` | Release build + `ldd` collection over the binary *and* every staged plugin |
| `plugins/platforms` (`qxcb`, `qwayland`, `qminimal`, `qoffscreen`), `platformthemes`, `xcbglintegrations`, wayland integrations, `imageformats`, `iconengines`, `styles`, `networkinformation`, `tls`, `generic`, `platforminputcontexts` | `$QT_DIR/plugins` (kiosk backends and `.debug` files skipped) |
| `qt.conf` (`Prefix=.`, `Libraries=lib`, `Plugins=plugins`) + `RPATH=$ORIGIN/lib` via `patchelf` | Generated |
| `codereviewbrowser.png`, `codereviewbrowser.desktop` (reference copy) | `Installer/Linux/` |

System libraries (`/lib`, `/usr/lib`: xcb, fontconfig, Mesa/GL, `libssl3`)
are intentionally *not* bundled — Ubuntu 24.04 provides them (see the `apt`
line in the README).

File association comes from the package `installscript.qs`, which writes a
`~/.local/share/applications/codereviewbrowser.desktop` entry declaring
`MimeType=inode/directory;text/plain;` with `%F` file arguments —
double-click and "Open With" in GNOME/KDE reach the app, and uninstall
removes the entry transactionally with the files.

## Linux troubleshooting

`qt.qpa.plugin: Could not load the Qt platform plugin "xcb" ... From 6.5.0,
xcb-cursor0 or libxcb-cursor0 is needed` (or the same for `"wayland"`) means
a target machine is missing the system libraries the bundled platform
plugins need. They are intentionally not bundled — install the `apt` line
from the README on the target machine. The `codereviewbrowser` launcher
wrapper detects this first and prints the exact fix instead of Qt's message.
To confirm on any machine:

```bash
ldd ~/CodeReviewBrowser/plugins/platforms/libqxcb.so | grep "not found"
ldd ~/CodeReviewBrowser/codereviewbrowser.bin | grep "not found"
```

(empty output = all good).

## Linux compatibility notes (Ubuntu 24.04 onwards)

- Supported arch is **x86_64**. Wayland and X11 sessions are both covered
  via the bundled `qxcb`/`qwayland` platform plugins.
- **Build on the oldest Ubuntu you ship to.** A binary needing glibc symbols
  newer than 24.04's glibc 2.39 will not start on 24.04 (the kernel version
  does not matter for this).
  `linuxdeploy.sh` measures the staged tree's max `GLIBC_*` requirement
  with `objdump` and reports whether it fits the 2.39 baseline, so a future
  toolchain or Qt upgrade that breaks 24.04 compatibility fails visibly
  instead of silently.
- Qt 6.11's online-installer libraries target 22.04+ and run on 24.04+;
  no `LD_LIBRARY_PATH` wrapper is needed thanks to `RPATH` + `qt.conf`.
- Set `CODEREVIEWBROWSER_PRESET` to build a different CMake preset and
  `CODEREVIEWBROWSER_VERSION` to override the version in the `.run` filename;
  set `IFW_BIN` (or `QT_DIR`) if `binarycreator` is not found automatically.
