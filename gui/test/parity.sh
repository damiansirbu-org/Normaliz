#!/usr/bin/env bash
# GUI-vs-engine parity test, run in CI on every platform and locally.
#
#   gui/test/parity.sh <normaliz-gui> [normaliz-cli]
#
# Each case is a .in file (gui/test/cases/ or example/) plus an optional goal
# appended to it and optional normaliz flags. The GUI computes it headlessly
# through the same worker as the Run action (`--run <in> <out> [flags]`), and its
# main output (the .out part, before the side files) must equal
#   - gui/test/expected/<case>.out, the reference written by the CLI, and
#   - the CLI's own .out from this build, when a CLI is given.
# "note" cases are not fully computable: the GUI prefixes a note, which is
# dropped before comparing. With SHOTS=<dir>, screenshots of the four tabs and
# of a real run are taken too. REGEN=1 rewrites the references from the CLI.
# Exit status: the number of failed cases (0 = all pass).
set -u
here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
repo="$(cd "$here/../.." && pwd)"
gui="$1"
cli="${2:-}"
out="${PARITY_OUT:-$(mktemp -d)}"
mkdir -p "$out"

# Native Windows programs need Windows paths; elsewhere paths pass unchanged.
# Decided by the system the script runs on: under WSL a Windows cygpath.exe is
# reachable through the Windows PATH and would turn Linux paths into C:\...
native() {
    case "$(uname -s)" in
        MINGW*|MSYS*|CYGWIN*) cygpath -w "$1" ;;
        *) printf '%s' "$1" ;;
    esac
}
# Compare text, ignoring CR and leading / trailing empty lines. Plain awk: the
# same on GNU and BSD (macOS) systems, where a GNU sed script came out empty.
norm() {
    tr -d '\r' < "$1" | awk '/./ { s = 1 } s { b[++n] = $0 }
        END { while (n > 0 && b[n] == "") n--; for (i = 1; i <= n; i++) print b[i] }'
}

pass=0; fail=0
# name  source  goal-to-append  expect(eq|note)  flags
run_case() {
    local name="$1" src="$2" goal="$3" expect="$4" flags="$5"
    local base="$out/$name"
    cp "$src" "$base.in"
    [ -n "$goal" ] && printf '\n%s\n' "$goal" >> "$base.in"
    # shellcheck disable=SC2086
    "$gui" --run "$(native "$base.in")" "$(native "$base.gui.txt")" $flags >/dev/null 2>&1
    awk '/^==================== additional output/{exit} {print}' "$base.gui.txt" > "$base.gui.main" 2>/dev/null
    if [ "$expect" = note ]; then
        sed -i.bak '1,/^Showing the available results\.$/d' "$base.gui.main"
    fi
    norm "$base.gui.main" > "$base.gui.norm"
    if [ -n "$cli" ]; then
        # shellcheck disable=SC2086
        "$cli" $flags "$(native "$base.in")" >/dev/null 2>&1
        if [ "${REGEN:-0}" = 1 ]; then cp "$base.out" "$here/expected/$name.out"; fi
    fi
    local verdict=PASS why=""
    if [ ! -f "$here/expected/$name.out" ]; then
        verdict=FAIL; why="no reference expected/$name.out (REGEN=1 with a CLI writes it)"
    elif [ ! -s "$base.gui.norm" ]; then
        verdict=FAIL; why="GUI produced no output"
    elif ! diff -q <(norm "$here/expected/$name.out") "$base.gui.norm" >/dev/null 2>&1; then
        verdict=FAIL; why="differs from expected/$name.out"
    elif [ -n "$cli" ] && ! diff -q <(norm "$base.out") "$base.gui.norm" >/dev/null 2>&1; then
        verdict=FAIL; why="differs from this build's CLI"
    fi
    if [ "$verdict" = PASS ]; then
        pass=$((pass + 1)); printf 'PASS  %-20s %s\n' "$name" "$flags"
    else
        fail=$((fail + 1)); printf 'FAIL  %-20s %s - %s\n' "$name" "$flags" "$why"
        diff <(norm "$here/expected/$name.out") "$base.gui.norm" | head -20
    fi
}

