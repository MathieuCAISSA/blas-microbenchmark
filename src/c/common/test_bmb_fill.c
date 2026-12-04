/* The fill most operands get (bmb_fill, bmb_prec.h) is the same bytes
 * whatever the build (#340): each element its multiply and its subtract
 * rounded apart, as the formula reads, an exact 0 every hundred elements.
 * A fused multiply-add, which GCC and Clang make of them by default where
 * the target has one, rounds once and changed the values; configure turns
 * contraction off (-ffp-contract=off). Compiled once in single precision
 * and once in double (BMB_PREC_S, BMB_PREC_D); a complex element's parts
 * use the same expression. It guards something where the compiler would
 * fuse: an aarch64 build, which always has FMA, or an x86 one built with
 * -march; and it fails when a user's CFLAGS turns contraction back on.
 *
 * Then the fills --fill chooses (#335), and the right-hand sides of the
 * solves (bmb_fill_rhs): random values in range, on a grid of 2^-24, the
 * same from call to call, and of their own for each operand; subnormal
 * ones, the pattern scaled so that two make a subnormal product, or so
 * that they are subnormal themselves for a routine whose operands meet
 * fixed values only; zeros. And --input's values (#336), copied where
 * the routine stores its operand (bmb_operand). */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "bmb_prec.h"

enum { N = 300 };

static int failures = 0;

static void fail(const char *what, size_t i, double got)
{
    printf("FAIL: %s: element %zu is %.17g\n", what, i, got);
    failures++;
}

/* Two elements the same bits: floats are not compared with ==. */
static int same_bits(bmb_real_t a, bmb_real_t b)
{
    return memcmp(&a, &b, sizeof(a)) == 0;
}

static void ok(const char *what)
{
    printf("ok   %s\n", what);
}

