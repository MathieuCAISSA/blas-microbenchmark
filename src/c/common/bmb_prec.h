#ifndef BMB_PREC_H
#define BMB_PREC_H

/* What a routine's precision changes in its source (#166): one source per
 * family of routines (bmb_gemm.c for sgemm, dgemm, cgemm and zgemm) is
 * compiled once per precision, with BMB_PREC_S, _D, _C or _Z defined,
 * which src/c/routines.sh writes into the level's Makefile.am from
 * src/c/routines.txt. Everything that differs between the precisions of a
 * family goes through what is here; what differs between families stays
 * in their source. */

/* config.h first: whether the build is ILP64 is in it, and a source
 * that did not include it would give a 64-bit library int dimensions
 * without a word (#172). */
#include <config.h>

#include <cblas.h>
#include <float.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "bmb_bench.h"
#include "bmb_verify.h"

/* bmb_int: the integer the library's CBLAS takes for a dimension, an
 * increment or a leading dimension (#172). In an ILP64 build (configure
 * --enable-ilp64, which defines BMB_ILP64) it is the library's own 64-bit
 * type, MKL_INT or OpenBLAS's blasint: they are long long and long, so
 * only the library's own makes a pointer to an array of them what the
 * batched calls read. Otherwise int, as every LP64 CBLAS takes. */
#if defined(BMB_ILP64) && defined(MKL_INT)
typedef MKL_INT bmb_int;
#elif defined(BMB_ILP64)
typedef blasint bmb_int;
#else
typedef int bmb_int;
#endif

/* Configure says the width; a bmb_int of another is a build that would
 * pass the library the wrong integers. */
#if !defined(BMB_BLAS_INT_BITS)
#error "config.h does not define BMB_BLAS_INT_BITS: run configure again"
#endif
_Static_assert(sizeof(bmb_int) * 8 == BMB_BLAS_INT_BITS,
               "bmb_int is not as wide as the integers the library takes");

/* bmb_real_t: the real type, of a real element or of each part of a
 * complex one, real part first, the layout of C99's complex types and of
 * every CBLAS. BMB_PARTS: the reals per element. BMB_ELEM_BYTES: an
 * element's size, as a number the preprocessor can compare: the parser's
 * ceiling covers 8 bytes (bmb_bench_matrix_bytes), so only a routine of
 * larger elements checks its leading dimensions for itself. BMB_R(x): the
 * literal x in the real type, so that a fill computes in that type, as
 * the one-precision sources did. BMB_CBLAS(f): the CBLAS function of
 * family f; BMB_ROUTINE(f): its name (both defined below). */
#if defined(BMB_PREC_S)
typedef float bmb_real_t;
#define BMB_COMPLEX 0
#define BMB_SINGLE 1
#define BMB_ELEM_BYTES 4
#define BMB_R(x) x##f
#define BMB_CBLAS_(f) cblas_s##f
#define BMB_ROUTINE_(f) "s" #f
#define BMB_CBLAS_REAL_(f) cblas_s##f
#define BMB_ROUTINE_REAL_(f) "s" #f
#define BMB_CBLAS_INDEX_(f) cblas_is##f
#define BMB_ROUTINE_INDEX_(f) "is" #f
#elif defined(BMB_PREC_D)
typedef double bmb_real_t;
#define BMB_COMPLEX 0
#define BMB_SINGLE 0
#define BMB_ELEM_BYTES 8
#define BMB_R(x) x
#define BMB_CBLAS_(f) cblas_d##f
#define BMB_ROUTINE_(f) "d" #f
#define BMB_CBLAS_REAL_(f) cblas_d##f
#define BMB_ROUTINE_REAL_(f) "d" #f
#define BMB_CBLAS_INDEX_(f) cblas_id##f
#define BMB_ROUTINE_INDEX_(f) "id" #f
#elif defined(BMB_PREC_C)
typedef float bmb_real_t;
#define BMB_COMPLEX 1
#define BMB_SINGLE 1
#define BMB_ELEM_BYTES 8
#define BMB_R(x) x##f
#define BMB_CBLAS_(f) cblas_c##f
#define BMB_ROUTINE_(f) "c" #f
#define BMB_CBLAS_REAL_(f) cblas_sc##f
#define BMB_ROUTINE_REAL_(f) "sc" #f
#define BMB_CBLAS_INDEX_(f) cblas_ic##f
#define BMB_ROUTINE_INDEX_(f) "ic" #f
#elif defined(BMB_PREC_Z)
typedef double bmb_real_t;
#define BMB_COMPLEX 1
#define BMB_SINGLE 0
#define BMB_ELEM_BYTES 16
#define BMB_R(x) x
#define BMB_CBLAS_(f) cblas_z##f
#define BMB_ROUTINE_(f) "z" #f
#define BMB_CBLAS_REAL_(f) cblas_dz##f
#define BMB_ROUTINE_REAL_(f) "dz" #f
#define BMB_CBLAS_INDEX_(f) cblas_iz##f
#define BMB_ROUTINE_INDEX_(f) "iz" #f
#else
#error "define one of BMB_PREC_S, BMB_PREC_D, BMB_PREC_C, BMB_PREC_Z"
#endif

