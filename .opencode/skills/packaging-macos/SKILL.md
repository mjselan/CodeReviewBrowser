---
name: Packaging - macOS
description: Stage and verify the macOS installer for CodeReviewBrowser - macdeployqt bundle deployment, Info.plist folder/project file-type registration, and both the native drag-and-drop DMG (default) and the optional Qt Installer Framework DMG. Use when packaging, debugging, signing, or releasing the macOS .dmg, or building the universal Intel+Apple Silicon image.
---

# Packaging - macOS

Two steps, always in order, from the repo root: **deploy** the
`.app` bundle, then **make-installer** wraps it. Two installer
formats exist: native DMG (default, no IFW needed) and IFW DMG
(optional wizard). Sources: `README.md` ("Packaging & Installation
> macOS"), `docs/packaging.md` ("macOS" section),
`docs/packagingGeneral.md`, `Installer/MacOS/macdeploy.sh`,
`Installer/MacOS/make-installer.sh`,
`Installer/MacOS/config/*`, `Installer/MacOS/packages/.../meta/*`.
Build environment first: skill `build-environment-macos`.

Outputs: native DMG `CodeReviewBrowser-<version>-macos.dmg`, IFW DMG
`CodeReviewBrowser-<version>-macos-offline.dmg`.

## Commands

```bash
./Installer/MacOS/macdeploy.sh       # build release preset + stage .app + macdeployqt
./Installer/MacOS/make-installer.sh  # native DMG (default)
# or: INSTALLER_FORMAT=ifw ./Installer/MacOS/make-installer.sh
# or: ./Installer/MacOS/make-installer.sh --ifw / --dmg / --format=auto
```

Universal (Intel + Apple Silicon):

```bash
CODEREVIEWBROWSER_PRESET=macos-universal QT_DIR=/path/to/Qt/6.11.1/macos ./Installer/MacOS/macdeploy.sh
./Installer/MacOS/make-installer.sh
```

This is the CI/release configuration (`macos-15` runner — `macos-14`
was retired 2026-11-02 — Qt 6.11.1
`clang_64`, artifact kept 1 day; the GitHub Release asset is the
permanent copy).

## Cross-platform rules that apply here too

- **One version source.** `CMakeLists.txt` `project(VERSION)`
  (currently 0.1.0) is the only manual edit. Every
  `make-installer.sh` runs `cmake -P Installer/sync-versions.cmake`
  first (fails hard if the sync fails; skipped with a warning only
  if `cmake` is absent), rewriting `<Version>` in all six
  `config.xml`/`package.xml` files and `<ReleaseDate>` only when
  the version changed. CI fails on
  `git diff --exit-code -- Installer` drift - commit the synced
  metadata with the bump.
- **Shared wizard files** (IFW format only): `config/style.qss` and
  `config/controlscript.qs` are identical per-platform copies,
  canonical source `Installer/Windows/config/`; edit all three
  together. The native DMG has no wizard and is unaffected.
- **Tag-driven release:** push `v*` -> `.github/workflows/release.yml`
  attaches the DMG to the matching GitHub Release. Bump + commit +
  tag. Re-push a deleted tag to rebuild assets; commits
  after the tag are not included in a re-push. A tagged commit whose
  message contains `[skip ci]`/`[ci skip]` suppresses the tag-triggered
  workflow too, so tag a commit without it.
- **Scripts must stay executable.** `Installer/MacOS/macdeploy.sh` and
  `make-installer.sh` are run as `./Installer/MacOS/*.sh` locally and by
  the tag-driven release workflow, so they must be committed with mode
  `100755`. A `Permission denied` error means the mode was lost; restore it
  with `chmod +x Installer/MacOS/*.sh` and commit the mode change.
- **Bundle the runtime, not the OS:** the staged `.app` must run on
  a Mac with no Qt installed. Never ship a build-tree app whose
  `otool -L` still references build-machine/Homebrew paths - the
  make-installer pre-checks below enforce this.

## Step 1 - `macdeploy.sh` (stage)

`set -Eeuo pipefail`; refuses to run off macOS. Tool discovery:
Qt - `$QT_DIR` -> `qmake6`/`qmake -query QT_INSTALL_PREFIX` ->
`tools/find_env.py` (version-agnostic probe of well-known roots/
Homebrew, validated against the `CMakeLists.txt` minimum - see
the `build-environment-macos` skill) -> `brew --prefix qt`;
CMake - `PATH` -> Qt bundled
`Tools/CMake/CMake.app/.../cmake`; Ninja - `PATH` -> Qt bundled
`Tools/Ninja`; `macdeployqt6` - `$MACDEPLOYQT` -> `$QT_DIR/bin` ->
`PATH`. Overrides: `QT_DIR`, `MACDEPLOYQT`,
`CODEREVIEWBROWSER_PRESET` (default `release`), `CODESIGN_IDENTITY`.

1. Build `$CODEREVIEWBROWSER_PRESET` (target `codereviewbrowser`).
2. Wipe and recreate
   `Installer/MacOS/packages/com.mjselan.codereviewbrowser/data/`
   (gitignored; per-platform dir, never clobbers Win/Linux staging).
3. `ditto` the built `CodeReviewBrowser.app` into the data dir.
4. Register CodeReviewBrowser's file types in the staged `Info.plist`
   with `/usr/libexec/PlistBuddy`, *before* `macdeployqt` so an
   optional `-codesign` signs the final plist:
   - `CFBundleDocumentTypes` for folder/project roots
     (`LSItemContentTypes` = `public.folder`, role `Viewer`) and,
     if the app accepts them via `QEvent::FileOpen`, plain-text files
     (`public.plain-text`, role `Editor`) and the selection-manifest
     type/extension; handler rank `Alternate` (shows in "Open With"
     without stealing the default). No exported Markdown UTIs or
     `.md`/`.markdown`/`.mdown` document types.
   Finder double-click/"Open With" then reaches the app via
   `QEvent::FileOpen` (see `src/main.cpp`) - including warm starts
   where the event can arrive before the main window exists.
5. `macdeployqt6 <app> -always-overwrite`, plus
   `-codesign=$CODESIGN_IDENTITY` when `CODESIGN_IDENTITY` is set.
   Copies Qt frameworks/plugins into `Contents/Frameworks`.
6. Post-checks: executable still present, `QtCore.framework`
   bundled. A partial deployment fails here, not inside the DMG.

## Step 2 - `make-installer.sh` (wrap)

Pre-checks for **both** formats (each aborts packaging):

- `otool -L` on the app executable: dependency lines must not
  contain `$REPO_ROOT`, `/Users/`, `/opt/`, or `/usr/local/`
  (universal-binary slice headers are filtered out first).
- `plutil -lint Contents/Info.plist`.
- `codesign --verify --deep --strict` on the staged app - an
  unsigned/broken bundle dies here ("rerun macdeploy.sh"). Ad-hoc
  signing produced by `macdeployqt` is enough for local testing.

Formats (`INSTALLER_FORMAT=dmg|ifw|auto`, `--dmg`/`--ifw` flags;
`auto` picks IFW if `binarycreator` is found, else native):

- **Native DMG (default):** `ditto` app + `/Applications` symlink
  into a temp stage, `hdiutil create -volname "CodeReviewBrowser"
  -format UDZO`, then `hdiutil verify`. Output
  `Installer/MacOS/CodeReviewBrowser-<version>-macos.dmg`. No IFW required -
  this is the convenient local-test path.
- **IFW DMG (optional):** `binarycreator` discovery via `IFW_BIN`
  (file or its `bin` dir) -> `PATH` -> sibling
  `Tools/QtInstallerFramework` of `$QT_DIR` / `~/Qt/Tools/...`,
  preferring `IFW_VERSION` (default 4.11). Runs with
  `--offline-only`, `--template <installerbase>` if present, and
  `--sign $IFW_SIGN_IDENTITY` if set. Output
  `...-macos-offline.dmg`, verified with `hdiutil verify`. This is an IFW
  wizard wrapped in a DMG, **not** an Apple `.pkg`; install target
  is `@ApplicationsDir@/CodeReviewBrowser` (`config.xml`, also
  `<WizardStyle>Mac</WizardStyle>`, shared `style.qss`/
  `controlscript.qs`). Without `IFW_SIGN_IDENTITY` the IFW wrapper
  app is unsigned.

Version for the filename: `CODEREVIEWBROWSER_VERSION`, else parsed
from `CMakeLists.txt`, else `0.1.0` (script fallback - a wrong
fallback means the parse broke; check rather than accept).

IFW component script (`meta/installscript.qs`) is default operations
only - macOS has no Start Menu shortcut operation and no registry;
file associations are entirely the `Info.plist` work in step 1 (its
operations are transactional through the bundle).

## Universal builds

`macos-universal` preset: `arm64;x86_64`, deployment target 13.0.
The Qt kit must be universal. An x86_64-only release build requires
Rosetta 2 on Apple Silicon. For other presets set
`CMAKE_OSX_DEPLOYMENT_TARGET` to your oldest supported macOS.

## Verify before tagging

1. Mount the DMG, drag to `/Applications` on a Mac with no Qt;
   launch from Finder (not from the build tree).
2. Open a project folder (and, if registered, a text file or selection
   manifest) cold and warm; confirm "Open With" lists
   CodeReviewBrowser (Alternate rank).
3. `otool -L` the installed executable - no build-machine paths.
4. IFW format only: install, then install again over the same
   target (control-script purge path), then uninstall via the
   maintenance tool.
5. Universal: confirm both slices (`lipo -info`) before release.

Manual re-attach to a release (maintainer only):
`gh release upload vX.Y.Z Installer/MacOS/CodeReviewBrowser-*.dmg --clobber`
(`brew install gh`, `gh auth login`).

## Not covered in the repo / known gaps

- **No automated Developer ID signing + notarization + stapling**
  workflow or CI secrets documented. Scripts accept
  `CODESIGN_IDENTITY`/`IFW_SIGN_IDENTITY` and `docs/packaging.md`
  states public distribution needs Developer ID + notarization,
  but nothing in `.github/workflows/` performs it; local testing
  relies on ad-hoc signing. Unsigned apps will be Gatekeeper-blocked
  for downloaders - this is the biggest macOS packaging gap.
- No Apple `.pkg`, no Mac App Store path, no Homebrew cask.
- No auto-update mechanism (offline-only IFW; native DMG has none).
- Overwrite behaviour for the *native* DMG (drag-over existing app)
  is undocumented/untested in the repo; the tested purge flow is
  IFW-only.
- No documented check that `codesign --verify` behaviour matches
  ad-hoc vs Developer ID expectations across macOS versions.
