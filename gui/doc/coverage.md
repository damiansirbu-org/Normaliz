# Normaliz GUI - Coverage vs jNormaliz

Parity checklist against the jNormaliz 1.7 feature inventory. Goal: cover 100% of
what jNormaliz did, then go beyond.

Legend: [x] done, [~] partial, [ ] todo, [-] not applicable by design.

## File menu

| jNormaliz | Status | Notes |
|---|---|---|
| Open | [x] | QFileDialog, reads .in into the editor |
| New (rows/cols dialog) | [x] | size dialog builds a zero-filled cone template |
| Close | [x] | clears the input (with unsaved-changes prompt) |
| Save | [x] | writes the editor to file |
| Save as | [x] | getSaveFileName |
| Print | [x] | prints the input via QPrinter |
| Exit | [x] | prompts to save when modified |

## Edit menu

| jNormaliz | Status | Notes |
|---|---|---|
| Undo | [x] | Edit menu; targets the input editor |
| Cut | [x] | Edit menu; targets the input editor |
| Copy | [x] | Edit menu; targets the input editor |
| Paste | [x] | Edit menu; targets the input editor |

## Normaliz menu / Run

| jNormaliz | Status | Notes |
|---|---|---|
| Run | [x] | Run action (toolbar + Normaliz menu, F5), in-process |
| Stop | [x] | cancels via nmz_interrupted (InterruptException) |

## Toolbar

| jNormaliz | Status | Notes |
|---|---|---|
| Algorithm box | [x] | Automatic / Primal -P / Dual -d / Project-and-lift -j / floating point -J / Approximation -r (the five exclusive algorithms) |
| Computational mode box | [x] | replaced by the engine itself: no goal -> DefaultMode (as the CLI); DefaultMode is also a goal checkbox |
| Precision box | [x] | Automatic / BigInt (-B) |

## Tabbed panel

| jNormaliz | Status | Notes |
|---|---|---|
| Input tab | [x] | editor pane |
| Output tab | [x] | output pane (text) |
| Console tab | [x] | libnormaliz verbose output (shown on completion) |
| Options tab | [x] | thread control + font size |

## Options (jNormaliz Options tab)

| jNormaliz | Status | Notes |
|---|---|---|
| Output file options (.out/.gen/.inv/.typ/.cst, triangulation, Stanley) | [-] | in-process; results (incl. triangulation/Stanley side files) are rendered directly in the Output pane, no project files |
| Ignore in-file options | [ ] | OptionsHandler flag |
| Control parallel threads | [x] | Options tab spinbox (set_thread_limit) |
| Font size | [x] | Options tab spinbox |
| NmzIntegrate (Ehrhart series, quasipolynomial leading coeff, Lebesgue integral) | [x] | CoCoALib linked in-process; Integral / weighted Ehrhart series exposed as goals |

## Status line

| jNormaliz | Status | Notes |
|---|---|---|
| Elapsed time | [x] | timer in the status bar |
| Physical memory gauge | [x] | process RSS in the status bar (Windows/Linux) |
| Running indicator | [x] | Computing/Stopping/Ready status + Stop button |

## Help menu

| jNormaliz | Status | Notes |
|---|---|---|
| Help | [x] | usage dialog |
| Open Normaliz manual | [x] | opens the online manual PDF |
| Open Normaliz website | [x] | opens the Normaliz GitHub |
| Mathematical background | [x] | dialog with a short description and links |
| About | [x] | about box |

## Computation goals

jNormaliz drives these through the mode box; we expose them as checkboxes.
27 goals are offered as checkboxes, grouped as in the manual (a convenience subset). Any of libnormaliz's
~150 ConeProperties can also be requested by typing its name in the .in editor,
exactly like the CLI; the full Normaliz output (all computed properties,
including side files like the triangulation) is shown.

| Goal | Status | Notes |
|---|---|---|
| Hilbert basis, extreme rays, support hyperplanes | [x] | matrices |
| Module generators, degree-1 elements, maximal subspace | [x] | matrices |
| Hilbert series, Ehrhart series | [x] | series |
| Multiplicity, volume, lattice points, triangulation size | [x] | scalars |
| Class group, grading, dehomogenization | [x] | vectors |
| Rank, embedding dim, recession rank | [x] | scalars |
| Is pointed / Gorenstein / deg-1 extreme rays | [x] | boolean tests |
| Automorphism groups | [x] | nauty enabled; group order + generating permutations |
| Algebraic polyhedra (renf) | [x] | e-antic; number_field input auto-dispatches to Cone<renf_elem_class> in the GUI and computes the geometric goals (volume, support hyperplanes, extreme rays, ...); verified on the dodecahedron over Q(sqrt5) |
| Integrals / weighted Ehrhart | [x] | CoCoALib enabled; Integral / virtual multiplicity / weighted Ehrhart series goals (needs a polynomial in the input); verified integral of x1*x2*x3 over the standard simplex = 1/120 |

## Beyond jNormaliz (what jNormaliz did not cover)

| Item | Status | Notes |
|---|---|---|
| In-process engine (no .in/.out round-trip) | [x] | Cone in process; rendering uses a private per-run temp dir, removed automatically |
| Cross-platform native installers | [x] | CI: setup.exe / AppImage / dmg |
| Backend selector Local / Cloud | [~] | Local done; Cloud (distributed) is WIP |
| Structured, typed result views (tables) | [ ] | QTableView for matrices |
| Visualization (2D/3D cones, lattice points, triangulation) | [ ] | research pillar |
| Observability (live progress, partial results) | [ ] | research pillar |
| Autotuning (automatic algorithm/mode/threads) | [ ] | research pillar |
| Provenance / reproducibility records | [ ] | research pillar |

## Summary

Parity: essentially complete. Done - the full File menu (New/Open/Close/Save/Save
As/Print/Exit), Edit menu, Run/Stop, the toolbar (algorithm/mode/precision), the
Help menu (help/website/manual/math background/About), the Output/Console/Options
tabs (thread control, font size), 25 checkbox goals plus every ConeProperty by
name in the editor, the NmzIntegrate goals in-process (CoCoALib), algebraic
polyhedra (e-antic), automorphism groups (nauty), and the status line (elapsed
time, memory gauge). Not applicable by design: output-file options (results are
rendered in the app, from a private temp dir cleaned per run). Refinements left:
Ignore-in-file options and the live-streaming Console (the log is shown on
completion). Beyond jNormaliz: in-process engine, installers and the Local
backend are done; visualization, observability, autotuning and provenance are
the research pillars.
