#!/bin/sh
# doc/dev/known-bugs.md and the code agree (#384): every upstream bug
# src/c/test_helper.sh and src/c/common/bmb_build.c cite (by its full
# reference, OpenMathLib/OpenBLAS#6214) has a row, and every row not
# marked "no longer" or "not declared" in "Declared in" is cited there.
# On a copy, a bug cited in the code alone, a row cited nowhere, and a row
# listed twice each fail it.
set -e

top=${srcdir:-.}
T=known-bugs-test.d

fail() {
    echo "FAIL: $*"
    exit 1
}

# check DIR: what is wrong between DIR's table and its code, or nothing.
check() {
    awk -F'|' '/^\| [A-Za-z0-9_.-]+\/[A-Za-z0-9_.-]+#[0-9]+ \|/ {
        ref = $2; gsub(/ /, "", ref)
        declared = $8
        print ref, (declared ~ /^ *(no longer|not declared)/ ? "gone" : "declared")
    }' "$1/doc/dev/known-bugs.md" >"$T/rows"
    cut -d' ' -f1 "$T/rows" | sort | uniq -d | sed 's/^/listed twice: /'
    grep -ohE '[A-Za-z0-9_.-]+/[A-Za-z0-9_.-]+#[0-9]+' "$1/src/c/test_helper.sh" \
        "$1/src/c/common/bmb_build.c" | sort -u >"$T/cited"
    while read -r ref; do
        grep -q "^$ref declared\$" "$T/rows" || echo "cited in the code, no row declaring it: $ref"
    done <"$T/cited"
    while read -r ref state; do
        if [ "$state" = declared ] && ! grep -qxF "$ref" "$T/cited"; then
            echo "a row declared, cited nowhere in the code: $ref"
        fi
    done <"$T/rows"
}

rm -rf "$T"
mkdir -p "$T"
check "$top" >"$T/out"
test ! -s "$T/out" || fail "doc/dev/known-bugs.md and the code disagree: $(cat "$T/out")"
n=$(wc -l <"$T/rows")
test "$n" -gt 0 || fail "no row read from doc/dev/known-bugs.md"
echo "ok   $n known bugs, each with its row, each row cited"

# The check fails on what it is for, on a copy.
copy() {
    rm -rf "$T/c"
    mkdir -p "$T/c/doc/dev" "$T/c/src/c/common"
    # cat, not cp: a tarball's files are read-only (make distcheck), and
    # the copies are written to.
    cat "$top/doc/dev/known-bugs.md" >"$T/c/doc/dev/known-bugs.md"
    cat "$top/src/c/test_helper.sh" >"$T/c/src/c/test_helper.sh"
    cat "$top/src/c/common/bmb_build.c" >"$T/c/src/c/common/bmb_build.c"
}
copy
echo "# A new one (Example/Lib#1)." >>"$T/c/src/c/test_helper.sh"
check "$T/c" | grep -q 'no row declaring it: Example/Lib#1' || fail "a bug cited in the code alone passed"
copy
echo "| Example/Lib#2 | Lib | x | all | open | no | \`bmb_known_wrong\` | today |" >>"$T/c/doc/dev/known-bugs.md"
check "$T/c" | grep -q 'cited nowhere in the code: Example/Lib#2' || fail "a row cited nowhere passed"
copy
echo "| Example/Lib#3 | Lib | x | old | 1.0 | no | no longer (from 1.0) | today |" >>"$T/c/doc/dev/known-bugs.md"
echo "| Example/Lib#4 | Lib | x | all | open | no | not declared: a path | today |" >>"$T/c/doc/dev/known-bugs.md"
test -z "$(check "$T/c")" || fail "a row marked no longer or not declared was required in the code: $(check "$T/c")"
grep '^| kokkos/kokkos-kernels#3432 |' "$top/doc/dev/known-bugs.md" >>"$T/c/doc/dev/known-bugs.md"
check "$T/c" | grep -q 'listed twice: kokkos/kokkos-kernels#3432' || fail "a row listed twice passed"
echo "ok   a bug without a row, a row cited nowhere and a row listed twice are each caught; a row no longer or not declared is not required"

rm -rf "$T"
echo "all checks passed"
