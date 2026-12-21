#!/usr/bin/env bash
# Bundle Qt (windeployqt) + every transitive MinGW DLL next to the exe so it runs
# standalone on Windows (double-click) without /mingw64/bin on PATH.
# Usage: win-deploy.sh <path-to-exe>
set -e
exe="$1"
dir="$(dirname "$exe")"
script_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"

# A missing/failing windeployqt must fail the deploy loudly, not produce a
# bundle without Qt (stdout is muted - windeployqt is chatty - stderr is not).
command -v windeployqt >/dev/null 2>&1 || { echo "win-deploy: windeployqt not found on PATH" >&2; exit 1; }
windeployqt --no-translations --no-compiler-runtime "$exe" >/dev/null

# e-antic runtime DLLs live in <repo>/local/bin, not /mingw64/bin, so the
# ldd/grep recursion below would miss them. Copy them in first; copy_deps then
# pulls their own /mingw64 dependencies (gmp, mpfr, libstdc++, ...).
for d in "$script_dir/../../local/bin"/libeantic*.dll; do
    [ -f "$d" ] && cp -f "$d" "$dir"/
done

cd "$dir"
# Dependencies are read from each file's import table (objdump -p: "DLL Name:"),
# not with ldd: ldd starts the program, which hung on Windows ARM, where the
# MSYS2 tools run emulated (run 50717358184). A name found in the active MSYS2
# environment's bin directory (/ucrt64, /clangarm64, /mingw64) is copied;
# system DLLs (KERNEL32, ...) are not there and are skipped.
env_bin="$(cygpath -u "${MINGW_PREFIX:-/mingw64}")/bin"
copy_deps() {
    objdump -p "$1" 2>/dev/null | sed -n 's/^[[:space:]]*DLL Name: //p' | tr -d '\r' | while read -r n; do
        if [ -f "$env_bin/$n" ] && [ ! -f "./$n" ]; then cp "$env_bin/$n" . && copy_deps "$n"; fi
    done
}

shopt -s nullglob
exe_name="$(basename "$exe")"
for f in "$exe_name" *.dll \
         platforms/*.dll styles/*.dll tls/*.dll \
         imageformats/*.dll networkinformation/*.dll generic/*.dll iconengines/*.dll; do
    [ -f "$f" ] && copy_deps "$f"
done
