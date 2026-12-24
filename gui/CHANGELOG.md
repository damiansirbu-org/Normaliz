# Changelog

All notable changes to the Normaliz GUI are documented here.
Format based on Keep a Changelog; versions track the GUI, not Normaliz.

## [0.7.1] - 2026-12-24

From the manual test of 0.7.0 on Windows (all seven steps passed).

### Changed
- A refused combination now names the options that conflict, each with its
  label, its place in the window and its flag, above the engine's message. The
  engine has one message for every pair (cone_property.cpp:1002), so 0.7.0 did
  not say which options were meant. The pairs come from the engine's own
  `check_conflicting_variants`, asked pair by pair; no table is kept in the GUI.

### Added
- Hidden `--conflicts <out> [flags]` writes the refused pairs, one per line.
  `gui/test/parity.sh` checks nine combinations with it, besides the 26 parity
  cases.

## [0.7.0] - 2026-12-21

Feedback of Prof. B. Ichim (2026-08-02): jNormaliz layout, a working live
console, dynamic font size, and run options faithful to the current engine,
now built on the latest Normaliz (upstream master of 2026-07-10, past 3.11.1).
GUI-vs-CLI parity on that engine: 25 of 26 cases byte-identical (12 previous +
14 new flag and no-goal cases; the remaining one is the known not-computable
note).

### Engine
- Upstream Normaliz master merged (3.10.5 -> 3.11.1 + 56 commits, incl. the
  volume-computation and project-and-lift fixes); optional libraries at
  upstream's pins: FLINT 3.3.1, e-antic 2.1.0, MPFR 4.2.2, nauty 2.9.1.
- Kept portable: upstream's `Makefile.configuration` adds `-march=znver3`
  (AMD Zen 3 only, no arm64 build); dropped on this branch.
- e-antic 2.1.0 does not compile on 64-bit Windows (`long` vs FLINT `slong`
  in `renf_elem_class.cpp`); `install_nmz_e-antic.sh` patches the four lines
  on MSYS.
- FLINT >= 3.1 declares `ulong` differently from Qt on Windows; the GUI renames
  FLINT's while reading the engine headers.
- Follows the CLI's new API: `renf_class_ptr`, boolean input parameters
  (`setBoolParams`) and `Cone::setProjectName`.

### Platforms and testing
- Six installers per push: Windows, Linux and macOS, each on x64 and ARM.
  Windows builds in MSYS2 UCRT64 (x64) and CLANGARM64 (ARM): MSYS2 is retiring
  MINGW64 and has dropped nauty, FLINT and Boost from it.
- Every CI job tests what it ships before packaging: `gui/test/parity.sh` runs
  26 cases through the Run worker against stored references (and the CLI of
  the same build where the job has one) and saves screenshots of every tab.
- The Linux x64 AppImage is built on Ubuntu 24.04: built on ubuntu-latest
  (26.04) it required glibc 2.43 and did not start on Ubuntu 24.04 LTS. It
  needs glibc 2.39+ and the system OpenGL library (`libopengl0`).
- `download.sh` no longer requires `shasum`; the MSYS2 clang environments use
  clang for the optional libraries.
- The GUI links the nauty the engine was compiled against: CMake found the
  older MSYS2 nauty first, and the automorphism case aborted on a nauty version
  mismatch.
- Static Windows build: the engine, CoCoALib, FLINT and e-antic compile with
  `GMP_STATICLIB` in MSYS2 (the UCRT64 `gmp.h` declares GMP dllimport
  otherwise), and MPFR is built from source, last, because the MSYS2 static
  MPFR expects the GMP DLL.
- Windows ARM (clang): the pinned FLINT 3.3.1 is built without `ld -r` (one
  archive per directory, collected with `llvm-ar`); pthreads are linked
  explicitly for the static FLINT, in the optional libraries and in the GUI; a
  static-only e-antic is declared without dllimport; the CoCoALib prerelease
  for MSYS2 is patched where it casts pointers to `long` (`eterms.h`,
  `jalloc.c`, `debug_malloc.c`).
- `win-deploy.sh` reads each file's import table with `objdump` instead of
  `ldd`, which starts the program and hung for half an hour on Windows ARM. On
  x64 it bundles the same 49 DLLs as before.
- The Intel macOS job installs the official Qt 6.8.3 binaries: Homebrew could
  not install Qt on that runner.
- `parity.sh` normalizes outputs with plain awk (the GNU sed script produced
  nothing on macOS, so every case failed) and converts paths only under MSYS2
  (under WSL a reachable `cygpath` turned Linux paths into Windows ones).
- Installer builds are skipped for documentation-only pushes.

