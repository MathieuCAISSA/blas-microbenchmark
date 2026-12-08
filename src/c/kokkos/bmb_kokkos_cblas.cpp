/* The cblas_* calls the benchmarks make, run through KokkosBlas (#367).
 *
 * Kokkos Kernels gives BLAS as C++ templates on Kokkos views, with no
 * CBLAS interface: this layer is one, as src/c/netlib is one over the
 * Fortran reference BLAS, so that the benchmark sources do not change.
 * The operands are unmanaged views over the benchmark's own buffers, in
 * host memory. Each call runs on an instance of the host execution space
 * of the thread count bmb_kokkos_set_threads() last gave, which uses that
 * many threads whatever Kokkos started with, and is fenced before it
 * returns, as a CBLAS call has finished when it returns.
 *
 * A routine KokkosBlas lacks is missing from this backend (BMB_BACKEND_
 * MISSING, configure.ac): its benchmark exits 77 before any call, and
 * its cblas_* symbol is a stub that never runs (bmb_kokkos_missing.c). */
#include <config.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>

#include <Kokkos_Core.hpp>
#include <KokkosBlas1_axpby.hpp>
#include <KokkosBlas1_dot.hpp>
#include <KokkosBlas1_iamax.hpp>
#include <KokkosBlas1_nrm1.hpp>
#include <KokkosBlas1_nrm2.hpp>
#include <KokkosBlas1_rot.hpp>
#include <KokkosBlas1_scal.hpp>
#include <KokkosBlas1_swap.hpp>
#include <KokkosKernels_config.h>
#if defined(KOKKOS_ENABLE_OPENMP)
#include <omp.h>
#endif

#include "bmb_kokkos.h"
#include "cblas.h"

