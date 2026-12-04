# F18 — Release: About, licenses, packaging

Date: 2026-12-04 · Status: approved by the owner (2026-12-04)

Roadmap item: [F18](../../roadmap.md#f18-release-about-licenses-packaging).
ADRs: [0002](../../adr/0002-license-gplv3.md),
[0004](../../adr/0004-dependencies.md),
[0012](../../adr/0012-internationalization.md),
[0013](../../adr/0013-dark-theme-and-svg-art.md),
[0018](../../adr/0018-testing-and-quality-gates.md),
[0019](../../adr/0019-build-ci-distribution.md),
[0020](../../adr/0020-ci-qt-build.md),
[0021](../../adr/0021-static-xcb-util.md),
[0022](../../adr/0022-translation-check.md).
Previous feature: [F17 design](2026-12-02-f17-three-phase-design.md).

## Intent

**Who the first release is for (owner, 2026-12-04): non-experts in
Kazakhstan, who download the app, run it and follow the tutorial.** The app
already starts the tutorial on first launch; F18 makes a build that can be
handed to them.

ADR 0002 makes the About dialog and the release notes part of license
compliance: the single static binary contains Qt (LGPLv3) and the third-party
code Qt bundles, and it is the only file a user receives.

## What exists today

- The version, 0.1.0, is `project(VERSION)` in `CMakeLists.txt`; core's
  `appVersion()` returns it and `setupApplication()` sets it on the
  application. Nothing shows it.
- The Help menu has one action, Tutorial (`tutorialAction`).
- `README.md` is a single heading.
- CI (`.github/workflows/ci.yml`, `on: [push, workflow_dispatch]`) builds and
  tests both binaries and uploads them as artifacts; there is no release step.
- The app has no icon. Image-format and icon-engine plugins are excluded from
  the executable (`src/app/CMakeLists.txt`), so pictures are rendered with
  `QSvgRenderer` (`svgpixmap.cpp`).
- The installed Qt has SPDX SBOMs in `<Qt prefix>/sbom/` (`qtbase-6.12.0.spdx`,
  `qtsvg-6.12.0.spdx`, ...). Each third-party piece is a package named
  `<Qt target>_Attribution_<id>` (for example `Gui_Attribution_md4c`) or
  `Bundled<Name>` (`BundledHarfbuzz`, `BundledPcre2`, `BundledLibpng`,
  `BundledZLIB`), with its version, copyright text and SPDX license id, but not
  the license text.
- On Linux the xcb-util libraries are linked statically (ADR 0021); they are
  system libraries, not in Qt's SBOM.
- The release link line of `electricity` on Linux has Qt Core, Gui, Widgets,
  Svg, PrintSupport, DBus and XcbQpa, the qxcb and xcb GL integration
  plugins, bundled HarfBuzz, libpng, PCRE2 and zlib, the six xcb-util
  archives, and `-static-libstdc++ -static-libgcc`. No libjpeg, no
  SvgWidgets. The Windows `.exe` links the MSVC runtime statically (`/MT`).
- No existing test pins the contents of the Help menu.

## Goals

### About dialog

- **Help → About** (`aboutAction`), below Tutorial. A dialog titled "About
  Electricity" with two tabs, About and Licenses, and a Close button. Its
  labels are translated into Russian, Kazakh and English like the rest of the
  UI; license texts are shown in English only, the only legally valid version.
- **About tab:**

  ```
  [icon]  Electricity 0.1.0
          Design and test a home electrical panel
  © 2026 the Electricity contributors

  Free software under the GNU GPL v3 or later. It comes with ABSOLUTELY NO WARRANTY.
  Source code: https://github.com/wispwisp/electricity/tree/v0.1.0
  Uses Qt 6.12.0 under the GNU LGPL v3.
  Qt source code: https://download.qt.io/archive/qt/6.12/6.12.0/submodules/
  Font: DejaVu Sans, DejaVu Fonts License
  ```

  The version comes from `appVersion()`, the Qt version and its source link
  from the Qt the binary was built with. Links are clickable and open in the
  browser.
- **Licenses tab:** a list on one side, the full text of the selected entry on
  the other, read-only:
  - GNU General Public License v3 (the repository's `LICENSE`)
  - GNU Lesser General Public License v3 (new file, the FSF text)
  - DejaVu Fonts License (`resources/fonts/LICENSE-DejaVu.txt`)
  - Third-party code in Qt: every third-party package of the Qt parts linked
    into the app, each with name, version, copyright and full license text;
    plus the statically linked xcb-util libraries and the GCC runtime
    (libstdc++, libgcc, with the GCC Runtime Library Exception 3.1), both
    marked as Linux only.
- All texts are embedded through the Qt resource system.

### App icon

- An original SVG: a breaker silhouette with a lightning bolt on a dark
  rounded tile, readable at 16 px (ADR 0013), no text.
- Set as the application's window icon at start-up, rendered with
  `QSvgRenderer` at several sizes (no icon-engine plugin), so it appears in
  title bars and the taskbar on both systems, including the first-launch
  language dialog. Shown on the About tab.

### Windows executable

- `electricity.exe` carries the icon (shown in Explorer) and a version
  resource: product name Electricity, file description, version from
  `project(VERSION)`, copyright "© 2026 the Electricity contributors",
  original file name `electricity.exe`.
- The `.ico` is **generated during the build** from the same SVG by a small
  Qt program, with sizes from 16 to 256 px. No binary icon file in git.

### README

- **Owner, 2026-12-04:** English only, a very short description of the app,
  then how to build it. No screenshot, no download or run instructions, no
  other sections. This replaces the roadmap's "user README in three
  languages".
- How to build covers what is needed (CMake, Ninja, GCC 13+ or MSVC 2022,
  static Qt 6.12.0 built with `scripts/build_qt.cmake`), the configure, build
  and test commands with the presets, and the Linux release script.

### Release

- **Pushing a tag `vX.Y.Z`** runs CI as today, then a third job `release`
  that waits for both build jobs, takes their uploaded binaries and creates a
  **draft** GitHub release with `electricity-linux-x86_64` and
  `electricity-windows-x86_64.exe` attached. The owner checks it and publishes
  it by hand.
- The job **fails if the tag is not `v` + `project(VERSION)`**, before
  creating anything.
- Release notes, in English: the version, one line per file (Windows 10/11
  64-bit; Linux x86_64, needs glibc 2.39, e.g. Ubuntu 24.04 or newer), the
  link to the source at the tag, the links to the Qt source archives the
  binaries were built from (qtbase, qtsvg) and to `scripts/build_qt.cmake`,
  and the license (GPL-3.0-or-later).
- **A manual run** (workflow_dispatch) is the dry run: it does everything up
  to the release, creates nothing, and uploads the notes as an artifact.
- The tag check and the notes are one script that runs the same way locally,
  in CI and in CTest.

## Non-goals

- Code signing. The unsigned `.exe` gets the "Windows protected your PC"
  screen; signing costs money or an approval process and is a later decision.
- Download or run instructions anywhere, an installer, archives, checksums,
  auto-update, a README in Russian or Kazakh, translated license texts.
- Qt's own "About Qt" dialog.
- Changing the version number: it stays 0.1.0; the owner bumps it and tags
  when releasing.

## Anti-goals

- A release that ships without the license texts and notices, or with a list
  that misses third-party code actually in the binary.
- A release that goes public without the owner looking at it.
- Released binaries that are not the ones the tests ran on.

## Constraints

- One executable, no new runtime dependencies, no new linked Qt modules;
  image-format and icon-engine plugins stay excluded.
- Only official GitHub actions (ADR 0020); `actions/download-artifact` is
  added to the list. The release uses the GitHub CLI already on the runner.
  Only the release job gets `contents: write`.
- No MSVC or GitHub in the container, and the owner pushes: the `.rc`, the
  Windows icon and the release job are first exercised on the owner's push.
- New strings are translated in all three `.ts` files (ADR 0022's check).

## Approaches

**License texts and notices**
1. **Texts in the repository plus a coverage test (picked by the builder).**
   Written once from Qt's SBOM and the Qt source's license files, embedded in
   the app. A test reads the SBOM of the Qt each CI machine built and fails
   if a linked Qt part names a third-party package our list lacks. It is the
   only way to see the Windows list from the container, and it catches a Qt
   upgrade.
2. Generated during the build from the SBOM: always current, but the SBOM has
   license ids, not texts, so the texts are stored anyway and a parser joins
   the build.
3. A hand-written list without a test: least work, nothing notices when it
   goes stale.

**The Windows icon file**
1. **Generated during the build by a small Qt program (picked).** One source
   picture, the app's own renderer, nothing binary in git.
2. A committed `.ico` made by a script: no build step, but it can drift from
   the SVG unnoticed.

**Release**
1. **A third job in the existing workflow (picked).** Releases exactly the
   tested binaries.
2. A separate release workflow: rebuilds both binaries, two copies of the
   build steps.

The owner handed the how to the builder (CLAUDE.md).

## Decided by the owner

- The first release is for non-experts in Kazakhstan: download, run, follow
  the tutorial.
- README: English, very short description, how to build, nothing else.
- Release notes stay minimal: no instructions on starting the app, although
  the unsigned `.exe` meets SmartScreen and a downloaded Linux file is not
  executable (raised by the builder check, declined).
- The About dialog, icon, version resource and draft release as played back
  ("Fine, go ahead"), including the copyright line "© 2026 the Electricity
  contributors".

## Builder's calls

- Full GPL and LGPL texts and the third-party notices inside the app, beyond
  the roadmap's list (needed for a one-file distribution).
- License texts in English only.
- Draft release, published by the owner; manual run as dry run.
- Third-party notices cover every third-party package of the linked Qt parts,
  even ones a feature flag may leave out: listing too much is harmless,
  listing too little is not.
- The GCC runtime is listed although its exception needs no notice; the
  MSVC runtime is not listed (the GPL's system-library exception covers it,
  and its terms ask for no notice). The coverage test reads only the SBOM, so
  these two entries and xcb-util are checked by the GUI test instead.
- One new ADR records the decisions above; the roadmap's F18 line is updated
  for the README.

## Testing

- **Scenario (GUI, offscreen):** open Help → About through the menu, assert
  the version, the GPL statement, the source link with the tag, the Qt version
  and source link and the DejaVu line; open Licenses, select each entry and
  assert its text (for example the LGPL heading, a known third-party name);
  screenshots of both tabs. The application window icon is not null.
- **Unit/CTest:** the release script accepts `v0.1.0` and rejects another tag;
  the notes contain the expected links. The icon generator's output decodes
  as an ICO with the expected sizes. The notice coverage test against the
  SBOM (fails if the SBOM is missing).
- Smoke-run of the real binary under xvfb; screenshots inspected.

## Left to the builder

The exact icon drawing, the dialog's layout and sizes, how texts are split
into files, the generator's code, the test structure, the wording of the
description and notes within the content above.

## Limits

- The Windows `.rc`, the `.exe` icon, the Windows notice coverage and the
  release job can only be proven by the owner's push and a tag.
- No native speaker has checked the Kazakh in the app.
