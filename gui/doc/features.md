# Normaliz GUI - Feature List

Status of the desktop GUI, tracked against parity with jNormaliz (the Java GUI
being replaced) and beyond. Delivered features run today; planned features form
the roadmap toward a complete replacement.

## Delivered

- Native desktop GUI (Qt6 Widgets, C++); jNormaliz layout: one tabbed panel
  Input | Output | Console | Options (Ctrl+1..4), the goal panel beside the
  editor in the Input tab (collapsible splitter).
- Engine in process: links `libnormaliz` statically, calls `Cone<mpz_class>`
  directly - no `.in`/`.out` file round-trip.
- Input editor for Normaliz `.in` text, parsed by Normaliz's own parser
  (`readNormalizInput`): every input type works (cone, vertices, inequalities,
  equations, congruences, grading, ...).
- File menu: New (size dialog), Open, Close, Save, Save As, Print; the window
  title tracks the current file and unsaved changes.
- 27 computation goals, grouped as in the Normaliz manual (section 5.2), none
  pre-ticked: DefaultMode, lattice data (rank, embedding dimension, grading,
  dehomogenization, recession rank), support hyperplanes / extreme rays /
  maximal subspace, Hilbert basis / module generators / degree-1 elements /
  lattice points / number of lattice points, Hilbert and Ehrhart series,
  multiplicity, volume, class group, triangulation size, automorphism group
  (nauty), integral / virtual multiplicity / weighted Ehrhart series, and the
  boolean tests. With no goal at all, Normaliz's own default goals are computed,
  as on the CLI.
- Algebraic polyhedra: `number_field` input auto-dispatches to the e-antic
  (real embedded number field) engine and computes the geometric goals -
  volume (as an exact algebraic value), support hyperplanes, extreme rays, etc.
- Integrals / weighted Ehrhart (CoCoALib): with a `polynomial` field in the input,
  the integral, virtual multiplicity and weighted Ehrhart series goals compute
  in-process (no external NmzIntegrate binary).
- Full engine access: besides the checkboxes, any ConeProperty can be requested by
  typing its name in the `.in` editor (as the CLI allows), and the complete Normaliz
  output is shown - the same text the CLI writes to `.out`, for every computed
  property (triangulations, Stanley decomposition, quasi-polynomials, ...).
- Edit menu (Undo/Redo/Cut/Copy/Paste/Select All) and Help menu (Normaliz
  website, manual, About).
- Backend selector: Local (default, embedded) and Cloud (WIP, shown disabled) -
  the distributed backend is planned; the choice is already visible in the UI.
- Computation runs off the GUI thread (QtConcurrent); UI stays responsive,
  status shows Computing / Ready / Error.
- Run (F5) / Stop (Shift+F5) on the toolbar and in the Normaliz menu, as in
  jNormaliz; Stop cancels via nmz_interrupted; status bar shows a running
  indicator, elapsed time and memory usage.
- Options faithful to the engine: every control is the matching normaliz
  command-line flag, parsed by libnormaliz's own OptionsHandler in the CLI's
  order (flags, input, DefaultMode, compute). Toolbar: Algorithm (Automatic,
  Primal -P, Dual -d, Project-and-lift -j, floating point -J, Approximation -r)
  and Precision (Automatic / BigInt -B). Options tab: Automatic / Force / Block
  for bottom decomposition, descent, signed decomposition, symmetrization; KeepOrder,
  NoProjection, NoLLL, NoRelax, NoCoarseProjection, NoPatching, NoSubdivision,
  ExploitIsosMult, FixedPrecision, NoGradingDenom, GradingIsPositive; Ignore
  goals in the input file (-i); output files (.out / -f / -a). Contradictory
  choices are refused with the engine's own check before the run.
- Live Console: the libnormaliz verbose log streams in while the computation
  runs, headed by the time, the file and the equivalent normaliz command line.
- Font size: View > Zoom In / Out / Reset (Ctrl+= / Ctrl+- / Ctrl+0), toolbar
  A- / A+, Ctrl+mouse wheel; remembered between sessions.
- Exception-safe: `libnormaliz` errors are caught and shown as text, never crash.
- Arbitrary-precision arithmetic (GMP `mpz_class`).
- Neutral high-contrast theme; no console window (WIN32 subsystem).
- Cross-platform native installers, produced by CI:
  Windows NSIS setup.exe, Linux AppImage, macOS .dmg.
- Standalone packaging: all runtime libraries bundled (double-click runs).

## Planned (parity with jNormaliz + beyond)

Parity targets are drawn from the jNormaliz 1.7 feature inventory.

- Structured output: matrices in tables, series as text; export.

## Beyond jNormaliz

- In-process engine (no CLI/file round-trip): faster, no project files on disk
  (rendering uses a private per-run temp dir, removed automatically).
- Structured, typed result views instead of raw `.out` text.
- Single self-contained installer per OS.