cases="$here/cases"
ex="$repo/example"
run_case 2cone             "$cases/2cone.in"             ""              eq   ""
run_case orthant_autom     "$cases/orthant_autom.in"     ""              eq   ""
run_case dodecahedron      "$ex/dodecahedron-v.in"       ""              eq   ""
run_case simplex_integral  "$cases/simplex_integral.in"  ""              eq   ""
run_case add_inequalities  "$cases/add_inequalities.in"  ""              eq   ""
run_case triangulation     "$cases/triangulation.in"     ""              eq   ""
run_case hilbseries_nograd "$cases/hilbseries_nograd.in" ""              note ""
run_case 3x3magic_DM       "$ex/3x3magic.in"             "DefaultMode"   eq   ""
run_case 5x5_DM            "$ex/5x5.in"                  "DefaultMode"   eq   ""
run_case rational_DM       "$ex/rational.in"             "DefaultMode"   eq   ""
run_case 3x3magic_HS       "$ex/3x3magic.in"             "HilbertSeries" eq   ""
run_case 3x3magic_HB       "$ex/3x3magic.in"             "HilbertBasis"  eq   ""
# Options: every control is a normaliz flag; no goal -> the engine's DefaultMode.
run_case 2cone_nogoal      "$cases/2cone_nogoal.in"      ""              eq   ""
run_case 3x3magic_nogoal   "$ex/3x3magic.in"             ""              eq   ""
run_case 3x3magic_dual     "$ex/3x3magic.in"             ""              eq   "-d"
run_case polytope_proj      "$ex/polytope.in"             "LatticePoints" eq   "-j"
run_case polytope_float     "$ex/polytope.in"             "LatticePoints" eq   "-J"
run_case polytope_approx    "$ex/polytope.in"             "LatticePoints" eq   "-r"
run_case polytope_primal    "$ex/polytope.in"             "LatticePoints" eq   "-P"
run_case 3x3magic_descent  "$ex/3x3magic.in"             "Multiplicity"  eq   "-F"
run_case 3x3magic_signed   "$ex/3x3magic.in"             "Multiplicity"  eq   "--SignedDec"
run_case 3x3magic_bottom   "$ex/3x3magic.in"             "HilbertBasis"  eq   "-b"
run_case 3x3magic_keep     "$ex/3x3magic.in"             "HilbertBasis"  eq   "-k"
run_case rational_ignore   "$ex/rational.in"             ""              eq   "-i --HilbertBasis"
run_case 3x3magic_BigInt   "$ex/3x3magic.in"             "HilbertSeries" eq   "-B"
run_case 3x3magic_allfiles "$ex/3x3magic.in"             "HilbertBasis"  eq   "-a"

# Refused combinations: the Run action names the pairs the engine rejects.
# `--conflicts <out> [flags]` writes them one per line; joined here with ";".
cpass=0; cfail=0
# name  expected-pairs  flags
conflict_case() {
    local name="$1" expect="$2" flags="$3"
    local file="$out/$name.conflicts" got
    rm -f "$file"
    # shellcheck disable=SC2086
    "$gui" --conflicts "$(native "$file")" $flags >/dev/null 2>&1
    if [ ! -f "$file" ]; then
        cfail=$((cfail + 1)); printf 'FAIL  %-20s %s - no output\n' "$name" "$flags"
        return
    fi
    got="$(tr -d '\r' < "$file" | paste -sd ';' -)"
    if [ "$got" = "$expect" ]; then
        cpass=$((cpass + 1)); printf 'PASS  %-20s %s\n' "$name" "$flags"
    else
        cfail=$((cfail + 1)); printf 'FAIL  %-20s %s - named "%s", expected "%s"\n' "$name" "$flags" "$got" "$expect"
    fi
}
conflict_case c_bottom_keep   "--BottomDecomposition --KeepOrder"   "--BottomDecomposition --KeepOrder"
conflict_case c_dual_primal   "--DualMode --PrimalMode"             "--DualMode --PrimalMode"
conflict_case c_descent_symm  "--Descent --Symmetrize"              "--Descent --Symmetrize"
conflict_case c_descent_sign  "--Descent --SignedDec"               "--Descent --SignedDec"
conflict_case c_proj_float    "--Projection --ProjectionFloat"      "--Projection --ProjectionFloat"
conflict_case c_symm_nosymm   "--Symmetrize --NoSymmetrization"     "--Symmetrize --NoSymmetrization"
conflict_case c_among_others  "--BottomDecomposition --KeepOrder"   "--HilbertBasis --DualMode --BottomDecomposition --BigInt --KeepOrder -a"
conflict_case c_three_algos   "--DualMode --PrimalMode;--DualMode --Projection;--PrimalMode --Projection" "--DualMode --PrimalMode --Projection"
conflict_case c_valid         ""                                    "--DualMode --KeepOrder --HilbertBasis"

if [ -n "${SHOTS:-}" ]; then
    mkdir -p "$SHOTS"
    i=0
    for tab in input output console options; do
        "$gui" --shot "$(native "$SHOTS/$i-$tab.png")" "$i" >/dev/null 2>&1 || echo "screenshot $tab failed"
        i=$((i + 1))
    done
    cp "$ex/3x3magic.in" "$out/demo.in"
    printf '\nHilbertSeries\n' >> "$out/demo.in"
    "$gui" --demo "$(native "$out/demo.in")" "$(native "$SHOTS/4-run-result.png")" >/dev/null 2>&1 \
        || echo "screenshot of a run failed"
    ls "$SHOTS"
fi

echo "-----"
echo "PASS=$pass FAIL=$fail (results in $out)"
echo "CONFLICTS PASS=$cpass FAIL=$cfail"
exit "$((fail + cfail))"