#define BMB_PARTS (BMB_COMPLEX ? 2 : 1)

/* Through one more macro, so that a family's argument is expanded before
 * it is pasted: BMB_CBLAS(BMB_OP), with BMB_OP defined as symm or hemm. */
#define BMB_CBLAS(f) BMB_CBLAS_(f)
#define BMB_ROUTINE(f) BMB_ROUTINE_(f)
/* The same for the routines that return a real from a complex vector,
 * named for both precisions: scasum and dznrm2, where the real ones are
 * sasum and dnrm2. */
#define BMB_CBLAS_REAL(f) BMB_CBLAS_REAL_(f)
#define BMB_ROUTINE_REAL(f) BMB_ROUTINE_REAL_(f)
/* And for the ones that return an index, the i first: isamax, izamax. */
#define BMB_CBLAS_INDEX(f) BMB_CBLAS_INDEX_(f)
#define BMB_ROUTINE_INDEX(f) BMB_ROUTINE_INDEX_(f)

/* A scalar is stored as BMB_PARTS reals; BMB_SCALAR passes it as CBLAS
 * takes it: a real one by value, a complex one by its address. An array
 * is passed as void *, which converts to whatever pointer type a
 * library's cblas.h declares for it, complex or real. */
#if BMB_COMPLEX
#define BMB_SCALAR(s) ((const void *) (s))
#else
#define BMB_SCALAR(s) ((s)[0])
#endif

/* The CBLAS value of a routine's argument (#221), from the letter
 * bmb_bench_trans() and the others give; kept in an int, as the order is,
 * since the enums' names differ between libraries. BMB_TRANS_LETTERS: the
 * letters --trans takes in this precision, C only for a complex one.
 * Functions rather than expressions (#425): a routine passes some letters
 * only, and coverage counted the others' branches against each call. */
static inline int bmb_cblas_trans(char c)
{
    return c == 'N' ? CblasNoTrans : c == 'T' ? CblasTrans : CblasConjTrans;
}

static inline int bmb_cblas_uplo(char c)
{
    return c == 'U' ? CblasUpper : CblasLower;
}

static inline int bmb_cblas_side(char c)
{
    return c == 'L' ? CblasLeft : CblasRight;
}

static inline int bmb_cblas_diag(char c)
{
    return c == 'N' ? CblasNonUnit : CblasUnit;
}

#define BMB_CBLAS_TRANS(c) bmb_cblas_trans(c)
#define BMB_CBLAS_UPLO(c) bmb_cblas_uplo(c)
#define BMB_CBLAS_SIDE(c) bmb_cblas_side(c)
#define BMB_CBLAS_DIAG(c) bmb_cblas_diag(c)
#if BMB_COMPLEX
#define BMB_TRANS_LETTERS "NTC"
#else
#define BMB_TRANS_LETTERS "NT"
#endif

/* --verify's shape for a full matrix op() takes: as it is, transposed
 * or conjugate-transposed (bmb_verify.h). */
static inline bmb_verify_shape_t bmb_verify_op(char c)
{
    return c == 'N' ? BMB_VERIFY_FULL : c == 'T' ? BMB_VERIFY_FULL_T : BMB_VERIFY_FULL_H;
}

#define BMB_VERIFY_OP(c) bmb_verify_op(c)

