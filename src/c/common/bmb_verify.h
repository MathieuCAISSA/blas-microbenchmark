#ifndef BMB_VERIFY_H
#define BMB_VERIFY_H

#include <stddef.h>

/* Checking a benchmark's result against a reference (--verify).
 *
 * Each routine's verify() makes one call on the operands the benchmark is
 * about to time, then compares what the library computed with what it
 * should have. Levels 1 and 2 are recomputed directly, which costs about
 * one call. Level 3 is checked by random projection (Freivalds): C*r
 * against A*(B*r) for a vector r, which takes O(N^2) where recomputing C
 * would take O(N^3) -- and a wrong C gives a wrong C*r for all but a
 * vanishing set of r.
 *
 * Every reference comes with the size of the terms that made it, |A||x|
 * where the result is A*x, so that the tolerance is a rounding-error bound
 * on that element rather than a guess: a correct library lands well
 * inside it, a wrong one far outside. */

/* The matrix shapes a reference product reads, stored row- or
 * column-major with a leading dimension lda (see bmb_verify_matvec). */
typedef enum {
    BMB_VERIFY_FULL,      /* m x n */
    BMB_VERIFY_FULL_T,    /* the transpose of an m x n matrix */
    BMB_VERIFY_FULL_H,    /* its conjugate transpose: FULL_T for a real one */
    BMB_VERIFY_UPPER,     /* n x n upper triangular, diagonal included; the
                             strictly lower part is not read */
    BMB_VERIFY_SYM_UPPER, /* n x n symmetric, stored in its upper triangle */
    BMB_VERIFY_HERM_UPPER, /* n x n Hermitian, stored in its upper triangle:
                              below it, the conjugate of the mirror element;
                              on the diagonal, the real part only, as BLAS
                              reads it. SYM_UPPER for a real matrix */
    BMB_VERIFY_LOWER_STRICT, /* n x n, its strictly lower part only: where a
                                routine that writes the upper triangle must
                                leave everything as it was */
    /* The same in the other triangle (#216), for --uplo L. */
    BMB_VERIFY_LOWER,       /* n x n lower triangular, diagonal included */
    BMB_VERIFY_SYM_LOWER,   /* n x n symmetric, stored in its lower triangle */
    BMB_VERIFY_HERM_LOWER,  /* n x n Hermitian, stored in its lower triangle */
    BMB_VERIFY_UPPER_STRICT /* n x n, its strictly upper part only */
} bmb_verify_shape_t;

/* Modifiers, OR'ed onto UPPER or LOWER (#216): the triangle's transpose,
 * its conjugate transpose (the transpose for a real one), and a unit
 * diagonal, taken as 1 and the stored one not read, as BLAS's diag 'U'
 * does. UPPER | BMB_VERIFY_TRANS is a lower triangular matrix, read from the
 * upper triangle where it is stored. */
#define BMB_VERIFY_TRANS 0x100
#define BMB_VERIFY_CONJ_TRANS 0x200
#define BMB_VERIFY_UNIT 0x400

/* y = op(A) x, and yabs = |op(A)| xabs, the size of the terms that made
 * each element of y (xabs NULL: |x|). FULL takes x of n elements and gives
 * y of m; FULL_T the other way round; the square shapes ignore m. shape is
 * a bmb_verify_shape_t, with the modifiers above for UPPER and LOWER. A is
 * read as the benchmark stores it: column_major 0, element (i, j) at
 * a[i * lda + j]; 1, at a[i + j * lda]. The shapes are of the matrix, not
 * of the storage, so "upper" means i <= j either way. */
void bmb_verify_matvec(int shape, int column_major, size_t m, size_t n,
                       const double *a, size_t lda,
                       const double *x, const double *xabs,
                       double *y, double *yabs);

/* The same products for the other precisions, still computed in double.
 * _single reads a float matrix. _complex reads a complex matrix, each
 * element a (real, imaginary) pair, and takes x and gives y the same way;
 * lda counts elements, not pairs. xabs and yabs stay real, one per
 * element: |re| + |im|, which bounds the size of the two real products in
 * each part of a complex product. */
