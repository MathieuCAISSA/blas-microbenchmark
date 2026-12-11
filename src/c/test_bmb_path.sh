#!/bin/sh
# The path the calls took (#370), where the backend has more than one:
# Kokkos Kernels' own kernels, or the library its TPL hands them to. The
# same in the table, the CSV and the JSON; the path the calls took, not
# the build's: a TPL hands zher with a row-major matrix back to the
# kernel. Watched on a call outside the timing, none added. Under
# --star, the instances' calls. BMB_KOKKOS_NATIVE=1 (#380): the kernel;
# another value than 0 or 1 refused before anything is printed (#415). A
# Kokkos Tools library keeps seeing the regions, watched or not (#415).
# Nothing for a backend with one path.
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

# BMB_KOKKOS_NATIVE=1 (#380): Kokkos Kernels' own kernels, the TPL's
# calls included, and the variable recorded with the run. Where configure
# found the dispatch classes of another shape, refused, said so.
if grep -q '^#define BMB_KOKKOS_IMPL 1$' "$config"; then
    for r in level1/double/bmb_ddot level3/double/bmb_dgemm level3/complex16/bmb_zgemm; do
        case $r in level1/*) size="-v 8" ;; *) size="-m 8 -L col" ;; esac
        # shellcheck disable=SC2086 # the size option and its value
        p=$(BMB_KOKKOS_NATIVE=1 path "$r" $size)
        test "$p" = native || fail "BMB_KOKKOS_NATIVE=1 ${r##*/}: '$p' recorded, the kernel forced"
    done
    grep -q '^# environment: .*BMB_KOKKOS_NATIVE=1' "$T/p.txt" ||
        fail "BMB_KOKKOS_NATIVE=1 not recorded: $(grep '^# environment' "$T/p.txt")"
    p=$(BMB_KOKKOS_NATIVE=0 path level1/double/bmb_ddot -v 8)
    test "$p" = "$via" || fail "BMB_KOKKOS_NATIVE=0: '$p' recorded, '$via' expected"
    echo "ok   BMB_KOKKOS_NATIVE=1: native for ddot, dgemm and zgemm, recorded; =0 the build's"
else
    if BMB_KOKKOS_NATIVE=1 level1/double/bmb_ddot -x 0 -i 1 -w 0 -v 8 >"$T/native.out" 2>"$T/native.err"; then
        fail "BMB_KOKKOS_NATIVE=1 taken, where configure found no dispatch class to call"
    fi
    grep -q 'BMB_KOKKOS_NATIVE=1: ' "$T/native.err" || fail "BMB_KOKKOS_NATIVE=1 refused unsaid: $(cat "$T/native.err")"
    test ! -s "$T/native.out" || fail "BMB_KOKKOS_NATIVE=1 refused after printing: $(cat "$T/native.out")"
    echo "ok   BMB_KOKKOS_NATIVE=1 refused, said so, before anything printed: no dispatch class of the shape called"
fi
for v in yes true 2; do
    rc=0
    BMB_KOKKOS_NATIVE=$v level1/double/bmb_ddot -x 0 -i 1 -w 0 -v 8 >"$T/value.out" 2>"$T/value.err" || rc=$?
    test "$rc" -eq 1 || fail "BMB_KOKKOS_NATIVE=$v: exit $rc, not 1"
    grep -q "^BMB_KOKKOS_NATIVE=\"$v\": 1 runs" "$T/value.err" || fail "BMB_KOKKOS_NATIVE=$v refused unsaid: $(cat "$T/value.err")"
    test ! -s "$T/value.out" || fail "BMB_KOKKOS_NATIVE=$v refused after printing: $(cat "$T/value.out")"
done
echo "ok   BMB_KOKKOS_NATIVE=yes, true or 2 refused, said so, before anything printed"
# Set and empty (#421): as unset, the build's path.
p=$(BMB_KOKKOS_NATIVE='' path level1/double/bmb_ddot -v 8)
test "$p" = "$via" || fail "BMB_KOKKOS_NATIVE empty: '$p' recorded, '$via' expected"
echo "ok   BMB_KOKKOS_NATIVE empty: the build's path, $p"

# A profiler loaded with KOKKOS_TOOLS_LIBS: the regions of the watched
# call passed on to it, and its callbacks given back for the timed ones.
# It counts the KokkosBlas regions: one or none, it lost them.
test -f libbmb_kokkos_tool.so || fail "no libbmb_kokkos_tool.so"
KOKKOS_TOOLS_LIBS=$(pwd)/libbmb_kokkos_tool.so level1/double/bmb_ddot -x 0 -i 3 -w 0 -v 8 -b 1 >/dev/null 2>"$T/tool.err" ||
    fail "under a Kokkos Tools library: $(cat "$T/tool.err")"
n=$(sed -n 's/^bmb_kokkos_tool: \([0-9]*\) KokkosBlas regions$/\1/p' "$T/tool.err")
test -n "$n" || fail "the Kokkos Tools library was not loaded, or did not finalize: $(cat "$T/tool.err")"
test "$n" -ge 4 || fail "the Kokkos Tools library saw $n KokkosBlas regions, not the checked call and the 3 timed ones"
echo "ok   a Kokkos Tools library sees every call: $n KokkosBlas regions, watched or not"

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