/* And for a triangular one: its triangle, op() and diagonal (#222). */
#define BMB_VERIFY_TRI(uplo, trans, diag)                                                  \
    (((uplo) == 'U' ? BMB_VERIFY_UPPER : BMB_VERIFY_LOWER)                                 \
     | ((trans) == 'T' ? BMB_VERIFY_TRANS : (trans) == 'C' ? BMB_VERIFY_CONJ_TRANS : 0)    \
     | ((diag) == 'U' ? BMB_VERIFY_UNIT : 0))

/* A complex count is four times the real one: a complex multiply-add is
 * 4 real multiplications and 4 additions, where a real one is 2. */
#define BMB_FLOP_FACTOR (BMB_COMPLEX ? 4.0 : 1.0)
#define BMB_MADD_FLOPS (2.0 * BMB_FLOP_FACTOR)

/* --verify's references and tolerance for this precision, still computed
 * in double (bmb_verify.h). A single-precision result's tolerance counts
 * the library's terms alone, and its scale leaves out the rounding of the
 * result itself, which double precision's includes: see bmb_gemm.c. A
 * complex multiply-add counts as BMB_PARTS terms. */
#if BMB_COMPLEX && BMB_SINGLE
#define bmb_matvec bmb_verify_matvec_complex_single
#elif BMB_COMPLEX
#define bmb_matvec bmb_verify_matvec_complex
#elif BMB_SINGLE
#define bmb_matvec bmb_verify_matvec_single
#else
#define bmb_matvec bmb_verify_matvec
#endif
#if BMB_SINGLE
#define bmb_tolerance(terms) bmb_verify_tolerance_single(BMB_PARTS * (terms))
#define bmb_perturb bmb_verify_perturb_single
#else
#define bmb_tolerance(terms) bmb_verify_tolerance(BMB_PARTS * (terms))
#define bmb_perturb bmb_verify_perturb
#endif

/* What a complex check compares, in its message. */
#if BMB_COMPLEX
#define BMB_PARTS_NOTE " (real and imaginary parts in turn)"
#else
#define BMB_PARTS_NOTE ""
#endif

/* bmb_set_scalar(s, re, im): s = re + i im, im ignored for a real one. */
static inline void bmb_set_scalar(bmb_real_t *s, bmb_real_t re, bmb_real_t im)
{
    s[0] = re;
#if BMB_COMPLEX
    s[1] = im;
#else
    (void) im;
#endif
}

/* --fill subnormal (#335): the pattern scaled by a power of two. A
 * routine that multiplies two operands has each scaled by BMB_SUBNORMAL,
 * so that their products, at most 0.25 BMB_SUBNORMAL^2, fall below the
 * smallest normal number, BMB_REAL_MIN, by 2^16 in double (where the
 * subnormal range is 2^52 deep) and by 2^4 in single (2^23 deep): sums
 * of many stay subnormal, and a product keeps some of its bits. One that
 * multiplies its operands by fixed values only (bmb_benchmark_t's
 * fill_alone) has them scaled by BMB_SUBNORMAL^2: subnormal themselves.
 * BMB_SUBNORMAL_SLACK is the slack --verify then allows, relative to the
 * size of the terms (bmb_verify_set_subnormal): a subnormal result is
 * rounded to a multiple of the smallest subnormal, at most half of it
 * away, an error of up to 2^-1075 (2^-150 in single) in each operation,
 * which the relative tolerances do not count. Against the smallest
 * nonzero product, 0.01^2 BMB_SUBNORMAL^2, eight of those errors are a
 * relative 2.3e-6 in double and 0.019 in single. */
#if BMB_SINGLE
#define BMB_SUBNORMAL 0x1p-64f
#define BMB_REAL_MIN FLT_MIN
#define BMB_SUBNORMAL_SLACK (0x1p-19 / 1e-4) /* 8 x 2^-150 / (1e-4 x 2^-128) */
#else
#define BMB_SUBNORMAL 0x1p-520
#define BMB_REAL_MIN DBL_MIN
#define BMB_SUBNORMAL_SLACK (0x1p-32 / 1e-4) /* 8 x 2^-1075 / (1e-4 x 2^-1040) */
#endif

/* --fill random (#335): element i of the operand of offset off, uniform
 * in [-0.5, 0.5). From a fixed seed, so that every run, and every
 * library, gets the same values; a hash of (i, off) (SplitMix64's
 * finaliser), not of i + off as the pattern is, so that two operands are
 * not shifted copies of each other. 24 bits, which a float holds exactly,
 * so that the subtraction is exact and both precisions get the same
 * values. */
