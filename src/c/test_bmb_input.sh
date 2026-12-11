#!/bin/sh
# --input (#336) on real benchmarks, with tiny files written here: every
# benchmark given each operand it reads from a file, row- and
# column-major, checked by --verify, which still catches a wrong result
# (BMB_VERIFY_CORRUPT); a result known beforehand (ddot of 1, 2, 3 and
# 4, 5, 6 is 32), from Matrix Market files and from NumPy ones; two
# sets, two points, their sizes the files'; a band matrix's K read from
# it; the files recorded, with their SHA-256, in the text, the CSV and
# the JSON; every refusal made before anything is measured: sizes asked
# for besides, files that disagree, an operand the routine does not have,
# a file that is not there, a sparse one, complex values for a real
# routine, more values than half the memory holds.
set -e
# bmb_missing, bmb_known_wrong (test_helper.sh).
. "${srcdir:-.}/test_helper.sh"

T=inputtest.d

fail() {
    echo "FAIL: $*"
    exit 1
}

rm -rf "$T"
mkdir "$T"

# mtx <file> <rows> <columns> <kind> [complex]: a dense Matrix Market file
# of values that depend on the element only. kind: any, values in
# [-0.5, 0.5); dominant, the diagonal 8, a triangular solve then well
# conditioned; band, dominant within one of the diagonal, zero beyond.
mtx() {
    awk -v r="$2" -v c="$3" -v kind="$4" -v cplx="${5:-}" 'BEGIN {
        printf "%%%%MatrixMarket matrix array %s general\n%d %d\n", cplx ? "complex" : "real", r, c
        for (j = 0; j < c; j++) {
            for (i = 0; i < r; i++) {
                v = ((i * 7 + j * 13) % 17) / 17 - 0.5
                if (kind != "any" && i == j) v = 8
                if (kind == "band" && (i - j > 1 || j - i > 1)) v = 0
                if (cplx) printf "%.17g %.17g\n", v, ((i * 5 + j * 3) % 11) / 11 - 0.5
                else printf "%.17g\n", v
            }
        }
    }' >"$T/$1"
}

for z in "" z; do
    c=${z:+1}
    for n in 3 4 5; do
        mtx "${z}v$n.mtx" "$n" 1 any $c
        mtx "${z}s$n.mtx" "$n" "$n" dominant $c
    done
    for rc in 34 35 43 45 53 54; do
        mtx "${z}m$rc.mtx" "${rc%?}" "${rc#?}" any $c
    done
done
mtx band5.mtx 5 5 band

# The operands each family reads, at the default arguments: M 3, N 4,
# K 5, or N 5 for a square matrix.
inputs() {
    case $1 in
        asum | copy | nrm2 | iamax | scal) echo "X=v5" ;;
        dot | dotc | dotu | swap | axpy | axpby | rot) echo "X=v5 Y=v5" ;;
        gemv) echo "A=m34 X=v4" ;;
        ger | gerc | geru) echo "A=m34 X=v3 Y=v4" ;;
        symv | hemv | syr | her | spmv | tpsv | trsv | trmv) echo "A=s5 X=v5" ;;
        syr2 | her2) echo "A=s5 X=v5 Y=v5" ;;
        gbmv | tbsv) echo "A=band5 X=v5" ;;
        gemm | sbgemm) echo "A=m35 B=m54" ;;
        gemmt) echo "A=m35 B=m53" ;;
        symm | hemm | trmm | trsm) echo "A=s3 B=m34" ;;
        syrk | herk) echo "A=m35" ;;
        syr2k | her2k) echo "A=m35 B=m35" ;;
        *) return 1 ;;
    esac
}