namespace {

using Space = Kokkos::DefaultHostExecutionSpace;
using Unmanaged = Kokkos::MemoryTraits<Kokkos::Unmanaged>;

template <typename T>
using ConstVector = Kokkos::View<const T *, Kokkos::LayoutLeft, Kokkos::HostSpace, Unmanaged>;
template <typename T>
using Vector = Kokkos::View<T *, Kokkos::LayoutLeft, Kokkos::HostSpace, Unmanaged>;

/* A complex element is two reals, real part first, in C, in Fortran and
 * in Kokkos::complex alike: the benchmark's buffers are read as such. */
using Complex = Kokkos::complex<float>;
using Complex16 = Kokkos::complex<double>;

/* The instance the calls run on. */
std::unique_ptr<Space> bmb_space;

void bmb_finalize()
{
    bmb_space.reset();
    if (Kokkos::is_initialized() && !Kokkos::is_finalized()) {
        Kokkos::finalize();
    }
}

/* The harness has read the thread-count variables already, warned about
 * one that is not a count, and decided (bmb_threads.c). Kokkos reads them
 * again as it starts: OpenMP's default count would size its first
 * parallel region, and Kokkos aborts on a KOKKOS_NUM_THREADS it finds
 * invalid. So OpenMP is given the first point's count first, and the
 * variable is hidden from Kokkos while it starts, then put back, for the
 * results' environment line. */
void bmb_initialize(unsigned int count)
{
    const unsigned int pool = count > 0 ? count : 1;
    const char *env = std::getenv("KOKKOS_NUM_THREADS");
    const std::string saved = env != nullptr ? env : "";

#if defined(KOKKOS_ENABLE_OPENMP)
    omp_set_num_threads(static_cast<int>(pool));
#endif
    if (env != nullptr) {
        unsetenv("KOKKOS_NUM_THREADS");
    }
    Kokkos::initialize(Kokkos::InitializationSettings()
                           .set_num_threads(static_cast<int>(pool))
                           .set_disable_warnings(true));
    if (env != nullptr) {
        setenv("KOKKOS_NUM_THREADS", saved.c_str(), 1);
    }
    std::atexit(bmb_finalize);
}

/* Every benchmark here passes increments of 1; another would read the
 * wrong elements through a contiguous view, so it is refused loudly. */
void bmb_unit_increment(int inc, const char *name)
{
    if (inc != 1) {
        std::fprintf(stderr, "%s: an increment of %d; the Kokkos Kernels layer takes 1 only.\n", name, inc);
        std::abort();
    }
}

template <typename T>
ConstVector<T> bmb_in(int n, const void *x, int inc, const char *name)
{
    bmb_unit_increment(inc, name);
    return ConstVector<T>(static_cast<const T *>(x), static_cast<std::size_t>(n));
}

template <typename T>
Vector<T> bmb_out(int n, void *x, int inc, const char *name)
{
    bmb_unit_increment(inc, name);
    return Vector<T>(static_cast<T *>(x), static_cast<std::size_t>(n));
}

/* A routine that writes an operand has finished when it returns. */
void bmb_fence()
{
    bmb_space->fence();
}

/* x^H y, x conjugated in the complex case: BLAS's dot, and its dotc. A
 * scalar result: dot waits for it. */
template <typename T>
T bmb_dot(int n, const void *x, int incx, const void *y, int incy, const char *name)
{
    return KokkosBlas::dot(*bmb_space, bmb_in<T>(n, x, incx, name), bmb_in<T>(n, y, incy, name));
}

/* The sum of |re| + |im|, as BLAS's asum is: Kokkos Kernels' nrm1. */
template <typename T>
auto bmb_asum(int n, const void *x, int incx, const char *name)
{
    return KokkosBlas::nrm1(*bmb_space, bmb_in<T>(n, x, incx, name));
}

template <typename T>
auto bmb_nrm2(int n, const void *x, int incx, const char *name)
{
    return KokkosBlas::nrm2(*bmb_space, bmb_in<T>(n, x, incx, name));
}

/* y = alpha x + beta y; axpy is beta 1. */
template <typename T>
void bmb_axpby(int n, T alpha, const void *x, int incx, T beta, void *y, int incy, const char *name)
{
    KokkosBlas::axpby(*bmb_space, alpha, bmb_in<T>(n, x, incx, name), beta, bmb_out<T>(n, y, incy, name));
    bmb_fence();
}

/* x = alpha x, in place. */
template <typename T>
void bmb_scal(int n, T alpha, void *x, int incx, const char *name)
{
    const Vector<T> v = bmb_out<T>(n, x, incx, name);

    KokkosBlas::scal(*bmb_space, v, alpha, v);
    bmb_fence();
}

template <typename T>
void bmb_swap(int n, void *x, int incx, void *y, int incy, const char *name)
{
    KokkosBlas::swap(*bmb_space, bmb_out<T>(n, x, incx, name), bmb_out<T>(n, y, incy, name));
    bmb_fence();
}

/* KokkosBlas counts from 1, CBLAS from 0; 0 for no element in either.
 * Real only: for a complex vector KokkosBlas takes the modulus, where
 * BLAS takes |re| + |im|, another answer. */
template <typename T>
std::size_t bmb_iamax(int n, const void *x, int incx, const char *name)
{
    const std::size_t i = KokkosBlas::iamax(*bmb_space, bmb_in<T>(n, x, incx, name));

    return i > 0 ? i - 1 : 0;
}

/* c and s as rank-0 views over the caller's values, none allocated in
 * the call. */
template <typename T>
void bmb_rot(int n, void *x, int incx, void *y, int incy, T c, T s, const char *name)
{
    const Kokkos::View<T, Kokkos::HostSpace, Unmanaged> vc(&c), vs(&s);

    KokkosBlas::rot(*bmb_space, bmb_out<T>(n, x, incx, name), bmb_out<T>(n, y, incy, name), vc, vs);
    bmb_fence();
}

/* A scalar from the caller, copied: Kokkos::complex<double> is aligned to
 * 16 bytes, and a CBLAS scalar, two doubles, to 8 only. Reading it through
 * a cast pointer crashed zscal. */
template <typename T>
T bmb_scalar(const void *p)
{
    T value;

    std::memcpy(static_cast<void *>(&value), p, sizeof(value));
    return value;
}

template <typename T>
void bmb_result(void *p, const T &value)
{
    std::memcpy(p, static_cast<const void *>(&value), sizeof(value));
}

} // namespace

