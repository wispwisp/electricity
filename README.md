# Electricity

A desktop app for designing and simulating residential electrical panels, single- and three-phase. The interface is in Russian, Kazakh and English.

## Build

Requirements:

- CMake 3.22 or newer, Ninja, and GCC 13+ or MSVC 2022.
- A static Qt 6.12.0 (qtbase, qtsvg, qttools), built with
  `cmake -DQT_PREFIX=<dir> -DQT_WORK_DIR=<new dir> -P scripts/build_qt.cmake`.
- On Linux, the X11/xcb development packages listed in `.github/workflows/ci.yml`.
- On Windows, run the commands from a Visual Studio x64 developer prompt.

Set `CMAKE_PREFIX_PATH` to the Qt install prefix (`QT_PREFIX` above) first:
`export CMAKE_PREFIX_PATH=<dir>` on Linux, `set CMAKE_PREFIX_PATH=<dir>` in the
Windows prompt.

Configure, build and test:

```
cmake --preset dev
cmake --build build
ctest --test-dir build
```

Release build:

```
cmake --preset release
cmake --build build-release
```

On Linux, `scripts/build_linux_executable.sh` does the same, checks the
dependencies and produces `dist/electricity-linux-x86_64`.