### Changed
- Layout as in jNormaliz: one tabbed panel Input | Output | Console | Options;
  the goal panel sits beside the editor in the Input tab (collapsible). Run /
  Stop moved to the toolbar and a new Normaliz menu (F5 / Shift+F5); the window
  follows the run in the Console and shows the result in Output.
- Run options go through libnormaliz's own `OptionsHandler`: every control is a
  normaliz command-line flag, and the worker follows `normaliz.cpp`
  (handle_commandline, readNormalizInput, activateDefaultMode, compute,
  applyOutputOptions). The GUI now accepts exactly what the CLI accepts.
- Algorithm: all five exclusive algorithms (Primal -P, Dual -d, Project-and-lift
  -j, floating point -J, Approximation -r) plus Automatic. The invented "Mode"
  box is gone; Precision is Automatic / BigInt (-B).
- With no goal ticked and none in the input, Normaliz's default goals are
  computed (as `normaliz file`), instead of the Hilbert basis only. No goal is
  pre-ticked; DefaultMode is a goal checkbox. Goals are grouped as in the manual
  (5.2); "Lattice points" and "Number of lattice points" are separate goals.

### Added
- Options tab: Automatic / Force / Block for bottom decomposition, descent,
  signed decomposition and symmetrization; KeepOrder, NoProjection, NoLLL,
  NoRelax, NoCoarseProjection, NoPatching, NoSubdivision, ExploitIsosMult,
  FixedPrecision, NoGradingDenom, GradingIsPositive (manual 5.4); Ignore goals in
  the input file (-i); output files (.out / -f / -a), shown in Output.
- Contradictory choices are refused before the run by the engine's own
  `check_conflicting_variants`, with its message.
- Font size: View > Zoom In / Out / Reset (Ctrl+= / Ctrl+- / Ctrl+0), toolbar
  A- / A+, Ctrl+mouse wheel; remembered between sessions.
- Console header per run: time, file and the equivalent normaliz command line.
- Hidden `--run <in> <out> [flags]` takes normaliz flags and also writes the
  Console log to `<out>.console`; `--shot <png> [tab]` selects a tab.

### Fixed
- Console was nearly empty: the Cone was constructed before verbose output was
  switched on, and a Cone copies the flag at construction (cone.cpp:2169). The
  capture now starts before parsing, and the log streams live (100 ms) instead
  of appearing when the run ends.
- The algebraic-goal check restored the error stream to `std::cerr`, which would
  have cut the Console capture inside a run; it now restores the stream it found.
- A temp path containing ".in" (e.g. a user folder `j.ingram`) no longer sends
  the rendered output to the wrong place: the engine cuts project names at the
  last ".in" (options.cpp:80-86), so the project is passed as `result.in`.

## [0.6.1] - 2026-07-04

Polish and testability pass before the hand-over, after verifying the 0.6.0
release artifacts (CI green on all three platforms; the Windows installer
installs, starts on a clean PATH and uninstalls cleanly) and running a
GUI-vs-CLI parity matrix (GUI output byte-identical to `normaliz` on 11 inputs
spanning rational / algebraic / integral / automorphism goals and the 0.6.0
fixes).

### Added
- Hidden headless flags `--run <in> <out>` (goals from the .in) and
  `--rundefault <in> <out>` (DefaultMode): compute a file through the exact
  Compute-button worker path without a window, for automated GUI-vs-CLI parity
  testing (the same idea as the existing `--shot`).
- The About dialog shows the version (`NMZ_GUI_VERSION`, set from the CMake
  project version, kept in sync with the installer).

### Fixed
- A pathologically large result no longer risks freezing the window: the Output
  pane shows a bounded head with a note instead of pushing hundreds of MB
  through `setPlainText` (normal outputs are unaffected).
- New / Open / Close are refused while a computation is running (changing the
  input under the worker was a confusing workflow; jNormaliz disabled it too).

## [0.6.0] - 2026-07-04

Fixes from the full adversarial review (phd docs: Normaliz-GUI/review-report.md).

### Fixed
- CLI-parity for additional input: `add_inequalities` / `add_equations` /
  `add_cone` / `add_subspace` / `add_vertices` / inhomogeneous variants were
  silently ignored (the result differed from the CLI on the same `.in`); they
  are now stripped before the Cone is built and applied via `modifyCone` +
  recompute, exactly as `normaliz.cpp` does.
- Rendering now uses a unique per-run `QTemporaryDir` (system temp on all three
  platforms) instead of `TEMP`/`TMP` with a fixed file name: no more collisions
  between GUI instances, no orphaned files, and a working temp path on
  Linux/macOS where `TEMP` is typically unset.
