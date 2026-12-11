/* Checks the Kokkos Kernels backend's CBLAS layer (#367) against plain
 * loops: its views over the caller's buffers, which a wrong size or
 * pointer would read past or short of without crashing; each thread
 * count, on an instance of exactly that many threads, as -t asks; and
 * the provenance every result records: the versions, the execution
 * space, the TPLs. Then where KokkosBlas and BLAS could part (#368):
 * iamax counted from 0, the first of equal elements; dot conjugating x in
 * the complex case, as dotc does; asum summing |re| + |im|; and a complex
 * scalar at an address of 8 bytes, which a cast to Kokkos::complex<double>
 * (aligned to 16) crashed on. Levels 2 and 3 follow with #369. Then
 * the path a call takes (#370), and the threads of the library behind a
 * TPL. */

#include <config.h>

#include <dlfcn.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bmb_kokkos.h"
#include "cblas.h"

enum { N = 1001 };

static int failures;

/* Exact values here, compared without == (CodeQL's cpp/equality-on-floats). */
static int same(double got, double want)
{
    return fabs(got - want) <= 0.0;
}

static void check(int ok, const char *what)
{
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    failures += !ok;
}

int main(void)
{
    static double x[N], y[N];
    static float xs[N], ys[N];
    const char *version;
    unsigned int t;
    int i;
    /* What the program links, through the TPL; NULL without OpenBLAS. */
    void *self = dlopen(NULL, RTLD_NOW);
    int (*openblas_threads)(void) = NULL;

    if (self != NULL && bmb_kokkos_tpl() != NULL) {
        *(void **) &openblas_threads = dlsym(self, "openblas_get_num_threads");
    }

    /* Exact in either precision: small integers, and sums of them. */
    for (i = 0; i < N; i++) {
        x[i] = (double) (i % 7 - 3);
        y[i] = (double) (i % 5 - 2);
        xs[i] = (float) x[i];
        ys[i] = (float) y[i];
    }

    /* No instance before the first point (#421). */
    check(bmb_kokkos_concurrency() == 0, "concurrency: 0 before Kokkos starts");

#if defined(BMB_ONE_THREAD)
    check(bmb_kokkos_check_threads(4) == -1 && bmb_kokkos_check_threads(1) == 0,
          "a Kokkos without OpenMP: four threads refused, one taken");
#else
    check(bmb_kokkos_check_threads(4) == 0 && strcmp(bmb_kokkos_space(), "OpenMP") == 0,
          "a Kokkos with OpenMP: four threads taken");
#endif
    for (t = 1; t <= (bmb_kokkos_check_threads(4) == 0 ? 4u : 1u); t++) {
        double want = 0.0;
        char what[96];

        for (i = 0; i < N; i++) {
            want += x[i] * y[i];
        }
        bmb_kokkos_set_threads(t);
        snprintf(what, sizeof(what), "%u thread(s): an instance of that many", t);
        check(bmb_kokkos_concurrency() == (int) t, what);
        /* An OpenBLAS behind the TPL runs the calls it takes on its own
         * threads, as many as the instance's (#370). */
        if (openblas_threads != NULL) {
            snprintf(what, sizeof(what), "%u thread(s): the TPL's OpenBLAS told as many", t);
            check(openblas_threads() == (int) t, what);
        }
        snprintf(what, sizeof(what), "%u thread(s): ddot and sdot of %d elements, as a loop gives", t, N);
        check(same(cblas_ddot(N, x, 1, y, 1), want) && same(cblas_sdot(N, xs, 1, ys, 1), want), what);
        /* A view of n elements, no more: the last one changes the sum. */
        check(same(cblas_ddot(N - 1, x, 1, y, 1), want - x[N - 1] * y[N - 1]) && cblas_ddot(0, x, 1, y, 1) == 0.0,
              "ddot of N - 1 and of 0 elements: the view ends where n does");
    }

    /* iamax: 0-based, and the first of equal magnitudes. */
    {
        static const double v[6] = {1, -4, 2, 4, -4, 0};

        check(cblas_idamax(6, v, 1) == 1 && cblas_isamax(3, xs, 1) == 0,
              "idamax: 0-based, the first of the equal largest (-4, 4, -4), at 1");
        /* No element (#421): iamax 0, as BLAS gives it, and swap nothing. */
        check(cblas_idamax(0, v, 1) == 0, "idamax: no element, 0");
        cblas_dswap(0, x, 1, y, 1);
        check(same(x[0], -3.0) && same(y[0], -2.0), "dswap: no element, nothing swapped");
    }
    /* dotc: (1 - i)(2 + 3i) + (2 + i)(1 - i) = 5 + i + 3 - i = 8. */
    {
        static const double zx[4] = {1, 1, 2, -1}, zy[4] = {2, 3, 1, -1};
        double dotc[2] = {0, 0};

        cblas_zdotc_sub(2, zx, 1, zy, 1, dotc);
        check(same(dotc[0], 8.0) && same(dotc[1], 0.0), "zdotc: x conjugated, 8 + 0i");
        check(same(cblas_dzasum(2, zx, 1), 5.0) && same(cblas_dznrm2(2, zx, 1), sqrt(7.0)),
              "dzasum sums |re| + |im| (5), dznrm2 the moduli's root (sqrt 7)");
    }
    /* zscal with alpha 8 bytes past a 16-byte boundary, as the scalar of
     * a benchmark's context may be. */
    {
        static double buf[4];
        const size_t at = (uintptr_t) buf % 16 == 0 ? 1 : 0;
        double z[2] = {1, 1};

        buf[at] = 2.0;
        buf[at + 1] = 0.0;
        cblas_zscal(1, &buf[at], z, 1);
        check(same(z[0], 2.0) && same(z[1], 2.0), "zscal: a complex alpha on 8 bytes, read whole");
    }

    /* gemm's two cases KokkosBlas::gemm takes apart, and so does its own
     * kernel forced (bmb_kk::gemm, #380; the coverage job runs this under
     * BMB_KOKKOS_NATIVE=1 too): alpha 0 scales C by beta, A and B not
     * read; one column of B and C is a GEMV. Row-major, 3 x 3 times 3 x 1. */
    {
        const double a[9] = {1, 2, 3, 4, 5, 6, 7, 8, 9}, b[3] = {1, -1, 2};
        double c[3] = {1, 2, 3}, c1[9] = {1, 2, 3, 4, 5, 6, 7, 8, 9};

        cblas_dgemm(CblasRowMajor, CblasNoTrans, CblasNoTrans, 3, 1, 3, 2.0, a, 3, b, 1, 0.0, c, 1);
        check(same(c[0], 2 * (1 - 2 + 6)) && same(c[1], 2 * (4 - 5 + 12)) && same(c[2], 2 * (7 - 8 + 18)),
              "dgemm, one column: alpha A b, as a GEMV gives it");
        cblas_dgemm(CblasColMajor, CblasNoTrans, CblasNoTrans, 3, 3, 3, 0.0, a, 3, a, 3, 3.0, c1, 3);
        check(same(c1[0], 3.0) && same(c1[4], 15.0) && same(c1[8], 27.0), "dgemm, alpha 0: C scaled by beta alone");

        /* K of 0, which scales C alone too, and one column column-major,
         * a GEMV of a LayoutLeft matrix (#421). */
        cblas_dgemm(CblasColMajor, CblasNoTrans, CblasNoTrans, 3, 3, 0, 2.0, a, 3, a, 3, 2.0, c1, 3);
        check(same(c1[0], 6.0) && same(c1[4], 30.0) && same(c1[8], 54.0), "dgemm, K 0: C scaled by beta alone");
        c[0] = c[1] = c[2] = 0.0;
        cblas_dgemm(CblasColMajor, CblasNoTrans, CblasNoTrans, 3, 1, 3, 2.0, a, 3, b, 3, 0.0, c, 3);
        check(same(c[0], 2 * (1 - 4 + 14)) && same(c[1], 2 * (2 - 5 + 16)) && same(c[2], 2 * (3 - 6 + 18)),
              "dgemm, one column, column-major: alpha A b");

        /* The same column padded, its elements 2 apart (#413): right in
         * the kernel forced, which takes it through GEMM. KokkosBlas::gemm
         * takes it as contiguous and gets it wrong
         * (kokkos/kokkos-kernels#3442), which test_bmb_verify holds to
         * --verify's message (bmb_known_wrong). */
        const char *native = getenv("BMB_KOKKOS_NATIVE");

        if (native != NULL && strcmp(native, "1") == 0) {
            const double bp[6] = {1, 9, -1, 9, 2, 9};
            double cp[6] = {0, 7, 0, 7, 0, 7};

            cblas_dgemm(CblasRowMajor, CblasNoTrans, CblasNoTrans, 3, 1, 3, 2.0, a, 3, bp, 2, 0.0, cp, 2);
            check(same(cp[0], 2 * (1 - 2 + 6)) && same(cp[2], 2 * (4 - 5 + 12)) && same(cp[4], 2 * (7 - 8 + 18)) &&
                      same(cp[1], 7.0) && same(cp[3], 7.0) && same(cp[5], 7.0),
                  "dgemm, one padded column: alpha A b, the padding left alone");
        }
    }

    /* The path a call takes (#370), watched. Without a TPL, the kernel;
     * with one, the TPL, but for zher with a row-major matrix, which
     * BLAS's zher cannot take and the TPL hands back to the kernel: the
     * innermost region, not the outer one, says what ran. */
    {
        /* BMB_KOKKOS_NATIVE=1 (#380): the kernel, TPL or not. */
        const char *native = getenv("BMB_KOKKOS_NATIVE");
        const unsigned int tpl = bmb_kokkos_tpl() != NULL && (native == NULL || strcmp(native, "1") != 0)
                                     ? BMB_KOKKOS_TPL
                                     : BMB_KOKKOS_NATIVE;
        double a[2 * 2 * 2] = {0};
        const double z[2 * 2] = {1, 0, 1, 0};

        bmb_kokkos_watch(1);
        check(bmb_kokkos_watch(0) == 0, "watch: no call, no path");
        bmb_kokkos_watch(1);
        (void) cblas_ddot(N, x, 1, y, 1);
        check(bmb_kokkos_watch(0) == tpl, "watch: ddot takes the TPL where there is one, the kernel otherwise");
        (void) cblas_ddot(N, x, 1, y, 1);
        check(bmb_kokkos_watch(0) == 0, "watch: a call after it stopped is not watched");
        bmb_kokkos_watch(1);
        cblas_zher(CblasColMajor, CblasUpper, 2, 1.0, z, 1, a, 2);
        check(bmb_kokkos_watch(0) == tpl, "watch: zher, column-major, as ddot");
        bmb_kokkos_watch(1);
        cblas_zher(CblasRowMajor, CblasUpper, 2, 1.0, z, 1, a, 2);
        check(bmb_kokkos_watch(0) == BMB_KOKKOS_NATIVE, "watch: zher, row-major, the kernel even with a TPL");
        bmb_kokkos_watch(1);
        (void) cblas_ddot(N, x, 1, y, 1);
        cblas_zher(CblasRowMajor, CblasUpper, 2, 1.0, z, 1, a, 2);
        check(bmb_kokkos_watch(0) == (tpl | BMB_KOKKOS_NATIVE), "watch: two calls, both their paths");
        /* Started twice (#421): the second start only clears what was
         * seen, and one stop ends it. */
        bmb_kokkos_watch(1);
        cblas_zher(CblasRowMajor, CblasUpper, 2, 1.0, z, 1, a, 2);
        bmb_kokkos_watch(1);
        (void) cblas_ddot(N, x, 1, y, 1);
        check(bmb_kokkos_watch(0) == tpl, "watch: started twice, the calls since the second");
        (void) cblas_ddot(N, x, 1, y, 1);
        check(bmb_kokkos_watch(0) == 0, "watch: stopped once, stopped");
        printf("     TPL: %s\n", bmb_kokkos_tpl() != NULL ? bmb_kokkos_tpl() : "none");
    }

    version = bmb_kokkos_version();
    check(strncmp(version, "Kokkos Kernels 5.", 17) == 0 && strstr(version, ", Kokkos 5.") != NULL
              && strstr(version, bmb_kokkos_space()) != NULL
              && (bmb_kokkos_tpl() == NULL ? strstr(version, ", no TPL") != NULL
                                            : strstr(version, ", TPL ") != NULL
                                                  && strstr(version, bmb_kokkos_tpl()) != NULL),
          "the version names Kokkos Kernels 5, Kokkos 5, the execution space, and the TPL and its library");
    printf("     %s\n", version);

    if (failures != 0) {
        printf("%d check(s) failed\n", failures);
        return 1;
    }
    printf("all checks passed\n");
    return 0;
}
