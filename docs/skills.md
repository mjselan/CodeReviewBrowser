\# Agent skills: build environment \& packaging



Project skills for \*\*CodeReviewBrowser\*\* live in \[`.opencode/skills/`](../.opencode/skills/)

(OpenCode project scope) - one `SKILL.md` per skill, discovered by

directory name. They are distilled from the repo (`README.md`,

`CMakeLists.txt`, `CMakePresets.json`, `docs/packaging.md`,

`docs/packagingGeneral.md`, `Installer/\*\*`, `tools/windows/\*\*`,

`.github/workflows/\*\*`) at `project(VERSION)` 0.1.0; re-check those

sources if they drift.



| Skill ID | File | Use when |

|---|---|---|

| `build-environment-windows` | `.opencode/skills/build-environment-windows/SKILL.md` | Windows MSVC + Qt + Ninja setup, `devcmd.bat`, `QT\_DIR`/`VS\_DIR` |

| `build-environment-linux` | `.opencode/skills/build-environment-linux/SKILL.md` | Linux GCC/Clang + Qt + Ninja setup, glibc baseline, XCB/Wayland system libs |

| `build-environment-macos` | `.opencode/skills/build-environment-macos/SKILL.md` | macOS Xcode/Homebrew setup, `.app` bundle, `macos-universal` preset |

| `packaging-windows` | `.opencode/skills/packaging-windows/SKILL.md` | `windeploy.bat` + `make-installer.bat`, `-offline.exe`, CRT staging, silent install |

| `packaging-linux` | `.opencode/skills/packaging-linux/SKILL.md` | `linuxdeploy.sh` + `make-installer.sh`, ldd/patchelf bundling, `-offline.run`, launcher preflight |

| `packaging-macos` | `.opencode/skills/packaging-macos/SKILL.md` | `macdeploy.sh` + `make-installer.sh`, native vs IFW DMG, `Info.plist` metadata, signing hooks |



Tool discovery without hard-coded version paths is centralised in

\[`tools/find\_env.py`](../tools/find\_env.py): it probes explicit env

(`QT\_DIR`/`Qt6\_DIR`/`CMAKE\_PREFIX\_PATH`), `qmake` on `PATH`, then

well-known roots globbed version-agnostically, validates each Qt

kit (presence of qmake/`Qt6Config.cmake`, version >= the minimum

parsed from `CMakeLists.txt`, host ABI fit), and likewise finds

CMake, Ninja, and `binarycreator`. `python3 tools/find\_env.py

\[--check|--json|--shell]`; unit tests in

`tests/test\_find\_env.py`. Its `--write-cmake` mode writes

`build/dev-env.cmake`: a CMake-style file listing all suitable kits

best-first with only the selected block uncommented — re-pick a kit

by moving the `#` comments. The top-level `CMakeLists.txt` includes

it before `find\_package(Qt6)` (generated/gitignored, absent in CI),

which is also why `cmake -C build/dev-env.cmake --preset …` alone

would not work (the preset's `CMAKE\_PREFIX\_PATH=$env{QT\_DIR}`

overrides a `-C` file, verified empirically).

`tools/windows/devcmd.bat`,

`Installer/Linux/linuxdeploy.sh`, and

`Installer/MacOS/macdeploy.sh` call it automatically, with their

historical fixed defaults demoted to last-resort fallbacks.



Each skill stands alone (prerequisites, env-var table, commands,

staging/wrapping steps, troubleshooting, per-platform gaps). Shared

rules - single version source in `CMakeLists.txt` synced by

`Installer/sync-versions.cmake`, tag-driven `v\*` releases, shared

`style.qss`/`controlscript.qs`, deploy-then-wrap split, bundle-the-

runtime-not-the-OS - are restated briefly in each packaging skill;

the full rationale stays in

\[`packagingGeneral.md`](packagingGeneral.md) and the staging

manifests in \[`packaging.md`](packaging.md).



\## Suggested topics not covered



Not in the repo today, and therefore only flagged (not documented as

fact) in the skills above. Ordered roughly by value:



\### Packaging



