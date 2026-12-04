# 0042. Release: licenses, icon, draft release

- **Status:** Accepted
- **Date:** 2026-12-04

## Context

[0002](0002-license-gplv3.md) makes the About dialog and the release notes
part of license compliance. The release is one static binary per OS that
contains Qt (LGPLv3) and the third-party code Qt bundles, and it is the only
file a user receives. The app had no icon, no version resource on Windows and
no release step in CI. Qt's SBOMs (`<Qt prefix>/sbom/`) name each third-party
package with version, copyright and license id, but carry no license text.
The first release is for non-experts in Kazakhstan.

## Decision

- **Texts embedded.** `LICENSE` (GPL), `resources/licenses/LGPL-3.0.txt`,
  `resources/fonts/LICENSE-DejaVu.txt`, `resources/licenses/qt-third-party.txt`
  and `resources/licenses/linux-libraries.txt` are embedded under
  `:/licenses/` and shown, in English only, in Help → About
  (`src/app/aboutdialog.cpp`). Labels are translated.
- **Notices in the repository, checked against the SBOM.**
  `qt-third-party.txt` has 45 sections: 38 for Linux and 7 Windows-only,
  including the FreeType that MSVC builds bundle.
  `cmake/CheckQtNotices.cmake` reads the SBOM of the Qt each CI machine built
  and fails if a package of a linked target has no section, or if the SBOM,
  the qtbase SBOM or every package is missing. The target list is Core, Gui,
  Widgets, Svg, PrintSupport, DBus, XcbQpaPrivate and the xcb and Windows
  platform and style plugins. `BundledLibjpeg` is excluded: only the jpeg image
  plugin links it and the app excludes image-format plugins.
- **Runtimes.** The GCC runtime (libstdc++, libgcc, GCC Runtime Library
  Exception 3.1) is listed, Linux only, with the statically linked xcb-util
  libraries. The MSVC runtime is not listed: the GPL's system-library
  exception covers it and its terms ask for no notice. These entries are
  outside the SBOM, so the About GUI test checks them.
- **Icon.** `resources/svg/ui/app-icon.svg` is an original breaker with a
  bolt, set as the window icon by `appIcon()` (`svgpixmap.h`) through
  `QSvgRenderer`, so no icon-engine plugin is needed. The tile is accent blue,
  not dark: a dark tile vanished on the dark window.
- **Windows icon and version resource.** The `.ico` is generated at build
  time under `if(WIN32)` by `makeico` (`src/tools/`, with the `icofile`
  library) from the same SVG, 16 to 256 px; no binary in git.
  `src/app/electricity.rc.in` holds the version resource (name, description,
  version from `project(VERSION)`, copyright, original file name). The Windows
  CI step "Check version resource" checks it.
- **Release job.** A third job `release` in `ci.yml` waits for both build
  jobs, downloads only the `electricity-*` artifacts and creates a **draft**
  GitHub release on a pushed `v*` tag only. `scripts/release_notes.cmake`
  fails unless the tag is `v` + `project(VERSION)`, before anything is
  created, and writes the notes. A manual run (`workflow_dispatch`), even on
  a tag, is a dry run: it creates nothing and uploads the notes as an
  artifact. Only this job has `contents: write`.
- **Actions.** `actions/download-artifact@v8` is added to the official
  actions listed in [0020](0020-ci-qt-build.md).
- **README.** English only: a short description and how to build (owner,
  2026-12-04). This replaces the roadmap's "user README in three languages".

## Rejected alternatives

- **Notices generated from the SBOM during the build** — the SBOM has license
  ids, not texts, so the texts are stored anyway and a parser joins the build.
- **A hand-written list without a check** — nothing notices when it goes
  stale.
- **A committed `.ico` made by a script** — can drift from the SVG unnoticed.
- **A separate release workflow** — rebuilds both binaries, so the released
  files are not the ones the tests ran on, and the build steps exist twice.
- **A dark icon tile** — vanished on the dark window.

## Consequences

- **Qt upgrade.** After a Qt version bump the section names can still match
  while versions, copyright years and license texts go stale, and the check
  cannot see that. Regenerate the sections from the new SBOM and the Qt
  source's `qt_attribution.json` and license files. Whenever a feature links
  a new Qt module or plugin, re-check `linked_targets` in
  `CheckQtNotices.cmake` against the release link line
  (`ninja -C build-release -t commands electricity | tail -1`).
- The `.rc`, the `.exe` icon, the Windows notice coverage and the release job
  cannot run in the container; they are first exercised by the owner's push
  and a tag.
- Binaries are unsigned: Windows shows "Windows protected your PC".
