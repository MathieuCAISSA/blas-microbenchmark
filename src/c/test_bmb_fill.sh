#!/bin/sh
# --fill (#335) on real benchmarks: every benchmark run with each fill,
# row- and column-major, and checked by --verify, which has to pass on
# random, subnormal and zero operands as it does on the pattern, and
# still catch a wrong result (BMB_VERIFY_CORRUPT) under each; the fill
# recorded in the text and the JSON, pattern when not given; a run with
# operands of another fill computes another result (the values did
# change), in every benchmark (sbgemm once kept its own, #352), the same
# one twice over (a fixed seed); an unknown fill refused. Tiny sizes
# only.
set -e
# bmb_missing: an extension this build's library does not have (#171).
. "${srcdir:-.}/test_helper.sh"

T=filltest.d

fail() {
    echo "FAIL: $*"
    exit 1
}

rm -rf "$T"
mkdir "$T"

# Every benchmark, each fill, both layouts, checked; a corrupted result
# caught under each; and the operands changed by the fill.
n=0
for b in level1/*/bmb_* level2/*/bmb_* level3/*/bmb_*; do
    case $b in *.*) continue ;; esac
    test -x "$b" || continue
    r=${b##*/bmb_}
    # An extension the library lacks; a call it is known to get wrong
    # (bmb_known_wrong), which test_bmb_verify.sh holds to its message.
    known=$(bmb_known_wrong "$b" "$r")
    if bmb_missing "$r" || { [ -n "$known" ] && [ "${known#maybe }" = "$known" ]; }; then
        n=$((n + 1))
        continue
    fi
    case $b in level1/*) size="-v 1001" ;; *) size="-m 37 -M 23" ;; esac
    for fill in pattern random subnormal zero; do
        for layout in row col; do
            # shellcheck disable=SC2086 # the size options
            "$b" -x 0 -w 0 -i 1 -c --fill "$fill" -L "$layout" $size >"$T/out" 2>"$T/err" \
                || fail "$r --fill $fill -L $layout: $(cat "$T/err")"
            grep -q "^# operands: $fill fill," "$T/out" || fail "$r --fill $fill: not recorded in the text"
        done
        status=0
        # shellcheck disable=SC2086
        BMB_VERIFY_CORRUPT=1 "$b" -x 0 -w 0 -i 1 -c --fill "$fill" $size >/dev/null 2>"$T/err" || status=$?
        [ "$status" -eq 2 ] || fail "$r --fill $fill: a corrupted result not caught (exit $status)"
        # The reference of the element the corruption altered, which the
        # operands make: another under random than under the pattern.
        sed -n 's/.* where \([^ ]*\) was expected.*/\1/p' "$T/err" >"$T/want.$fill"
    done
    # iamax's answer is the element its setup makes the largest, whatever
    # the fill.
    case $r in i?amax) ;; *)
        [ -s "$T/want.pattern" ] || fail "$r: no reference in its message: $(cat "$T/err")"
        cmp -s "$T/want.pattern" "$T/want.random" && fail "$r: the same result under --fill random as under the pattern, $(cat "$T/want.random")"
        ;;
    esac
    n=$((n + 1))
done
test "$n" -eq "$(grep -c '^[a-z]' "${srcdir:-.}/routines.txt")" || fail "$n benchmarks found, not the routines of routines.txt"
echo "ok   all $n benchmarks checked with each fill in both layouts, a corrupted result caught under each, random's operands not the pattern's"

# Recorded in the JSON, pattern when not given.
level1/double/bmb_ddot -x 0 -w 0 -i 1 -v 1024 -o "$T/default.json" >/dev/null 2>"$T/err" \
    || fail "ddot failed: $(cat "$T/err")"
grep -q '^    "fill": "pattern",$' "$T/default.json" || fail "ddot: the JSON does not say pattern"
level1/double/bmb_ddot -x 0 -w 0 -i 1 -v 1024 --fill subnormal -o "$T/sub.json" >/dev/null 2>"$T/err" \
    || fail "ddot --fill subnormal failed: $(cat "$T/err")"
grep -q '^    "fill": "subnormal",$' "$T/sub.json" || fail "ddot --fill subnormal: not in the JSON"
echo "ok   the fill in the JSON, pattern by default"

# The values change with the fill, and random's are the same from run to
# run: dgemm's verify message, made to fail, gives the reference of an
# element, computed from the operands. Where the backend gives dgemm
# (#367).
if ! bmb_missing dgemm; then
    element() {
        # Caught, exit 2; a run that passed has no element, and fails below.
        BMB_VERIFY_CORRUPT=1 level3/double/bmb_dgemm -x 0 -w 0 -i 1 -m 8 "$@" >/dev/null 2>"$T/wrong" && return 0
        sed -n 's/.* where \([^ ]*\) was expected.*/\1/p' "$T/wrong"
    }
    p=$(element --fill pattern)
    r1=$(element --fill random)
    r2=$(element --fill random)
    s=$(element --fill subnormal)
    [ -n "$p" ] && [ -n "$r1" ] && [ -n "$s" ] || fail "dgemm: no element in the messages ($p, $r1, $s)"
    [ "$p" != "$r1" ] || fail "dgemm: random gives the pattern's result, $p"
    [ "$r1" = "$r2" ] || fail "dgemm: random gives $r1, then $r2"
    awk -v s="$s" 'BEGIN { exit !(s != 0 && s < 1e-300 && s > -1e-300) }' </dev/null \
        || fail "dgemm --fill subnormal: an element of $s"
    echo "ok   dgemm: random's values differ from the pattern's and repeat; subnormal's are tiny"
fi

# Anything else, refused.
status=0
level1/double/bmb_ddot -x 0 -i 1 -v 1024 --fill gaussian >/dev/null 2>"$T/err" || status=$?
[ "$status" -eq 1 ] || fail "--fill gaussian: exit $status, not 1"
grep -q "Invalid value for --fill" "$T/err" || fail "--fill gaussian: $(cat "$T/err")"
echo "ok   an unknown fill refused"

rm -rf "$T"
