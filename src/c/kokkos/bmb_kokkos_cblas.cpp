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
#include <memory>
#include <string>

#include <Kokkos_Core.hpp>
#include <KokkosBlas1_dot.hpp>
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
T bmb_dot(int n, const T *x, int incx, const T *y, int incy, const char *name)
{
    bmb_unit_increment(incx, name);
    bmb_unit_increment(incy, name);
    const ConstVector<T> vx(x, static_cast<std::size_t>(n));
    const ConstVector<T> vy(y, static_cast<std::size_t>(n));
    /* A scalar result: dot waits for it, no fence to add. */
    return KokkosBlas::dot(*bmb_space, vx, vy);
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

float cblas_sdot(const int N, const float *X, const int incX, const float *Y, const int incY)
{
    return bmb_dot(N, X, incX, Y, incY, "cblas_sdot");
}

double cblas_ddot(const int N, const double *X, const int incX, const double *Y, const int incY)
{
    return bmb_dot(N, X, incX, Y, incY, "cblas_ddot");
}

} // extern "C"
