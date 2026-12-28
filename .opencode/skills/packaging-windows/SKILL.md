---
name: Packaging - Windows
description: Stage and verify the Windows offline installer for CodeReviewBrowser with windeployqt + Qt Installer Framework (binarycreator), including the MSVC CRT, folder/project file associations, silent install, and upgrade-overwrite behaviour. Use when packaging, installing, upgrading, or debugging the Windows -windows-offline.exe installer.
---

# Packaging - Windows

Offline installer built with Qt Installer Framework 4.x (scripts
prefer 4.11) + `windeployqt`. Two steps, always in order, from the
repo root: **deploy** (stage a self-contained tree) then
**make-installer** (wrap it). Sources: `README.md` ("Packaging &
Installation > Windows"), `docs/packaging.md`,
`docs/packagingGeneral.md`, `Installer/README.md`,
`Installer/Windows/windeploy.bat`, `Installer/Windows/make-installer.bat`,
`Installer/Windows/config/*`, `Installer/Windows/packages/com.mjselan.codereviewbrowser/meta/*`,
`tools/windows/devcmd.bat`. Build environment first: skill
`build-environment-windows`.

## Commands

```bat
tools\windows\devcmd.bat Installer\Windows\windeploy.bat
tools\windows\devcmd.bat Installer\Windows\make-installer.bat
```

Output: `Installer\Windows\CodeReviewBrowser-<version>-windows-offline.exe`,
where `<version>` is `$CODEREVIEWBROWSER_VERSION` if set, else parsed
from `CMakeLists.txt` `project(VERSION ...)` (currently 0.1.0).

CI note: when run under GitHub Actions (`VSCMD_VER` set by
`ilammy/msvc-dev-cmd`) `windeploy.bat` calls `cmake` directly
instead of re-entering `devcmd.bat`. In `cmd` steps, scripts must be
invoked with `call` (`call Installer\Windows\windeploy.bat`) or
control never returns to the second script.

## Cross-platform rules that apply here too

- **One version source.** `CMakeLists.txt` `project(VERSION)` is the
  only manual edit. `make-installer.bat` runs
  `cmake -P Installer/sync-versions.cmake`, which rewrites
  `<Version>` in all six `config.xml`/`package.xml` files (3
  platforms) and re-stamps `<ReleaseDate>` (UTC today) only when the
  version actually changed - unconditional stamping would break
  CI's idempotence check (`git diff --exit-code -- Installer`).
  Commit the synced `Installer/` changes with the version bump.
- **Shared wizard files.** `config/style.qss` (dark-theme-readable
  wizard colours) and `config/controlscript.qs` (overwrite prompt,
  below) are identical copies per platform; canonical source is
  `Installer/Windows/config/`. If you edit one copy, edit all three
  and keep the sync note. Wired via `<StyleSheet>`/`<ControlScript>`
  in `config/config.xml`.
- **Component id** is `com.mjselan.codereviewbrowser` on every
  platform; the app's license text (under `meta/`) is presented in the
  wizard for acceptance.
- **Tag-driven release.** Pushing `v*` (e.g. `git tag v0.1.0`)
  builds all three installers via `.github/workflows/release.yml`
  (Windows job: `ilammy/msvc-dev-cmd`, Qt 6.10.3 - see the
  aqtinstall pin note in `build-environment-windows` - IFW via
  `aqt install-tool windows desktop tools_ifw`).
  Release procedure: bump VERSION -> commit (including synced
  Installer metadata) -> tag & push. Deleting a
  GitHub Release does not delete its tag; to rebuild assets, delete
  and re-push the tag or cut a new version. A tagged commit whose
  message contains `[skip ci]`/`[ci skip]` suppresses the
  tag-triggered workflow too, so tag a commit without it.

## Step 1 - `windeploy.bat` (stage)

Stages into `Installer\Windows\packages\com.mjselan.codereviewbrowser\data`
(gitignored, wiped at the start of every run):

1. Configure + build the `release` preset
   (`CODEREVIEWBROWSER_SKIP_BUILD=1` reuses `build\release`).
2. Copy `codereviewbrowser.exe`; run `windeployqt6`/`windeployqt` from
   `%QT_DIR%\bin` with `--no-translations` (UI is English-only),
   `--no-system-d3d-compiler`, `--no-opengl-sw`. It stages
   `Qt6*.dll` + platform/style/imageformat plugins + `dxil.dll`/
   `dxcompiler.dll`. Any `vc_redist.x64.exe` it drops is deleted -
   the explicit CRT below supersedes it.
3. Copy MSVC CRT DLLs (`vcruntime140.dll`, `vcruntime140_1.dll`,
   `msvcp140.dll`) from the newest `Microsoft.VC145.CRT`/`VC143.CRT`
   under the VS redist root. Discovery order: `VC_REDIST_ROOT`
   override -> `%VCToolsRedistDir%` -> `vswhere` -> well-known VS
   18/2022/BuildTools paths; version dirs compared numerically
   (14.44 beats 14.9). No `vc_redist` bootstrapper is shipped.

Layout must stay: exe + DLLs at `data\` root and plugins in their Qt
subfolders. Failures that would produce a broken package abort the
script.

## Step 2 - `make-installer.bat` (wrap)

- Runs the version sync (above; skipped with a warning if `cmake`
  is not on `PATH`).
- Verifies the staged `codereviewbrowser.exe` exists - if not, you
  skipped step 1.
- Finds `binarycreator.exe`: `IFW_BIN` override (file **or** its
  `bin` directory) -> sibling `Tools\QtInstallerFramework` of the
  Qt kit (preferring 4.11, else numerically newest) ->
  `C:\Qt\Tools\QtInstallerFramework` -> `PATH`. Default if unset:
  `C:\Qt\Tools\QtInstallerFramework\4.11\bin`.
- Runs `binarycreator --config config\config.xml --packages packages
  --offline-only <output>` and verifies the output exists.

`config/config.xml`: `TargetDir=@ApplicationsDir@/CodeReviewBrowser`
(default `C:\Program Files\CodeReviewBrowser`), `StartMenuDir`,
`AllowNonAsciiCharacters`/`AllowSpaceInPath=true`.

Environment overrides: `IFW_BIN`, `QT_DIR`, `CODEREVIEWBROWSER_VERSION`,
plus `windeploy.bat`'s `QT_DIR`, `VC_REDIST_ROOT`,
`CODEREVIEWBROWSER_SKIP_BUILD`.

## What the installer does at install time

`meta/installscript.qs` (`systemInfo.productType === "windows"`):

- Start Menu shortcuts: app and `maintenancetool.exe`
  ("Uninstall Code Review Browser"), icons from the exe. IFW operations
  are transactional, so uninstall removes them.
- File associations: CodeReviewBrowser opens folders/projects and
  plain-text files, not Markdown document formats.
  `meta/installscript.qs` registers `.txt` (`text/plain`) via
  `RegisterFileType` under the shared
  `com.mjselan.codereviewbrowser.txt` ProgId with icon = exe,0; there
  are no `.md`/`.markdown` claims. Reversed automatically on
  uninstall/purge. (Appears in "Open With"; folder/project entry points
  use Open Folder and drag-and-drop rather than shell file types.)

Overwrite/upgrade (`config/controlscript.qs`, shared by all
platforms): on the target-directory page it detects an existing
install by `maintenancetool.exe` in the target dir, prompts, and on
Yes runs the old tool's `purge -c` then installs; on No it re-arms
IFW's directory-in-use protection. Testing "install twice into the
same directory" is the highest-value manual check.

## Install / uninstall / silent

```bat
:: GUI wizard (default target C:\Program Files\CodeReviewBrowser)
Installer\Windows\CodeReviewBrowser-<version>-windows-offline.exe

:: Silent / unattended
Installer\Windows\CodeReviewBrowser-<version>-windows-offline.exe install --default-answer --confirm-command TargetDir=C:/path/to/install

:: Uninstall: Start Menu entry, install dir, or Settings > Installed Apps
maintenancetool.exe
```

## Verify before tagging

1. Install on a clean machine/VM (no Qt installed) - must launch
   with no environment variables set.
2. Open a project folder (and, if registered, a text file or selection
   manifest) cold start and while already running.
3. Install a second time over the first (same target dir) - purge
   path, no stale files/registry keys.
4. Uninstall - shortcuts, associations, and files all gone.

## Not covered in the repo / known gaps

- **No Authenticode signing** (no cert, timestamping, or CI signing
  step), no MSIX/Store packaging, no checksums file for release
  assets, no auto-update feed - `--offline-only` by design.
- No post-deploy smoke launch in `windeploy.bat` (unlike Linux's
  offscreen `timeout` test and macOS's `otool`/`codesign` checks);
  a broken staged tree is only caught by trying it.
- README/packaging docs do not document per-user vs per-machine
  install choice, downgrade behaviour, or enterprise deployment
  beyond the one silent-install line above.
- Third-party license notices for bundled Qt/ICU are not generated
  into the installer (only the app's own license text is presented).