n=0
for b in level1/*/bmb_* level2/*/bmb_* level3/*/bmb_*; do
    case $b in *.*) continue ;; esac
    test -x "$b" || continue
    r=${b##*/bmb_}
    known=$(bmb_known_wrong "$b" "$r")
    if bmb_missing "$r" || { [ -n "$known" ] && [ "${known#maybe }" = "$known" ]; }; then
        n=$((n + 1))
        continue
    fi
    family=$(awk -v r="$r" '!/^#/ && $1 == r { print $5 }' "${srcdir:-.}/routines.txt")
    case $b in */complex*) z=z ;; *) z= ;; esac
    # The band matrix is real only: gbmv and tbsv are.
    args=
    for op in $(inputs "$family") ; do
        f=${op#*=}
        [ "$f" = band5 ] || f=$z$f
        args="$args --input ${op%%=*}=$T/$f.mtx"
    done
    [ -n "$args" ] || fail "$r: no operands in this test for family $family"
    for layout in row col; do
        # shellcheck disable=SC2086 # the --input options
        "$b" -x 0 -w 0 -i 1 -c -L "$layout" $args >"$T/out" 2>"$T/err" \
            || fail "$r -L $layout$args: $(cat "$T/err")"
        grep -q "^# input set 0: " "$T/out" || fail "$r: the files not recorded in the text"
    done
    status=0
    # shellcheck disable=SC2086
    BMB_VERIFY_CORRUPT=1 "$b" -x 0 -w 0 -i 1 -c $args >/dev/null 2>"$T/err" || status=$?
    [ "$status" -eq 2 ] || fail "$r$args: a corrupted result not caught (exit $status)"
    n=$((n + 1))
done
test "$n" -eq "$(grep -c '^[a-z]' "${srcdir:-.}/routines.txt")" || fail "$n benchmarks found, not the routines of routines.txt"
echo "ok   all $n benchmarks checked on operands read from files in both layouts, a corrupted result caught"

# The cases below run these routines. A backend without one of them
# (#367) stops here, its own benchmarks checked above; the other
# backends' builds run the rest.
for r in ddot sdot cdotu zdotu idamax dgemm dgemv dgbmv dsyrk dtrsm dsymm dsymv dspmv dtpsv dtbsv; do
    if bmb_missing "$r"; then
        rm -rf "$T"
        echo "ok   this build's backend has no $r: the cases that run it are left to the others"
        echo "all checks passed"
        exit 0
    fi
done

# The shapes --trans and --side change, and the triangle --uplo picks.
for layout in row col; do
    while read -r b opts; do
        # shellcheck disable=SC2086 # the options
        "$b" -x 0 -w 0 -i 1 -c -L "$layout" $opts >"$T/out" 2>"$T/err" || fail "$b -L $layout $opts: $(cat "$T/err")"
        status=0
        # shellcheck disable=SC2086
        BMB_VERIFY_CORRUPT=1 "$b" -x 0 -w 0 -i 1 -c -L "$layout" $opts >/dev/null 2>&1 || status=$?
        [ "$status" -eq 2 ] || fail "$b -L $layout $opts: a corrupted result not caught (exit $status)"
    done <<EOF
level3/double/bmb_dgemm --trans TN --input A=$T/m53.mtx --input B=$T/m54.mtx
level3/double/bmb_dgemm --trans NT --input A=$T/m35.mtx --input B=$T/m45.mtx
level2/double/bmb_dgemv --trans T --input A=$T/m34.mtx --input X=$T/v3.mtx
level3/double/bmb_dsyrk --trans T --input A=$T/m53.mtx
level3/double/bmb_dtrsm --side R --uplo L --input A=$T/s4.mtx --input B=$T/m34.mtx
level3/double/bmb_dsymm --side R --input A=$T/s4.mtx --input B=$T/m34.mtx
level2/double/bmb_dspmv --uplo L --input A=$T/s5.mtx --input X=$T/v5.mtx
level2/double/bmb_dtpsv --uplo L --input A=$T/s5.mtx --input X=$T/v5.mtx
level2/double/bmb_dtbsv --uplo L --input A=$T/band5.mtx --input X=$T/v5.mtx
EOF
done
echo "ok   --trans, --side and --uplo: the shapes and the triangle they choose"

# A result known beforehand, from the message of a check made to fail:
# ddot of 1, 2, 3 and 4, 5, 6 is 32.
printf '%%%%MatrixMarket matrix array real general\n3 1\n1\n2\n3\n' >"$T/x.mtx"
printf '%%%%MatrixMarket matrix array integer general\n1 3\n4 5 6\n' >"$T/y.mtx"
known() {
    status=0
    BMB_VERIFY_CORRUPT=1 "$@" -x 0 -w 0 -i 1 >/dev/null 2>"$T/err" || status=$?
    [ "$status" -eq 2 ] && grep -q "where 32 was expected" "$T/err" \
        || fail "$*: not 32 expected: $(cat "$T/err")"
}
known level1/double/bmb_ddot --input X="$T/x.mtx" --input Y="$T/y.mtx"
echo "ok   ddot of a .mtx column and an integer .mtx row: 32"

# The same in NumPy files: a header of 128 bytes, then the values,
# little-endian; float64 for x, float32 for y.
npy() {
    printf '\223NUMPY\001\000\166\000' >"$T/$1"
    printf "%-117s\n" "{'descr': '$2', 'fortran_order': False, 'shape': (3,), }" >>"$T/$1"
    # shellcheck disable=SC2059 # the bytes, as octal escapes
    printf "$3" >>"$T/$1"
}
npy x.npy '<f8' '\0\0\0\0\0\0\360\077\0\0\0\0\0\0\0\100\0\0\0\0\0\0\010\100'
npy y.npy '<f4' '\0\0\200\100\0\0\240\100\0\0\300\100'
test "$(wc -c <"$T/x.npy")" -eq 152 || fail "x.npy is $(wc -c <"$T/x.npy") bytes, not 152"
known level1/double/bmb_ddot --input X="$T/x.npy" --input Y="$T/y.npy"
known level1/single/bmb_sdot --input X="$T/x.npy" --input Y="$T/y.mtx"
grep -q "x.npy's float64 values are rounded to the routine's single precision" "$T/err" \
    || fail "sdot: float64 values rounded without a word: $(cat "$T/err")"
# Into sbgemm, where the library has it (#425): float32 rounded to bfloat16.
if ! bmb_missing sbgemm; then
    printf '%%%%MatrixMarket matrix array real general\n1 1\n4\n' >"$T/one.mtx"
    level3/single/bmb_sbgemm -x 0 -w 0 -i 1 --input A="$T/y.npy" --input B="$T/one.mtx" >"$T/out" 2>"$T/err" ||
        fail "sbgemm of a float32 .npy: $(cat "$T/err")"
    grep -q "y.npy's float32 values are rounded to the routine's bfloat16" "$T/err" \
        || fail "sbgemm: float32 values rounded without a word: $(cat "$T/err")"
fi
echo "ok   ddot of a float64 and a float32 .npy: 32; float64 into sdot, float32 into sbgemm, said to be rounded"

# complex64, three zeros: its type in the input line.
npy c.npy '<c8' '\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0'
level1/complex/bmb_cdotu -x 0 -w 0 -i 1 --input "X=$T/c.npy" --input "Y=$T/c.npy" >"$T/out" 2>"$T/err" \
    || fail "cdotu of a complex64 .npy: $(cat "$T/err")"
grep -q "^# input set 0: X=.*c.npy (3 x 1, complex64, sha256 [0-9a-f]\{64\})" "$T/out" \
    || fail "cdotu: the complex64 file not described as such: $(grep '^# input' "$T/out")"
npy z.npy '<c16' '\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0'
level1/complex16/bmb_zdotu -x 0 -w 0 -i 1 --input "X=$T/z.npy" --input "Y=$T/z.npy" >"$T/out" 2>"$T/err" \
    || fail "zdotu of a complex128 .npy: $(cat "$T/err")"
grep -q "^# input set 0: X=.*z.npy (3 x 1, complex128, " "$T/out" \
    || fail "zdotu: the complex128 file not described as such: $(grep '^# input' "$T/out")"
echo "ok   a complex64 .npy into cdotu, a complex128 one into zdotu, each said to be so"

# One element: a vector of one, given as a 1 x 1 matrix.
printf '%%%%MatrixMarket matrix array real general\n1 1\n4\n' >"$T/one.mtx"
level1/double/bmb_ddot -x 0 -w 0 -i 1 --input "X=$T/one.mtx" --input "Y=$T/one.mtx" >"$T/out" 2>"$T/err" \
    || fail "ddot of 1 x 1 files: $(cat "$T/err")"
awk '$1 == 1 && $2 == 1 { ok = 1 } END { exit !ok }' "$T/out" || fail "ddot of 1 x 1 files: not size 1: $(cat "$T/out")"
echo "ok   a 1 x 1 file, a vector of one"

# Two sets, a point each, their sizes the files'; recorded in the three
# outputs, each point with its set, each file with its SHA-256.
level3/double/bmb_dgemm -x 0 -w 0 -i 1 --input "A=$T/m35.mtx,$T/m34.mtx" --input "B=$T/m54.mtx,$T/none.mtx" \
    -o "$T/two.json" >"$T/out" 2>"$T/err" && fail "dgemm: none.mtx does not exist, and the run went on"
grep -q "none.mtx cannot be opened" "$T/err" || fail "dgemm: a missing file not named: $(cat "$T/err")"
for f in json csv; do
    level3/double/bmb_dgemm -x 0 -w 0 -i 1 --input "A=$T/m35.mtx,$T/m34.mtx" --input "b=$T/m54.mtx,$T/m45.mtx" \
        -o "$T/two.$f" >"$T/out" 2>"$T/err" || fail "dgemm, two sets: $(cat "$T/err")"
done
awk '$1 == 1 && $2 == 3 && $3 == 4 && $4 == 5 && $NF == 0 { a = 1 }
     $1 == 1 && $2 == 3 && $3 == 5 && $4 == 4 && $NF == 1 { b = 1 } END { exit !(a && b) }' "$T/out" \
    || fail "dgemm, two sets: not M 3, N 4, K 5 then M 3, N 5, K 4, sets 0 and 1: $(cat "$T/out")"
grep -q '^thread_count,.*,matrix_dim3_k,.*,set$' "$T/two.csv" || fail "dgemm: no set column in the CSV"
grep -q '^1,3,5,4,.*,1$' "$T/two.csv" || fail "dgemm: the CSV's second point not of set 1"
grep -q '^      "set": 1$' "$T/two.json" || fail "dgemm: no set in the JSON's results"
if command -v sha256sum >/dev/null 2>&1; then
    for f in m35 m34 m54 m45; do
        h=$(sha256sum "$T/$f.mtx" | cut -c1-64)
        grep -q "/$f.mtx (.*, text, sha256 $h)" "$T/out" || fail "$f.mtx: its SHA-256, $h, not in the text"
        grep -q "/$f.mtx\", \"sha256\": \"$h\", " "$T/two.json" || fail "$f.mtx: its SHA-256 not in the JSON"
    done
fi
grep -q '"B": {"file": ".*/m45.mtx", "sha256": "[0-9a-f]\{64\}", "rows": 4, "cols": 5, "type": "text"}' \
    "$T/two.json" || fail "dgemm: B of set 1 not in the JSON's inputs"
echo "ok   two sets, a point each, the sizes the files', recorded with their SHA-256"

# idamax on a file's tie: the first of the largest, as BLAS defines it.
printf '%%%%MatrixMarket matrix array real general\n4 1\n1\n-3\n3\n2\n' >"$T/tie.mtx"
level1/double/bmb_idamax -x 0 -w 0 -i 1 --input "X=$T/tie.mtx" >/dev/null 2>"$T/err" \
    || fail "idamax on 1, -3, 3, 2: $(cat "$T/err")"
echo "ok   idamax: a file's first largest element"

# A band matrix's K, from its nonzero elements: one diagonal either side.
level2/double/bmb_dgbmv -x 0 -w 0 -i 1 --input "A=$T/band5.mtx" --input "X=$T/v5.mtx" >"$T/out" 2>"$T/err" \
    || fail "dgbmv: $(cat "$T/err")"
awk '$1 == 1 && $2 == 5 && $3 == 1 { ok = 1 } END { exit !ok }' "$T/out" || fail "dgbmv: K not 1: $(cat "$T/out")"
echo "ok   a band matrix's K read from it"

# The refusals, each before anything is measured: nothing on stdout.
refused() {
    want=$1
    shift
    status=0
    "$@" >"$T/out" 2>"$T/err" || status=$?
    [ "$status" -eq 1 ] && grep -q -- "$want" "$T/err" && [ ! -s "$T/out" ] \
        || fail "$*: not refused before measuring, saying $want (exit $status): $(cat "$T/err")"
}
D=level1/double/bmb_ddot
refused "cannot be given with it" $D -v 3 --input "X=$T/x.mtx"
refused "cannot be given with it" level3/double/bmb_dgemm --batch-count 2 --input "A=$T/m35.mtx"
refused "X's file makes Vector size 3, and Y's 5" $D --input "X=$T/x.mtx" --input "Y=$T/v5.mtx"
refused "ddot has no operand A; a file can give X or Y" $D --input "A=$T/x.mtx"
refused "dger has no operand B; a file can give A, X or Y" level2/double/bmb_dger --input "B=$T/x.mtx"
refused "gives 2 files, and --input X 1" $D --input "X=$T/x.mtx" --input "Y=$T/y.mtx,$T/y.mtx"
refused "given twice" $D --input "X=$T/x.mtx" --input "x=$T/x.mtx"
refused "no file gives dgemm's Matrix dim2 (N): give B" level3/double/bmb_dgemm --input "A=$T/m35.mtx"
refused "dsymv's A is square" level2/double/bmb_dsymv --input "A=$T/m35.mtx"
refused "and ddot's X is a vector" $D --input "X=$T/m35.mtx"
refused "holds complex values, and ddot takes real ones" $D --input "X=$T/zv5.mtx"
printf '%%%%MatrixMarket matrix coordinate real general\n3 1 1\n1 1 1\n' >"$T/sparse.mtx"
refused "sparse matrix" $D --input "X=$T/sparse.mtx"
printf '%%%%MatrixMarket matrix array real general\n3 1\n1\nnan\n3\n' >"$T/nan.mtx"
refused "not a finite number: nan" $D --input "X=$T/nan.mtx"
# Two thousand million squared doubles: more than a 64-bit size counts
# in bytes, and not one of them read. Then two thousand million times a
# thousand, 16 TB: no machine's half memory. B after A: a file after one
# already past counting.
printf '%%%%MatrixMarket matrix array real general\n2000000000 2000000000\n' >"$T/huge.mtx"
refused "more doubles than this machine's sizes can count" level2/double/bmb_dgemv --input "A=$T/huge.mtx"
printf '%%%%MatrixMarket matrix array real general\n2000000000 1\n' >"$T/tall2.mtx"
refused "more doubles than this machine's sizes can count" level3/double/bmb_dgemm --input "A=$T/huge.mtx" \
    --input "B=$T/tall2.mtx"
printf '%%%%MatrixMarket matrix array real general\n2000000000 1000\n' >"$T/wide.mtx"
refused "more than half this machine's memory" level2/double/bmb_dgemv --input "A=$T/wide.mtx"
refused "zdotu takes complex ones" level1/complex16/bmb_zdotu --input "X=$T/v5.mtx"
refused "no file gives dgemm's Matrix dim1 (M): give A" level3/double/bmb_dgemm --input "B=$T/m54.mtx"
refused "A's file makes Matrix dim3 (K) 5, and B's 4" level3/double/bmb_dgemm --input "A=$T/m35.mtx" \
    --input "B=$T/m45.mtx"
# The same seen from A's columns (#425): B first.
refused "B's file makes Matrix dim3 (K) 5, and A's 4" level3/double/bmb_dgemm --input "B=$T/m54.mtx" \
    --input "A=$T/m34.mtx"
refused "no file gives dgbmv's Matrix dim2 (K): give A" level2/double/bmb_dgbmv --input "X=$T/v5.mtx"
# M at INT_MAX, padded by one: past the most --input takes, said so
# before the memory it would take.
printf '%%%%MatrixMarket matrix array real general\n2147483647 1\n' >"$T/tall.mtx"
refused "2147483647, with --ld-pad 1, is past 2147483647, the most --input takes" level2/double/bmb_dgemv --ld-pad 1 \
    --input "A=$T/tall.mtx"
echo "ok   every refusal before anything is measured"

rm -rf "$T"