1\. \*\*Code signing \& notarization automation.\*\* macOS scripts accept

&#x20;  `CODESIGN\_IDENTITY` / `IFW\_SIGN\_IDENTITY` and

&#x20;  `docs/packaging.md` says public distribution needs a Developer

&#x20;  ID signature + notarization, but no workflow, secrets handling,

&#x20;  `notarytool`/`stapler` steps, or Gatekeeper testing exist.

&#x20;  Windows has no Authenticode signing at all. Largest gap: an

&#x20;  unsigned macOS DMG is Gatekeeper-blocked for downloaders.

2\. \*\*Alternative Linux formats:\*\* .deb/.rpm specs, AppImage and

&#x20;  Flatpak manifests. CMake `install()` rules are shaped "for distro

&#x20;  packagers, Flatpak, AppImage", but no manifest exists yet. Also

&#x20;  missing: `desktop-file-validate` / `lintian` / AppStream metainfo,

&#x20;  and a full hicolor icon set (if only a single PNG is shipped).

3\. \*\*Other store/package channels:\*\* MSIX or Microsoft Store,

&#x20;  Apple `.pkg` / Mac App Store, Homebrew cask - none mentioned.

4\. \*\*Release integrity \& updates:\*\* SHA-256 checksum files for

&#x20;  assets, build provenance/SBOM, an IFW update feed / auto-update

&#x20;  channel (installers are `--offline-only`), downgrade policy.

5\. \*\*Third-party license bundle\*\* in the installer (e.g. Qt LGPL and

&#x20;  ICU notices) alongside CodeReviewBrowser's own license text.

6\. \*\*Automated install/upgrade/uninstall tests.\*\* Docs require

&#x20;  manual install-over-self and cold/warm launch checks per platform;

&#x20;  nothing is scripted (Windows staging has no smoke launch, unlike

&#x20;  Linux's offscreen `timeout` test and macOS's

&#x20;  `otool`/`codesign`/`plutil` pre-checks). Record per-format what

&#x20;  was actually verified, per `packagingGeneral.md`'s own rule.



\### Build environment



7\. \*\*Reproducible toolchain pins.\*\* No lockfile/devcontainer/VM

&#x20;  image; local defaults differ from CI pins, and compiler/CMake/Ninja

&#x20;  versions are ranges or machine paths. `tools/find\_env.py` solves

&#x20;  \*discovery\* (finding whichever installed tools satisfy the

&#x20;  minimums), but pinning \*which\* versions a release was built with

&#x20;  (and a per-platform bootstrap script beyond Windows' `devcmd.bat`)

&#x20;  remains open.

8\. \*\*Architecture \& OS matrix gaps:\*\* Linux aarch64 and Windows

&#x20;  ARM64 are unsupported (Linux packaging hard-fails non-x86\_64);

&#x20;  no minimum Windows version; no minimum macOS for non-universal

&#x20;  builds (universal preset pins 13.0); non-Ubuntu distro package

&#x20;  names absent.

9\. \*\*Developer-experience setup:\*\* IDE/debugger configuration (Qt

&#x20;  Creator, VS Code, CLion, Visual Studio), sanitizers

&#x20;  (ASan/UBSan), ccache/sccache, `clang-format`/`clang-tidy`,

&#x20;  WSL2-on-Windows builds, headless GUI run/capture (Xvfb) beyond

&#x20;  `ctest`'s offscreen mode.

10\. \*\*`aqtinstall` as a documented local Qt installer\*\* for all

&#x20;   three OSes (today it appears only in CI snippets, and only for

&#x20;   the IFW tool on Windows/Linux).



\### Doc sync rule



\- When updating `CodeReviewBrowser` (`CMakeLists.txt` Qt modules such

&#x20; as `Core Gui Widgets` + `Test`, installer output filenames, or

&#x20; `Info.plist`/desktop entries), update `docs/packaging.md`, the

&#x20; matching `.opencode/skills/\*/SKILL.md`, and this index in the same

&#x20; change. If `README.md` and `docs/packaging.md` ever disagree,

&#x20; `docs/packaging.md` + the scripts win.