int main(void)
{
    /* The pattern, the same bytes whatever the build (#340). */
    {
        bmb_real_t x[BMB_PARTS * N];
        const bmb_real_t zero = BMB_R(0.0);
        int before = failures;
        size_t i;

        bmb_bench_set_fill(BMB_FILL_PATTERN, 0);
        bmb_fill(x, N, 7, 31);
        for (i = 0; i < N; i++) {
            /* volatile: the product stored, so rounded, before the subtract. */
            volatile bmb_real_t product = (bmb_real_t) ((i + 7) % 100) * BMB_R(0.01);
            const bmb_real_t want = product - BMB_R(0.5);

            /* The bytes, which is what every library must be given alike. */
            if (memcmp(&x[BMB_PARTS * i], &want, sizeof(want)) != 0) {
                printf("FAIL: element %zu is %.17g, not %.17g\n", i, (double) x[BMB_PARTS * i], (double) want);
                failures++;
            }
        }
        if (memcmp(&x[BMB_PARTS * 43], &zero, sizeof(zero)) != 0) {
            printf("FAIL: element 43, (43 + 7) %% 100 = 50, is %.17g, not an exact 0\n", (double) x[BMB_PARTS * 43]);
            failures++;
        }
        if (failures == before) {
            ok("300 elements of the pattern, each rounded as the formula reads, an exact 0 among them");
        }
    }

    /* random: in range, on a grid, the same twice, its own for each operand. */
    {
        bmb_real_t x[N], y[N], z[N], p[N];
        double sum = 0.0;
        int before = failures, same = 0, shifted = 0, equal = 0;
        size_t i;

        bmb_bench_set_fill(BMB_FILL_PATTERN, 0);
        bmb_fill(p, N, 7, 0);
        bmb_bench_set_fill(BMB_FILL_RANDOM, 0);
        bmb_fill(x, N, 7, 0);
        bmb_fill(y, N, 7, 0);
        bmb_fill(z, N, 8, 0);
        for (i = 0; i < N; i++) {
            const double v = x[i], scaled = (v + 0.5) * 16777216.0;

            if (!(v >= -0.5 && v < 0.5) || scaled - floor(scaled) > 0.0) {
                fail("random: in [-0.5, 0.5) on a grid of 2^-24", i, v);
            }
            if (memcmp(&x[i], &y[i], sizeof(x[i])) != 0) {
                fail("random: the same operand twice", i, v);
            }
            same += same_bits(x[i], z[i]);
            shifted += i + 1 < N && same_bits(x[i + 1], z[i]);
            equal += same_bits(x[i], p[i]);
            sum += v;
        }
        if (same > 2 || shifted > 2 || equal > 5) {
            printf("FAIL: random: %d elements equal another operand's, %d its shifted by one, %d the pattern's\n",
                   same, shifted, equal);
            failures++;
        }
        /* 300 uniform values: a mean within 0.1 of 0 is 6 standard deviations. */
        if (sum / N > 0.1 || sum / N < -0.1) {
            printf("FAIL: random: a mean of %g\n", sum / N);
            failures++;
        }
        if (failures == before) {
            ok("random: in range, on a grid of 2^-24, the same twice, its own for each operand, not a shifted copy");
        }
    }

    /* subnormal: products of two subnormal, or each operand alone. */
    {
        bmb_real_t x[N], y[N], p[N];
        int before = failures;
        size_t i;

        bmb_bench_set_fill(BMB_FILL_PATTERN, 0);
        bmb_fill(p, N, 7, 0);
        bmb_bench_set_fill(BMB_FILL_SUBNORMAL, 0);
        bmb_fill(x, N, 7, 0);
        bmb_fill(y, N, 31, 0);
        for (i = 0; i < N; i++) {
            /* A power of two: the pattern exactly, scaled. */
            const bmb_real_t want = p[i] * BMB_SUBNORMAL;
            volatile bmb_real_t product = x[i] * y[i];

            if (memcmp(&x[i], &want, sizeof(want)) != 0) {
                fail("subnormal: the pattern scaled by BMB_SUBNORMAL", i, x[i]);
            }
            if (!(product < BMB_REAL_MIN && product > -BMB_REAL_MIN)) {
                fail("subnormal: a product of two operands, not subnormal", i, product);
            }
            if (x[i] != BMB_R(0.0) && y[i] != BMB_R(0.0) && product == BMB_R(0.0)) {
                fail("subnormal: a product of two operands, rounded to 0", i, x[i]);
            }
        }
        bmb_bench_set_fill(BMB_FILL_SUBNORMAL, 1);
        bmb_fill(x, N, 7, 0);
        bmb_fill_rhs(y, N);
        for (i = 0; i < N; i++) {
            if (!(x[i] < BMB_REAL_MIN && x[i] > -BMB_REAL_MIN) || (p[i] != BMB_R(0.0) && x[i] == BMB_R(0.0))) {
                fail("subnormal alone: an operand, not subnormal", i, x[i]);
            }
            if (!(y[i] > BMB_R(0.0) && y[i] < BMB_REAL_MIN)) {
                fail("subnormal alone: a right-hand side, not positive and subnormal", i, y[i]);
            }
        }
        if (failures == before) {
            ok("subnormal: the pattern scaled, products of two subnormal, or each subnormal alone");
        }
    }

    /* zero, and the right-hand sides under each fill. */
    {
        bmb_real_t x[N], b[N];
        const bmb_real_t zero = BMB_R(0.0);
        int before = failures;
        size_t i;

        bmb_bench_set_fill(BMB_FILL_ZERO, 0);
        bmb_fill(x, N, 7, 0);
        bmb_fill_rhs(b, N);
        for (i = 0; i < N; i++) {
            if (memcmp(&x[i], &zero, sizeof(zero)) != 0 || memcmp(&b[i], &zero, sizeof(zero)) != 0) {
                fail("zero: not +0", i, memcmp(&x[i], &zero, sizeof(zero)) != 0 ? x[i] : b[i]);
            }
        }
        bmb_bench_set_fill(BMB_FILL_PATTERN, 0);
        bmb_fill_rhs(b, N);
        for (i = 0; i < N; i++) {
            volatile bmb_real_t product = (bmb_real_t) (i % 100) * BMB_R(0.01);
            const bmb_real_t want = product + BMB_R(1.0);

            if (memcmp(&b[i], &want, sizeof(want)) != 0) {
                fail("pattern: a right-hand side, not 1 + (i mod 100) x 0.01", i, b[i]);
            }
        }
        bmb_bench_set_fill(BMB_FILL_RANDOM, 0);
        bmb_fill_rhs(b, N);
        for (i = 0; i < N; i++) {
            if (!(b[i] >= BMB_R(1.0) && b[i] < BMB_R(2.0))) {
                fail("random: a right-hand side, not in [1, 2)", i, b[i]);
            }
        }
        if (failures == before) {
            ok("zero: +0 everywhere; the right-hand sides from 1 to 1.99, or in [1, 2) at random");
        }
    }

    /* --input's values (#336), copied where the routine keeps its
     * operand: a 2 x 3 matrix given row by row, stored row-major with a
     * leading dimension of 4, then column-major with 3, the padding 0;
     * the fill where no file gives the operand. */
    {
        static const double v[6] = {1, 2, 3, 4, 5, 6};
        static const double row[8] = {1, 2, 3, 0, 4, 5, 6, 0};
        static const double col[9] = {1, 4, 0, 2, 5, 0, 3, 6, 0};
        bmb_real_t a[9], f[9];
        int before = failures;
        size_t i;

        bmb_bench_set_fill(BMB_FILL_PATTERN, 0);
        bmb_bench_set_input("A", v);
        bmb_operand("A", a, 2, 3, 4, 0, 0, 0);
        for (i = 0; i < 8; i++) {
            if (fabs((double) a[i] - row[i]) > 0.0) {
                fail("--input: row-major, not the file's values, ld 4", i, a[i]);
            }
        }
        bmb_operand("A", a, 2, 3, 3, 1, 0, 0);
        for (i = 0; i < 9; i++) {
            if (fabs((double) a[i] - col[i]) > 0.0) {
                fail("--input: column-major, not the file's values, ld 3", i, a[i]);
            }
        }
        bmb_bench_set_input("A", NULL);
        bmb_operand("A", a, 2, 3, 4, 0, 5, 9);
        bmb_fill(f, 8, 5, 9);
        if (memcmp(a, f, 8 * sizeof(a[0])) != 0) {
            fail("--input: without a file, not the fill", 0, a[0]);
        }
        bmb_operand_vector("X", a, 3, 5, 9);
        if (memcmp(a, f, 3 * sizeof(a[0])) != 0) {
            fail("--input: an operand no file names, not the fill", 0, a[0]);
        }
        if (failures == before) {
            ok("--input: a file's values where the routine stores them, either layout, the padding 0; the fill without");
        }
    }
    return failures == 0 ? 0 : 1;
}