extern "C" {

/* Only an OpenMP instance takes a count of threads; on another host
 * execution space (Serial, or Threads and HPX, whose instances take their
 * whole pool), the calls run on one thread, and more are refused. */
int bmb_kokkos_check_threads(unsigned int most)
{
#if defined(KOKKOS_ENABLE_OPENMP)
    (void) most;
    return 0;
#else
    if (most > 1) {
        std::fprintf(stderr, "Kokkos runs on %s here, one thread: -t %u cannot be run.\n", Space::name(), most);
        return -1;
    }
    return 0;
#endif
}

void bmb_kokkos_set_threads(unsigned int count)
{
    if (!Kokkos::is_initialized()) {
        bmb_initialize(count);
    }
#if defined(KOKKOS_ENABLE_OPENMP)
    /* An instance of count threads, whatever the pool Kokkos started with. */
    bmb_space = std::make_unique<Space>(static_cast<int>(count));
#else
    /* One thread: bmb_kokkos_check_threads() refused more. */
    bmb_space = std::make_unique<Space>();
#endif
}

int bmb_kokkos_concurrency(void)
{
    return bmb_space ? bmb_space->concurrency() : 0;
}

const char *bmb_kokkos_space(void)
{
    return Space::name();
}

const char *bmb_kokkos_version(void)
{
    static char version[160];

    if (version[0] == '\0') {
        const char *tpl =
#if defined(KOKKOSKERNELS_ENABLE_TPL_MKL)
            "TPL MKL";
#elif defined(KOKKOSKERNELS_ENABLE_TPL_ARMPL)
            "TPL ArmPL";
#elif defined(KOKKOSKERNELS_ENABLE_TPL_BLAS)
            "TPL BLAS";
#else
            "no TPL";
#endif
        std::snprintf(version, sizeof(version), "Kokkos Kernels %d.%d.%d, Kokkos %d.%d.%d, %s, %s",
                      KOKKOSKERNELS_VERSION_MAJOR, KOKKOSKERNELS_VERSION_MINOR, KOKKOSKERNELS_VERSION_PATCH,
                      KOKKOS_VERSION / 10000, KOKKOS_VERSION / 100 % 100, KOKKOS_VERSION % 100, Space::name(), tpl);
    }
    return version;
}

/* Level 1 (#368): every routine and precision KokkosBlas has as BLAS
 * defines it. copy (Kokkos::deep_copy, not KokkosBlas's), dotu and
 * icamax/izamax are not given: no KokkosBlas call is theirs. */

float cblas_sdot(const int N, const float *X, const int incX, const float *Y, const int incY)
{
    return bmb_dot<float>(N, X, incX, Y, incY, "cblas_sdot");
}

double cblas_ddot(const int N, const double *X, const int incX, const double *Y, const int incY)
{
    return bmb_dot<double>(N, X, incX, Y, incY, "cblas_ddot");
}

void cblas_cdotc_sub(const int N, const void *X, const int incX, const void *Y, const int incY, void *dotc)
{
    bmb_result(dotc, bmb_dot<Complex>(N, X, incX, Y, incY, "cblas_cdotc_sub"));
}

void cblas_zdotc_sub(const int N, const void *X, const int incX, const void *Y, const int incY, void *dotc)
{
    bmb_result(dotc, bmb_dot<Complex16>(N, X, incX, Y, incY, "cblas_zdotc_sub"));
}

float cblas_sasum(const int N, const float *X, const int incX)
{
    return bmb_asum<float>(N, X, incX, "cblas_sasum");
}

double cblas_dasum(const int N, const double *X, const int incX)
{
    return bmb_asum<double>(N, X, incX, "cblas_dasum");
}

float cblas_scasum(const int N, const void *X, const int incX)
{
    return bmb_asum<Complex>(N, X, incX, "cblas_scasum");
}

double cblas_dzasum(const int N, const void *X, const int incX)
{
    return bmb_asum<Complex16>(N, X, incX, "cblas_dzasum");
}

float cblas_snrm2(const int N, const float *X, const int incX)
{
    return bmb_nrm2<float>(N, X, incX, "cblas_snrm2");
}

double cblas_dnrm2(const int N, const double *X, const int incX)
{
    return bmb_nrm2<double>(N, X, incX, "cblas_dnrm2");
}

float cblas_scnrm2(const int N, const void *X, const int incX)
{
    return bmb_nrm2<Complex>(N, X, incX, "cblas_scnrm2");
}

double cblas_dznrm2(const int N, const void *X, const int incX)
{
    return bmb_nrm2<Complex16>(N, X, incX, "cblas_dznrm2");
}

void cblas_saxpy(const int N, const float alpha, const float *X, const int incX, float *Y, const int incY)
{
    bmb_axpby<float>(N, alpha, X, incX, 1.0f, Y, incY, "cblas_saxpy");
}

void cblas_daxpy(const int N, const double alpha, const double *X, const int incX, double *Y, const int incY)
{
    bmb_axpby<double>(N, alpha, X, incX, 1.0, Y, incY, "cblas_daxpy");
}

void cblas_caxpy(const int N, const void *alpha, const void *X, const int incX, void *Y, const int incY)
{
    bmb_axpby<Complex>(N, bmb_scalar<Complex>(alpha), X, incX, Complex(1.0f), Y, incY, "cblas_caxpy");
}

void cblas_zaxpy(const int N, const void *alpha, const void *X, const int incX, void *Y, const int incY)
{
    bmb_axpby<Complex16>(N, bmb_scalar<Complex16>(alpha), X, incX, Complex16(1.0), Y, incY, "cblas_zaxpy");
}

void cblas_saxpby(const int N, const float alpha, const float *X, const int incX, const float beta, float *Y,
                  const int incY)
{
    bmb_axpby<float>(N, alpha, X, incX, beta, Y, incY, "cblas_saxpby");
}

void cblas_daxpby(const int N, const double alpha, const double *X, const int incX, const double beta, double *Y,
                  const int incY)
{
    bmb_axpby<double>(N, alpha, X, incX, beta, Y, incY, "cblas_daxpby");
}

void cblas_caxpby(const int N, const void *alpha, const void *X, const int incX, const void *beta, void *Y,
                  const int incY)
{
    bmb_axpby<Complex>(N, bmb_scalar<Complex>(alpha), X, incX, bmb_scalar<Complex>(beta), Y, incY,
                       "cblas_caxpby");
}

void cblas_zaxpby(const int N, const void *alpha, const void *X, const int incX, const void *beta, void *Y,
                  const int incY)
{
    bmb_axpby<Complex16>(N, bmb_scalar<Complex16>(alpha), X, incX, bmb_scalar<Complex16>(beta), Y, incY,
                         "cblas_zaxpby");
}

void cblas_sscal(const int N, const float alpha, float *X, const int incX)
{
    bmb_scal<float>(N, alpha, X, incX, "cblas_sscal");
}

void cblas_dscal(const int N, const double alpha, double *X, const int incX)
{
    bmb_scal<double>(N, alpha, X, incX, "cblas_dscal");
}

void cblas_cscal(const int N, const void *alpha, void *X, const int incX)
{
    bmb_scal<Complex>(N, bmb_scalar<Complex>(alpha), X, incX, "cblas_cscal");
}

void cblas_zscal(const int N, const void *alpha, void *X, const int incX)
{
    bmb_scal<Complex16>(N, bmb_scalar<Complex16>(alpha), X, incX, "cblas_zscal");
}

void cblas_sswap(const int N, float *X, const int incX, float *Y, const int incY)
{
    bmb_swap<float>(N, X, incX, Y, incY, "cblas_sswap");
}

void cblas_dswap(const int N, double *X, const int incX, double *Y, const int incY)
{
    bmb_swap<double>(N, X, incX, Y, incY, "cblas_dswap");
}

void cblas_cswap(const int N, void *X, const int incX, void *Y, const int incY)
{
    bmb_swap<Complex>(N, X, incX, Y, incY, "cblas_cswap");
}

void cblas_zswap(const int N, void *X, const int incX, void *Y, const int incY)
{
    bmb_swap<Complex16>(N, X, incX, Y, incY, "cblas_zswap");
}

size_t cblas_isamax(const int N, const float *X, const int incX)
{
    return bmb_iamax<float>(N, X, incX, "cblas_isamax");
}

size_t cblas_idamax(const int N, const double *X, const int incX)
{
    return bmb_iamax<double>(N, X, incX, "cblas_idamax");
}

void cblas_srot(const int N, float *X, const int incX, float *Y, const int incY, const float c, const float s)
{
    bmb_rot<float>(N, X, incX, Y, incY, c, s, "cblas_srot");
}

void cblas_drot(const int N, double *X, const int incX, double *Y, const int incY, const double c, const double s)
{
    bmb_rot<double>(N, X, incX, Y, incY, c, s, "cblas_drot");
}

} // extern "C"