- Side files written by Normaliz's `Output` (.tri/.tgn triangulation, .aut
  automorphisms, .fac face lattice, fusion files, ...) are appended to the
  Output pane instead of being stranded invisibly on disk.
- A Stop arriving after the computation finished no longer discards the results
  (the interrupt flag is cleared before rendering, as the CLI does before
  `write_files`); a Stop during input parsing is honored instead of being
  silently cleared by `Cone::compute`.
- `NotComputableException` now renders the available results with a note (CLI
  behavior: "Writing only available data") instead of showing only the error.
- The algebraic-goal filter asks the engine's own `check_Q_permissible` per
  property instead of a hand-kept whitelist that wrongly skipped
  `LatticePoints`, `Triangulation`, `Automorphisms`, `ModuleGenerators`,
  `EuclideanVolume`, ... on `number_field` input.
- Polynomial / numerical parameters are set on the algebraic path too (the CLI
  sets them for both cone types).
- The thread limit is restored to the engine default when the spinbox returns
  to 0 (set_thread_limit is sticky in the engine).
- Engine "ERROR: ..." lines (errorOutput/cerr) are captured into the Console
  tab; they were lost in a windowed app.
- Closing the window during a computation now asks, stops the engine and waits
  for the worker instead of tearing the process down under it.
- Print prints the visible Output/Console tab when it has content (jNormaliz
  printed the selected tab), not always the input.
- Stale UI text removed (the build HAS CoCoALib); the Help dialog documents
  typing any ConeProperty name in the editor.
- Build-instruction fixes: `NAKED=yes` removed from CMake messages and
  usage.md (it produces an ABI-mismatched archive); C++17 declared (Qt 6
  requirement); GUI compiles with the same optional-library defines as the
  archive (ODR); NSIS installer version aligned; windeployqt failures no
  longer swallowed by the deploy script; New-dialog sizes capped.

## [0.5.0] - 2026-07-04

Full engine access: request any goal by name, see the complete Normaliz output.

### Added
- The `.in` editor now honors computation goals typed by name, exactly like the
  CLI: `options.getToCompute()` is merged into the requested properties, so every
  one of libnormaliz's ~150 ConeProperties (triangulations, Stanley decomposition,
  quasi-polynomials, integer hull, automorphism variants, ...) is reachable without
  a dedicated checkbox. The checkboxes remain a convenience subset.