static inline bmb_real_t bmb_random(size_t i, size_t off)
{
    uint64_t z = UINT64_C(0x5EED0335) + (uint64_t) off * UINT64_C(0x9E3779B97F4A7C15)
                 + (uint64_t) i * UINT64_C(0xD1B54A32D192ED03);

    z = (z ^ (z >> 30)) * UINT64_C(0xBF58476D1CE4E5B9);
    z = (z ^ (z >> 27)) * UINT64_C(0x94D049BB133111EB);
    z ^= z >> 31;
    return (bmb_real_t) (z >> 40) * BMB_R(0x1p-24) - BMB_R(0.5);
}

/* What --fill subnormal scales an operand by, and tells --verify. */
static inline bmb_real_t bmb_subnormal_scale(void)
{
    bmb_verify_set_subnormal(BMB_SUBNORMAL_SLACK, BMB_REAL_MIN);
    return bmb_bench_fill_alone() ? BMB_SUBNORMAL * BMB_SUBNORMAL : BMB_SUBNORMAL;
}

/* After a fill of the pattern's values: --fill subnormal scales them,
 * --fill zero replaces them. */
static inline void bmb_fill_finish(bmb_real_t *x, size_t count, int fill)
{
    size_t i;

    if (fill == BMB_FILL_SUBNORMAL) {
        const bmb_real_t scale = bmb_subnormal_scale();

        for (i = 0; i < BMB_PARTS * count; i++) {
            x[i] *= scale;
        }
    } else if (fill == BMB_FILL_ZERO) {
        for (i = 0; i < BMB_PARTS * count; i++) {
            x[i] = BMB_R(0.0);
        }
    }
}

/* bmb_fill(x, count, re, im): count elements, the reals of each from i %
 * 100 shifted by re (the real part) and im (the imaginary part, ignored
 * for a real one), between -0.5 and 0.49: the fill most operands get, the
 * same whatever the library. The offsets keep the two parts of a complex
 * element apart; operands a routine gives the same offset are equal.
 * --fill (#335) changes the values: random ones of the same range,
 * subnormal ones, or zeros. */
static inline void bmb_fill(bmb_real_t *x, size_t count, size_t re, size_t im)
{
    const int fill = bmb_bench_fill();
    size_t i;

#if !BMB_COMPLEX
    (void) im;
#endif
    for (i = 0; i < count; i++) {
        if (fill == BMB_FILL_RANDOM) {
            x[BMB_PARTS * i] = bmb_random(i, re);
#if BMB_COMPLEX
            x[2 * i + 1] = bmb_random(i, im);
#endif
        } else {
            x[BMB_PARTS * i] = (bmb_real_t) ((i + re) % 100) * BMB_R(0.01) - BMB_R(0.5);
#if BMB_COMPLEX
            x[2 * i + 1] = (bmb_real_t) ((i + im) % 100) * BMB_R(0.01) - BMB_R(0.5);
#endif
        }
    }
    bmb_fill_finish(x, count, fill);
}

/* bmb_fill_rhs(x, count): the right-hand side of a solve, or scal's
 * vector, whose real parts run from 1 to 1.99, away from zero, so that a
 * solution stays of the size of its right-hand side and scal's vector
 * does not drift to zero; the imaginary parts as bmb_fill()'s, offset 37.
 * --fill random takes the real parts from 1 to 2 (#335). */
static inline void bmb_fill_rhs(bmb_real_t *x, size_t count)
{
    const int fill = bmb_bench_fill();
    size_t i;

    for (i = 0; i < count; i++) {
        if (fill == BMB_FILL_RANDOM) {
            x[BMB_PARTS * i] = bmb_random(i, 0) + BMB_R(1.5);
#if BMB_COMPLEX
            x[2 * i + 1] = bmb_random(i, 37);
#endif
        } else {
            x[BMB_PARTS * i] = (bmb_real_t) (i % 100) * BMB_R(0.01) + BMB_R(1.0);
#if BMB_COMPLEX
            x[2 * i + 1] = (bmb_real_t) ((i + 37) % 100) * BMB_R(0.01) - BMB_R(0.5);
#endif
        }
    }
    bmb_fill_finish(x, count, fill);
}

