# Normaliz GUI - Usage

## Install

Download the native package for your OS from the CI run artifacts
(`gui-release.yml`) and install it:

    Windows   normaliz-gui-...-setup.exe   double click, follow the wizard
    Linux     normaliz-gui-....AppImage    chmod +x, then run
    macOS     normaliz-gui-....dmg         open, drag to Applications

The package is self-contained; no separate Qt or GMP install is required.
Installers exist for x64 and ARM on all three systems.

Linux: the AppImage needs glibc 2.39 or newer (Ubuntu 24.04, Debian 13,
Fedora 40 and later) plus a few system libraries that an AppImage leaves to the
host: OpenGL, which must match the graphics driver, and the X11 session
libraries. Desktop installations have them; on a minimal system install them
first (Ubuntu / Debian: `libopengl0 libsm6 libice6`). Verified on Ubuntu 24.04
(WSL2 + WSLg): with these installed, 26 of 26 test cases pass.

## Window

As in jNormaliz: menus, a run toolbar, one tabbed panel and a status bar.

    Input     .in editor; beside it the computation goals (grouped as in the manual)
    Output    the complete Normaliz result (the .out text plus side files)
    Console   the engine's verbose log, live, with the equivalent command line
    Options   algorithmic variants, Ignore (-i), output files, threads, font size

Ctrl+1 .. Ctrl+4 switch tabs. Font size: Ctrl+= / Ctrl+- / Ctrl+0, the toolbar
A- / A+, or Ctrl+mouse wheel; the size is remembered.

## Run a computation

1. Edit the input in the Input tab (the 2cone example is preloaded).
2. Tick the goals you want - or none: Normaliz then computes its default goals,
   exactly as `normaliz file` does.
3. Optionally pick the algorithm and precision on the toolbar and variants in
   the Options tab. Each control is the matching normaliz flag; combinations
   the engine rejects are refused before the run with its message.
4. Run (F5). The Console tab follows the computation live; when it finishes the
   Output tab shows the result. Stop (Shift+F5) interrupts.

The editor text is parsed by Normaliz's own parser, so any input type works
(cone, vertices, inequalities, equations, congruences, grading, ...). On invalid
input the status bar shows Error and the message is printed in Output (the app
does not crash).

## Headless / batch (scripting)

Hidden flags compute a file without opening a window, using the exact same
worker as the Run action - useful for scripting or comparing against the
`normaliz` command line:

    normaliz-gui --run <input.in> <output.txt> [normaliz flags]   # e.g. -d -i --Projection
    normaliz-gui --rundefault <input.in> <output.txt>             # adds --DefaultMode

The rendered result (the `.out` text plus any side files) is written to
`<output.txt>`, the Console log to `<output.txt>.console`. With the same input
and flags the output is byte-identical to the `normaliz` CLI's `.out`.

## Build from source

MSYS2 UCRT64 (x64) or CLANGARM64 (ARM); MSYS2 is retiring MINGW64 and has
already dropped nauty, FLINT and Boost from it. Packages, with the environment's
prefix (`mingw-w64-ucrt-x86_64` or `mingw-w64-clang-aarch64`):
`<prefix>-{make,toolchain,cmake,ninja,qt6-base,gmp,mpfr,flint,boost,nsis}` plus
`make`, `diffutils` and `m4`.

The GUI compiles with `ENFNORMALIZ`, so `libnormaliz.a` MUST be the full build
(nauty + e-antic + CoCoALib) - a NAKED archive has a different `Cone` layout
and does not link.

    # 1. optional libraries into <repo>/local (once), from repo root
    export OSTYPE=msys NMZ_PREFIX="$PWD/local"
    ./install_scripts_opt/install_nmz_nauty.sh      # nauty 2.9.1 (no MSYS2 package)
    ./install_scripts_opt/install_nmz_flint.sh      # pinned FLINT 3.3.1
    ./install_scripts_opt/install_nmz_e-antic.sh    # e-antic 2.1.0
    ./install_scripts_opt/install_nmz_cocoa.sh      # CoCoALib

    # 2. engine (once)
    cd source
    cp ../install_scripts_opt/header_files_for_Makefile.classic/version.h libnormaliz/
    cp ../install_scripts_opt/header_files_for_Makefile.classic/nmz_config.h libnormaliz/
    mingw32-make -f Makefile.classic HASHLIBRARY=no lib -j$(nproc)

    # 3. gui
    cd ../gui
    cmake -G Ninja -B build -DCMAKE_PREFIX_PATH="$MINGW_PREFIX"
    cmake --build build
    ./build/normaliz-gui.exe

Running from the build tree needs the e-antic DLLs on PATH (`<repo>/local/bin`);
the post-build deploy step copies them next to the exe, so a double-click on
`build/normaliz-gui.exe` works too.