- Results are rendered with Normaliz's own Output writer - the same text as the
  `.out` file - so every computed property is shown, not only the checkbox goals.
  (Rendered via a temp file internally; the user's input still comes from the editor.)

### Removed
- The per-goal formatters (formatGoal / formatGoalRenf); the full-output renderer
  supersedes them and covers all properties uniformly, including the algebraic path.

## [0.4.0] - 2026-07-04

CoCoALib (integrals / weighted Ehrhart) enabled - the last optional library.

### Added
- `libnormaliz` now built with NMZ_COCOA on top of nauty + e-antic. CoCoALib is
  built statically into `<repo>/local` by `install_nmz_cocoa.sh` (the MSYS
  prerelease + patches on Windows, 0.99818 elsewhere) and linked into the GUI - no
  ABI define or headers needed, only the archive on the link line.
- Three goals: Integral (of a polynomial), virtual multiplicity, weighted Ehrhart
  series. They need a `polynomial` field in the input; the worker now applies it
  via setPolyParams()/setNumericalParams(). Verified: the integral of x1*x2*x3
  over the standard simplex is 1/120.
- CI builds CoCoALib per platform (MSYS2 needs diffutils for CoCoA's header script).

## [0.3.0] - 2026-07-03

e-antic (algebraic / real embedded number fields) enabled in the engine and build.

### Added
- `libnormaliz` now built with ENFNORMALIZ (e-antic) + FLINT, on top of nauty. The
  pinned FLINT 3.0.1 + e-antic 2.0.2 are built into `<repo>/local` by
  `install_nmz_flint.sh` + `install_nmz_e-antic.sh`; a newer system FLINT (MSYS2
  ships 3.5) is deliberately not used - its differing layout corrupts the archive.
- Algebraic computation verified on the engine: the dodecahedron over Q(sqrt5)
  yields lattice-normalized volume `-1056*a+2400`.
- GUI links e-antic (ABI-critical: it compiles with ENFNORMALIZ to match the
  archive's `renf_elem_class` layout). Dynamic e-antic on Windows (DLLs bundled by
  win-deploy.sh); static on Linux/macOS (nothing extra to bundle).
- CI builds the FLINT + e-antic chain per platform (MSYS2 / apt+scripts / brew+scripts).
- GUI algebraic-input path: `number_field` input auto-dispatches (on
  NumberFieldInputException, as the CLI does) to `Cone<renf_elem_class>` and
  computes the geometric goals (volume incl. the algebraic value, support
  hyperplanes, extreme rays, ...). Non-applicable goals are listed as skipped.
  Verified: the dodecahedron over Q(sqrt5) yields volume `-1056*a+2400`.

### Fixed
- `install_nmz_e-antic.sh` (MSYS path): removed a stale `cp` of a patch file deleted
  upstream; rename e-antic's `fmpz_poly_randtest_irreducible` to avoid a
  multiple-definition link error against FLINT; add `--disable-dependency-tracking`
  for MSYS2 automake; guard the empty "hide" restore.

## [0.2.0] - 2026-07-03

First step beyond the NAKED engine: optional-library computations begin with nauty.

### Added
- Automorphism-group computation goal (`ConeProperty::Automorphisms`): reports the
  group order and the generating permutations of the extreme rays. Requires
  `libnormaliz` built non-NAKED with nauty; verified on the R^3 positive orthant
  (order 6 = |S_3|).
- `libnormaliz` now built with nauty enabled (cocoa / e-antic / flint / hash-library
  still off). CMake links nauty; the GUI must link it because the archive references
  nauty symbols.
- CI builds nauty per platform: MSYS2 package on Windows; the canonical
  `install_scripts_opt/install_nmz_nauty.sh` (TLS build) into `source/local` on
  Linux and macOS. The Windows installer bundles `libnauty*.dll` via `win-deploy.sh`.

### Changed
- Toolbar Algorithm / Mode / Precision selectors now render the native drop-down
  arrow and a beveled button, so they read as dropdowns instead of flat fields.

## [0.1.0] - 2026-07-02

First working skeleton with cross-platform delivery.

### Added
- Qt6/C++ desktop GUI as the `gui/` component of the Normaliz tree.
- In-process engine call: links `libnormaliz.a` statically, computes via
  `Cone<mpz_class>` (Hilbert basis, extreme rays, support hyperplanes).
- Input editor wired to Normaliz's parser (`readNormalizInput`): computes on any
  `.in` input (cone, vertices, inequalities, equations, congruences, grading,
  ...), not just the built-in example.
- File menu: New (size dialog), Open, Save, Save As; the window title tracks the
  current file and unsaved changes.
- Unsaved-changes guard: New / Open / Exit prompt to Save / Discard / Cancel when
  the input was edited (no silent data loss).
- Computation goals: Hilbert series and multiplicity added (alongside Hilbert
  basis, extreme rays, support hyperplanes).
- More computation goals: volume, lattice points, class group.
- Edit menu (Undo/Redo/Cut/Copy/Paste/Select All) and Help menu (Normaliz
  website, manual, About).
- Stop button: cancels a running computation (nmz_interrupted); the result shows
  "Computation stopped".
- Status bar shows elapsed time during and after a computation.
- Toolbar with Algorithm (Primal/Dual), Mode (DefaultMode) and Precision
  (BigInt) selectors, mapped to ConeProperty flags.
- Tabbed panel: Output / Console / Options. The Console tab shows the captured
  libnormaliz verbose output; the Options tab has thread-count and font-size
  controls. Help gains a Mathematical-background dialog.
- File Close and Print; a Help usage dialog; a memory gauge in the status bar
  (Windows/Linux). This completes essentially the full jNormaliz feature set.
- Computation goals expanded to 21 via a goal table: module generators, degree-1
  elements, maximal subspace, Ehrhart series, triangulation size, grading,
  dehomogenization, rank, embedding dimension, recession rank, and the
  is-pointed / is-Gorenstein / deg-1-extreme-rays tests, in a scrollable list.
- Off-thread computation (QtConcurrent) with responsive UI and status line.
- Exception-safe worker: `NormalizException` shown as text, no crash.
- Neutral high-contrast theme; WIN32 GUI subsystem (no console window).
- Windows standalone packaging via `scripts/win-deploy.sh` (bundled DLLs).
- NSIS installer (`installer/normaliz-gui.nsi`).
- Cross-platform CI (`.github/workflows/gui-release.yml`): Windows setup.exe,
  Linux AppImage, macOS .dmg, uploaded as run artifacts.
- Backend selector in the UI: Local (default, embedded engine) and Cloud
  (WIP, shown but disabled) - placeholder for the planned distributed backend.
- Documentation: `doc/architecture.md`, `doc/usage.md`, `doc/features.md`.

### Known limitations
- `libnormaliz` built NAKED (GMP only): no e-antic / CoCoALib / nauty.
- No file operations, run controls, console/log, or cancel yet (jNormaliz parity
  is the next milestone).