/* --input (#336). bmb_operand_file(name, x, rows, cols, ld, col): when
 * --input gives operand name at this point, its rows x cols elements
 * copied into x as the routine stores the matrix, each row (each column
 * with col) ld elements from the last, rounded to the routine's
 * precision, the rest of the outer x ld elements zero; 1 then, and 0,
 * x untouched, when no file gives it. A vector is n x 1, ld 1, col 0. */
static inline int bmb_operand_file(const char *name, bmb_real_t *x, size_t rows, size_t cols,
                                   size_t ld, int col)
{
    const double *v = bmb_bench_input(name);
    size_t i, j, p;

    if (v == NULL) {
        return 0;
    }
    memset(x, 0, (col ? cols : rows) * ld * BMB_ELEM_BYTES);
    for (i = 0; i < rows; i++) {
        for (j = 0; j < cols; j++) {
            for (p = 0; p < BMB_PARTS; p++) {
                x[BMB_PARTS * (col ? j * ld + i : i * ld + j) + p] =
                    (bmb_real_t) v[BMB_PARTS * (i * cols + j) + p];
            }
        }
    }
    return 1;
}

/* bmb_operand(name, x, rows, cols, ld, col, re, im): the file's values as
 * bmb_operand_file() copies them, or bmb_fill()'s over the outer x ld
 * elements, offsets re and im, when no file gives them. */
static inline void bmb_operand(const char *name, bmb_real_t *x, size_t rows, size_t cols, size_t ld,
                               int col, size_t re, size_t im)
{
    if (!bmb_operand_file(name, x, rows, cols, ld, col)) {
        bmb_fill(x, (col ? cols : rows) * ld, re, im);
    }
}

/* The same for a vector of n elements, and for a right-hand side, which
 * bmb_fill_rhs() fills when no file gives it. */
static inline void bmb_operand_vector(const char *name, bmb_real_t *x, size_t n, size_t re, size_t im)
{
    bmb_operand(name, x, n, 1, 1, 0, re, im);
}

static inline void bmb_operand_rhs(const char *name, bmb_real_t *x, size_t n)
{
    if (!bmb_operand_file(name, x, n, 1, 1, 0)) {
        bmb_fill_rhs(x, n);
    }
}

/* In main(): the operands a file can give (bmb_benchmark_t.operands),
 * with this precision's kind and size of element. */
#define BMB_OPERANDS(bench, table)                                                                  \
    ((bench).operands = (table), (bench).operands_complex = BMB_COMPLEX,                            \
     (bench).operand_bytes = (int) sizeof(bmb_real_t))

/* bmb_to_double(dst, src, count): count elements of the routine's
 * precision, as the doubles --verify's references take (BMB_PARTS each);
 * exact, from a float or a double. */
static inline void bmb_to_double(double *dst, const bmb_real_t *src, size_t count)
{
    size_t i;

    for (i = 0; i < BMB_PARTS * count; i++) {
        dst[i] = src[i];
    }
}

/* bmb_scale(want, al, y, m): want = al * y, m elements of BMB_PARTS
 * reals each, al a scalar of the routine's precision. */
static inline void bmb_scale(double *want, const bmb_real_t *al, const double *y, size_t m)
{
    size_t i;

    for (i = 0; i < m; i++) {
#if BMB_COMPLEX
        want[2 * i] = al[0] * y[2 * i] - al[1] * y[2 * i + 1];
        want[2 * i + 1] = al[0] * y[2 * i + 1] + al[1] * y[2 * i];
#else
        want[i] = al[0] * y[i];
#endif
    }
}

/* |al|, as the scales of --verify bound it: |re| + |im| for a complex one,
 * which bounds each part of al * y by |al| |y|. */
static inline double bmb_abs(const bmb_real_t *al)
{
#if BMB_COMPLEX
    return (al[0] < 0 ? -al[0] : al[0]) + (al[1] < 0 ? -al[1] : al[1]); /* GCOVR_EXCL_BR_LINE: every routine's alpha and beta have a positive real part */
#else
    return al[0] < 0 ? -al[0] : al[0]; /* GCOVR_EXCL_BR_LINE: every routine's alpha and beta have a positive real part */
#endif
}

#endif /* BMB_PREC_H */