void bmb_verify_matvec_single(int shape, int column_major, size_t m, size_t n,
                              const float *a, size_t lda,
                              const double *x, const double *xabs,
                              double *y, double *yabs);
void bmb_verify_matvec_complex(int shape, int column_major, size_t m, size_t n,
                               const double *a, size_t lda,
                               const double *x, const double *xabs,
                               double *y, double *yabs);
void bmb_verify_matvec_complex_single(int shape, int column_major,
                                      size_t m, size_t n, const float *a, size_t lda,
                                      const double *x, const double *xabs,
                                      double *y, double *yabs);

/* The tolerance, relative to the size of the terms, for a result whose
 * elements each went through `terms` multiply-adds, counting those of the
 * reference: a rounding-error bound with room to spare. A complex
 * multiply-add counts as two: each part of it sums two real products. */
double bmb_verify_tolerance(size_t terms);

/* The same bound for a single-precision result, whose `terms` are the
 * library's alone: the reference, made in double, adds 2^-29 as much.
 * It grows with the terms as the double one does, from 4.8e-6 for one
 * term to 0.95 for a 10^6-element sdot, where it catches only a result
 * that is grossly wrong: a library summing 10^6 floats one after the
 * other can be off by a relative 1e-3, and a tighter guess would fail
 * it (doc/dev/benchmarks.md). */
double bmb_verify_tolerance_single(size_t terms);

/* 1 when |got[i] - want[i]| <= tol * scale[i] for every i; a NULL scale
 * asks for exact equality. Otherwise 0, and msg says which element of
 * `what` is wrong, by how much, and how much was allowed. */
int bmb_verify_close(const char *what, const double *got, const double *want,
                     const double *scale, size_t n, double tol,
                     char *msg, size_t size);

/* --fill subnormal (#335): from then on, bmb_verify_close() allows
 * (tol + rel) * scale[i] + tol * min_normal, where it allowed tol *
 * scale[i]. A subnormal result is rounded in absolute terms, to a multiple
 * of the smallest subnormal, which a tolerance relative to the size of
 * the terms does not count: rel covers it where the terms are subnormal
 * products, and tol * min_normal, as many smallest subnormals as tol
 * counts rounding errors, where they are smaller still (a product with
 * alpha 1e-6, which may round to zero). A library that flushes subnormal
 * results to zero is still caught: it is off by the whole result. Called
 * by the fill (bmb_prec.h) with its precision's values. */
void bmb_verify_set_subnormal(double rel, double min_normal);

/* From then on, bmb_verify_close() allows `absolute` more: what a routine
 * whose instructions flush subnormal values to zero by definition may
 * lose to it, not to a mistake. Only sbgemm (#352): the bfloat16
 * instructions of Arm (BFDOT, BFMMLA) and x86 (VDPBF16PS) take subnormal
 * inputs and give subnormal results as zero, whatever the floating-point
 * environment says. 0, the default, allows nothing more. */
void bmb_verify_set_flush(double absolute);

/* A deterministic vector for the random projection: magnitudes in
 * [0.5, 1], signs mixed, so that no element of the result is weighted
 * down to nothing. */
void bmb_verify_probe(double *x, size_t n);

/* Proving the checks can fail: when the environment sets
 * BMB_VERIFY_CORRUPT, each verify() alters one element of the library's
 * result by a relative 1e-6 before comparing it, and has to report it.
 * A testing aid; it has no other use. */
void bmb_verify_perturb(double *value);

/* The same for a single-precision result, which it doubles, plus one:
 * 1e-6 is a few units in the last place of a float, and the tolerance of
 * cgemm's projection does not see even 1e-1 in one element of a 64 x 64
 * C. A library that is wrong is usually wrong everywhere, and by more. */
void bmb_verify_perturb_single(float *value);

/* Proving a check sees the call at all: when the environment sets
 * BMB_VERIFY_SKIP, a verify() whose routine updates its operands makes
 * no call, and has to report the operands as they were (#239). A check
 * that cannot tell is one whose update falls inside its tolerance. A
 * testing aid; it has no other use. */
int bmb_verify_skip(void);

#endif /* BMB_VERIFY_H */
