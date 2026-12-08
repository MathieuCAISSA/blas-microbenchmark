#!/bin/sh
# The path the calls took (#370), where the backend has more than one:
# Kokkos Kernels' own kernels, or the library its TPL hands them to. The
# same in the table, the CSV and the JSON; the path the calls took, not
# the build's: a TPL hands zher with a row-major matrix back to the
# kernel. Watched on a call outside the timing, none added. Under
# --star, the instances' calls. Nothing for a backend with one path.
set -e

T=path-test.d

fail() {
    echo "FAIL: $*"
    exit 1
}

. "${srcdir:-.}/test_helper.sh"

config=${top_builddir:?top_builddir is not set}/config.h
has() {
    grep -q "^#define $1 1\$" "$config"
}

rm -rf "$T"
mkdir "$T"

# path <program> [options...]: what the table, the CSV and the JSON say,
# the three the same.
path() {
    p=$1
    shift
    "$p" -x 0 -i 1 -w 0 "$@" -o "$T/p.csv" >"$T/p.txt" || fail "$p $* failed"
    "$p" -x 0 -i 1 -w 0 "$@" -o "$T/p.json" >/dev/null || fail "$p $* -o p.json failed"
    t=$(sed -n 's/^# path: //p' "$T/p.txt")
    c=$(sed -n 's/^# path: //p' "$T/p.csv")
    j=$(sed -n 's/^  "path": "\(.*\)",$/\1/p' "$T/p.json")
    test "$t" = "$c" && test "$c" = "$j" || fail "$p $*: the table says '$t', the CSV '$c', the JSON '$j'"
    echo "$t"
}

if ! has BMB_BACKEND_KOKKOS_KERNELS; then
    p=$(path level1/double/bmb_ddot -v 8)
    test -z "$p" || fail "a path, '$p', recorded for a backend with one"
    echo "ok   no path recorded for a backend with one"
    rm -rf "$T"
    echo "all checks passed"
    exit 0
fi

# With a TPL, the version names it and the library behind it:
# "..., TPL BLAS (OpenBLAS 0.3.26)".
level1/double/bmb_ddot -V >"$T/v.txt" || fail "-V failed"
tpl=$(sed -n 's/^BLAS backend: .*, TPL [A-Za-z]* (\(.*\)))$/\1/p' "$T/v.txt")
if grep -q ', no TPL)$' "$T/v.txt"; then
    via=native
else
    test -n "$tpl" || fail "a TPL, and the version does not name its library: $(cat "$T/v.txt")"
    via="via $tpl"
fi

p=$(path level1/double/bmb_ddot -v 8)
test "$p" = "$via" || fail "ddot: '$p' recorded, '$via' expected"
echo "ok   ddot: $p, in the table, the CSV and the JSON"

p=$(path level3/double/bmb_dgemm -m 8 -L col)
test "$p" = "$via" || fail "dgemm: '$p' recorded, '$via' expected"
echo "ok   dgemm: $p"

# Watched on the first call outside the timing, and no call added for
# it: without --verify, the warm-up's; with no call outside the timing
# (-C -x 0 -w 0 -b 1), none, and no path said rather than a wrong one.
p=$(path level1/double/bmb_ddot -v 8 -C -x 1)
test "$p" = "$via" || fail "-C -x 1: '$p' recorded, '$via' expected, the warm-up call's"
p=$(path level1/double/bmb_ddot -v 8 -C)
test "$p" = "$via" || fail "-C: '$p' recorded, '$via' expected, the call the batch is chosen by"
p=$(path level1/double/bmb_ddot -v 8 -C -b 1)
test -z "$p" || fail "-C -x 0 -w 0 -b 1, no call outside the timing, and '$p' recorded"
echo "ok   without --verify, the warm-up's call watched; with no call outside the timing, no path"

# zher: BLAS's takes a column-major matrix only; a row-major one, the
# TPL hands back to the kernel, which is what ran.
if bmb_missing zher; then
    echo "SKIP: zher missing from this build"
else
    p=$(path level2/complex16/bmb_zher -m 8 -L col)
    test "$p" = "$via" || fail "zher, column-major: '$p' recorded, '$via' expected"
    p=$(path level2/complex16/bmb_zher -m 8 -L row)
    test "$p" = native || fail "zher, row-major: '$p' recorded, the kernel ran"
    echo "ok   zher: $via column-major, native row-major"
fi

# --star: the instances' calls, passed on with their rows.
if level1/double/bmb_ddot --star -t 1 -x 0 -i 1 -w 0 -v 8 >"$T/star.txt" 2>"$T/star.err"; then
    p=$(sed -n 's/^# path: //p' "$T/star.txt")
    test "$p" = "$via" || fail "--star: '$p' recorded, '$via' expected"
    echo "ok   --star: $p"
else
    grep -q -- '--star' "$T/star.err" || fail "--star failed: $(cat "$T/star.err")"
    echo "SKIP: --star cannot run here: $(cat "$T/star.err")"
fi

rm -rf "$T"
echo "all checks passed"
