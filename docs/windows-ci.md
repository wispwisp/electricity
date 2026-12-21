# Windows CI: how MSVC fails differently

The Windows job builds with MSVC 2022 (`/W4 /WX /permissive-`); the development
container has only GCC and Clang. A Windows-only failure is therefore seen only
after a push, so it pays to find as much as possible locally first. The warning
flags are decided in [ADR 0041](adr/0041-shadowing-warnings.md).

The job was red from the F06 push (2026-11-22) to F17, and green again on
2026-12-04 after four pushes. Each cause below was found that way.

## Compile errors

- **C4458, a local hides a data member** (also Qt's private ones, such as
  `QWidget::data`). GCC's `-Wshadow`, on for the Linux build, reports most of
  these.
- **C4715, not all control paths return a value**, in helpers that end in
  `qFatal()`. Qt leaves `noreturn` off `fatal()` on MSVC only. The warning is
  off for `tests/`. To list such places locally, compile with a copy of
  `QtCore/qlogging.h` whose `#if defined(Q_CC_MSVC_ONLY)` reads `#if 1`, passed
  with `-include`; `-Wreturn-type` then reports what MSVC would.
- **C4702, unreachable code**, after a Windows-only `QSKIP` at the start of a
  test. Off for `tests/`.

The Build step runs `cmake --build build-release -- -k 0`, so one log lists
every compile error instead of the first few.

## Test failures

- **The same code behaving differently by compiler.** Build the whole project
  with Clang in a scratch folder (`-DCMAKE_CXX_COMPILER=clang++`) and run
  ctest. This found `QJsonArray{ QJsonArray{ "1", "2" } }`, which nests with
  GCC but copies the inner array with Clang; `QJsonValue(QJsonArray{ … })`
  nests with both.
- **A failing test with no output.** Without a console, Qt Test on Windows
  writes to the debugger (`OutputDebugString`) instead of stdout. The Test
  step sets `QT_FORCE_STDERR_LOGGING=1` so the output reaches the log.
- **Wider text.** The same font comes out a little wider on Windows, so a
  toolbar with a few pixels to spare here overflows there. To see it locally,
  set `QFont::PreferFullHinting` on the application's font, as
  `tst_threephase::toolBarsFitWithWiderText` does.
- **Timing in file dialogs.** Type into a `QFileDialog` only once its file name
  field has the focus. Keys sent earlier leave `/` selected, and Return opens it
  instead of saving. Locally this showed only under CPU load.
- **Shared file dialog state.** `QSettings::setPath(QSettings::NativeFormat, …)`
  does nothing on Windows, where native settings live in the registry. The GUI
  tests that isolate the file dialog's settings this way share them there.
