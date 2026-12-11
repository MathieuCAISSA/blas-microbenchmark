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

#include <dlfcn.h>

#include <cctype>
#include <cstdint>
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
#include <KokkosBlas2_gemv.hpp>
#include <KokkosBlas2_ger.hpp>
#include <KokkosBlas2_syr.hpp>
#include <KokkosBlas2_syr2.hpp>
#include <KokkosBlas3_gemm.hpp>
#include <KokkosBlas3_trmm.hpp>
#include <KokkosBlas3_trsm.hpp>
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

/* BMB_KOKKOS_NATIVE=1 (#380): Kokkos Kernels' own kernels, even where its
 * TPL would take the call (bmb_kokkos_native.hpp). Its public functions
 * choose the TPL by the views' types when they are compiled, and have no
 * switch. Read once, as Kokkos starts; refused, said so, where configure
 * found the dispatch classes of another shape. */
bool bmb_native;

} // namespace

#if defined(BMB_KOKKOS_IMPL)
#include "bmb_kokkos_native.hpp"
#endif

namespace {

/* KokkosBlas::f, or with BMB_KOKKOS_NATIVE=1, its own kernel (bmb_kk::f). */
#if defined(BMB_KOKKOS_IMPL)
#define BMB_KK(f, ...) (bmb_native ? bmb_kk::f(__VA_ARGS__) : KokkosBlas::f(__VA_ARGS__))
#else
#define BMB_KK(f, ...) KokkosBlas::f(__VA_ARGS__)
#endif

void bmb_finalize()
{
    bmb_space.reset();
    if (Kokkos::is_initialized() && !Kokkos::is_finalized()) { /* GCOVR_EXCL_BR_LINE: registered once Kokkos started, and nothing else finalizes it */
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
    const unsigned int pool = count > 0 ? count : 1; /* GCOVR_EXCL_BR_LINE: a count of 0, which bmb_threads_set() never passes */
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
    /* bmb_kokkos_check_native() refused, before anything was printed, a
     * value other than 0 or 1, and 1 where it cannot be honoured. */
    const char *native = std::getenv("BMB_KOKKOS_NATIVE");
    bmb_native = native != nullptr && std::strcmp(native, "1") == 0;
}

/* Every benchmark here passes increments of 1; another would read the
 * wrong elements through a contiguous view, so it is refused loudly. */
void bmb_unit_increment(int inc, const char *name)
{
    if (inc != 1) { /* GCOVR_EXCL_BR_LINE: no benchmark passes another increment */
        std::fprintf(stderr, "%s: an increment of %d; the Kokkos Kernels layer takes 1 only.\n", name, inc); /* GCOVR_EXCL_LINE: no benchmark passes another increment */
        std::abort(); /* GCOVR_EXCL_LINE: no benchmark passes another increment */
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
    return BMB_KK(dot, *bmb_space, bmb_in<T>(n, x, incx, name), bmb_in<T>(n, y, incy, name));
}

/* The sum of |re| + |im|, as BLAS's asum is: Kokkos Kernels' nrm1. */
template <typename T>
auto bmb_asum(int n, const void *x, int incx, const char *name)
{
    return BMB_KK(nrm1, *bmb_space, bmb_in<T>(n, x, incx, name));
}

template <typename T>
auto bmb_nrm2(int n, const void *x, int incx, const char *name)
{
    return BMB_KK(nrm2, *bmb_space, bmb_in<T>(n, x, incx, name));
}

/* y = alpha x + beta y; axpy is beta 1. */
template <typename T>
void bmb_axpby(int n, T alpha, const void *x, int incx, T beta, void *y, int incy, const char *name)
{
    BMB_KK(axpby, *bmb_space, alpha, bmb_in<T>(n, x, incx, name), beta, bmb_out<T>(n, y, incy, name));
    bmb_fence();
}

/* x = alpha x, in place. */
template <typename T>
void bmb_scal(int n, T alpha, void *x, int incx, const char *name)
{
    const Vector<T> v = bmb_out<T>(n, x, incx, name);

    BMB_KK(scal, *bmb_space, v, alpha, v);
    bmb_fence();
}

template <typename T>
void bmb_swap(int n, void *x, int incx, void *y, int incy, const char *name)
{
    BMB_KK(swap, *bmb_space, bmb_out<T>(n, x, incx, name), bmb_out<T>(n, y, incy, name));
    bmb_fence();
}

/* KokkosBlas counts from 1, CBLAS from 0; 0 for no element in either.
 * Real only: for a complex vector KokkosBlas takes the modulus, where
 * BLAS takes |re| + |im|, another answer. */
template <typename T>
std::size_t bmb_iamax(int n, const void *x, int incx, const char *name)
{
    const std::size_t i = BMB_KK(iamax, *bmb_space, bmb_in<T>(n, x, incx, name));

    return i > 0 ? i - 1 : 0;
}

/* c and s as rank-0 views over the caller's values, none allocated in
 * the call. */
template <typename T>
void bmb_rot(int n, void *x, int incx, void *y, int incy, T c, T s, const char *name)
{
    const Kokkos::View<T, Kokkos::HostSpace, Unmanaged> vc(&c), vs(&s);

    BMB_KK(rot, *bmb_space, bmb_out<T>(n, x, incx, name), bmb_out<T>(n, y, incy, name), vc, vs);
    bmb_fence();
}

/* Levels 2 and 3 (#369): a matrix is a view of the caller's storage, its
 * leading dimension the layout's stride. Row-major is LayoutRight,
 * column-major LayoutLeft: Kokkos Kernels instantiates either (its ETI is
 * not exclusive), and its TPL path takes either, so a row-major run is
 * what a Kokkos code with row-major data gets, on both paths. A row-major
 * conjugate transpose (y = A^H x) would be, transposed to column-major, a
 * conjugate without transpose, which neither BLAS nor KokkosBlas has. */
template <typename T, typename L>
using Matrix = Kokkos::View<T **, L, Kokkos::HostSpace, Unmanaged>;

template <typename T, typename L>
Matrix<T, L> bmb_matrix(const void *a, int rows, int cols, int ld)
{
    L layout(static_cast<std::size_t>(rows), static_cast<std::size_t>(cols));

    layout.stride = static_cast<std::size_t>(ld);
    return Matrix<T, L>(static_cast<T *>(const_cast<void *>(a)), layout);
}

/* Runs f with the layout the order gives: f.template operator()<L>(). */
template <typename F>
void bmb_order(CBLAS_ORDER order, F &&f)
{
    if (order == CblasRowMajor) {
        f.template operator()<Kokkos::LayoutRight>();
    } else {
        f.template operator()<Kokkos::LayoutLeft>();
    }
}

const char *bmb_trans(CBLAS_TRANSPOSE t)
{
    return t == CblasNoTrans ? "N" : t == CblasTrans ? "T" : "C";
}

const char *bmb_uplo(CBLAS_UPLO u)
{
    return u == CblasUpper ? "U" : "L";
}

/* y = alpha op(A) x + beta y, A m x n. */
template <typename T>
void bmb_gemv(CBLAS_ORDER order, CBLAS_TRANSPOSE ta, int m, int n, T alpha, const void *a, int lda,
              const void *x, int incx, T beta, void *y, int incy, const char *name)
{
    const int lx = ta == CblasNoTrans ? n : m, ly = ta == CblasNoTrans ? m : n;

    bmb_order(order, [&]<typename L>() {
        BMB_KK(gemv, *bmb_space, bmb_trans(ta), alpha, bmb_matrix<T, L>(a, m, n, lda),
                         bmb_in<T>(lx, x, incx, name), beta, bmb_out<T>(ly, y, incy, name));
    });
    bmb_fence();
}

/* A += alpha x y^T, or x y^H with "H" (gerc). */
template <typename T>
void bmb_ger(CBLAS_ORDER order, const char *h, int m, int n, T alpha, const void *x, int incx, const void *y,
             int incy, void *a, int lda, const char *name)
{
    bmb_order(order, [&]<typename L>() {
        BMB_KK(ger, *bmb_space, h, alpha, bmb_in<T>(m, x, incx, name), bmb_in<T>(n, y, incy, name),
                        bmb_matrix<T, L>(a, m, n, lda));
    });
    bmb_fence();
}

/* A += alpha x x^T, or x x^H with "H" (her), the uplo triangle. */
template <typename T>
void bmb_syr(CBLAS_ORDER order, const char *h, CBLAS_UPLO uplo, int n, T alpha, const void *x, int incx, void *a,
             int lda, const char *name)
{
    bmb_order(order, [&]<typename L>() {
        BMB_KK(syr, *bmb_space, h, bmb_uplo(uplo), alpha, bmb_in<T>(n, x, incx, name),
                        bmb_matrix<T, L>(a, n, n, lda));
    });
    bmb_fence();
}

/* A += alpha x y^T + alpha y x^T, or its Hermitian form with "H" (her2). */
template <typename T>
void bmb_syr2(CBLAS_ORDER order, const char *h, CBLAS_UPLO uplo, int n, T alpha, const void *x, int incx,
              const void *y, int incy, void *a, int lda, const char *name)
{
    bmb_order(order, [&]<typename L>() {
        BMB_KK(syr2, *bmb_space, h, bmb_uplo(uplo), alpha, bmb_in<T>(n, x, incx, name),
                         bmb_in<T>(n, y, incy, name), bmb_matrix<T, L>(a, n, n, lda));
    });
    bmb_fence();
}

/* C = alpha op(A) op(B) + beta C, C m x n, op(A) m x k. */
template <typename T>
void bmb_gemm(CBLAS_ORDER order, CBLAS_TRANSPOSE ta, CBLAS_TRANSPOSE tb, int m, int n, int k, T alpha,
              const void *a, int lda, const void *b, int ldb, T beta, void *c, int ldc)
{
    const bool na = ta == CblasNoTrans, nb = tb == CblasNoTrans;

    bmb_order(order, [&]<typename L>() {
        BMB_KK(gemm, *bmb_space, bmb_trans(ta), bmb_trans(tb), alpha,
                         bmb_matrix<T, L>(a, na ? m : k, na ? k : m, lda),
                         bmb_matrix<T, L>(b, nb ? k : n, nb ? n : k, ldb), beta, bmb_matrix<T, L>(c, m, n, ldc));
    });
    bmb_fence();
}

/* B = alpha op(A) B or alpha B op(A) (trmm), or its solve (trsm), B m x n,
 * A triangular m x m on the left, n x n on the right. */
template <typename T, bool Solve>
void bmb_tr(CBLAS_ORDER order, CBLAS_SIDE side, CBLAS_UPLO uplo, CBLAS_TRANSPOSE ta, CBLAS_DIAG diag, int m, int n,
            T alpha, const void *a, int lda, void *b, int ldb)
{
    const int na = side == CblasLeft ? m : n;
    const char *sd = side == CblasLeft ? "L" : "R", *dg = diag == CblasUnit ? "U" : "N";

    bmb_order(order, [&]<typename L>() {
        const Matrix<T, L> va = bmb_matrix<T, L>(a, na, na, lda), vb = bmb_matrix<T, L>(b, m, n, ldb);

        if constexpr (Solve) {
            BMB_KK(trsm, *bmb_space, sd, bmb_uplo(uplo), bmb_trans(ta), dg, alpha, va, vb);
        } else {
            BMB_KK(trmm, *bmb_space, sd, bmb_uplo(uplo), bmb_trans(ta), dg, alpha, va, vb);
        }
    });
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

/* Which path the KokkosBlas calls take (#370), from the profiling regions
 * Kokkos Kernels opens around each: "KokkosBlas::gemm[TPL_BLAS,double]"
 * around a TPL's call, "KokkosBlas::gemm[ETI]" or "[noETI]" around its
 * own kernel. Which one a call takes is not the build's alone: a TPL's
 * wrapper hands some calls back to the kernel (her with a row-major
 * matrix, a complex syr with "T"), opening the kernel's region inside its
 * own, and a routine can call another (gemm of one column, gemv). So the
 * regions with no KokkosBlas region inside them say what ran. */
struct bmb_region {
    unsigned int path; /* BMB_KOKKOS_*, 0 for a region not KokkosBlas's */
    bool outer;        /* a KokkosBlas region was opened inside it */
};

constexpr int bmb_region_most = 64;
bmb_region bmb_regions[bmb_region_most];
int bmb_region_depth;
unsigned int bmb_paths;

/* A Kokkos Tools library's own region callbacks (KOKKOS_TOOLS_LIBS), set
 * aside while the watch runs, called from it, and put back when it stops
 * (#415): a profiler sees every region, watched or not. */
bool bmb_watching;
Kokkos_Profiling_pushFunction bmb_tool_push;
Kokkos_Profiling_popFunction bmb_tool_pop;

void bmb_push(const char *name)
{
    if (bmb_tool_push != nullptr) {
        bmb_tool_push(name);
    }
    const bool blas = std::strncmp(name, "KokkosBlas::", 12) == 0;

    if (blas && bmb_region_depth > 0 && bmb_region_depth <= bmb_region_most) { /* GCOVR_EXCL_BR_LINE: more than 64 nested regions, which Kokkos Kernels never opens */
        bmb_regions[bmb_region_depth - 1].outer = true;
    }
    if (bmb_region_depth < bmb_region_most) { /* GCOVR_EXCL_BR_LINE: more than 64 nested regions, which Kokkos Kernels never opens */
        bmb_regions[bmb_region_depth] = {
            blas ? (std::strstr(name, "[TPL_") != nullptr ? BMB_KOKKOS_TPL : BMB_KOKKOS_NATIVE) : 0u, false}; /* GCOVR_EXCL_BR_LINE: a TPL's region, in the tpl-blas leg, which no coverage job is */
    }
    bmb_region_depth++;
}

void bmb_pop()
{
    if (bmb_tool_pop != nullptr) {
        bmb_tool_pop();
    }
    if (bmb_region_depth == 0) { /* GCOVR_EXCL_BR_LINE: a pop without its push; Kokkos pairs them */
        return; /* GCOVR_EXCL_LINE: a pop without its push; Kokkos pairs them */
    }
    bmb_region_depth--;
    if (bmb_region_depth < bmb_region_most && !bmb_regions[bmb_region_depth].outer) { /* GCOVR_EXCL_BR_LINE: more than 64 nested regions, which Kokkos Kernels never opens */
        bmb_paths |= bmb_regions[bmb_region_depth].path;
    }
}

/* A call the TPL takes runs on the library's own threads, not on the
 * instance's: OpenBLAS's pool, all the cores unless told (#370). So the
 * library is told the count, as the benchmark tells it when it is the
 * backend, by its own call where it has one (BLIS's takes a dim_t, #415);
 * and an OpenMP library by OpenMP's, which a Kokkos::OpenMP instance does
 * not change, looked up where Kokkos has no OpenMP of its own (ArmPL
 * under Serial, one thread). */
void bmb_tpl_threads(unsigned int count)
{
#if defined(KOKKOSKERNELS_ENABLE_TPL_BLAS) || defined(KOKKOSKERNELS_ENABLE_TPL_MKL) \
    || defined(KOKKOSKERNELS_ENABLE_TPL_ARMPL)
    using set_t = void (*)(int);
    using set_dim_t = void (*)(std::int64_t);
    const char *const names[] = {"openblas_set_num_threads", "MKL_Set_Num_Threads"
#if !defined(KOKKOS_ENABLE_OPENMP)
                                 ,
                                 "omp_set_num_threads"
#endif
    };

    for (const char *name : names) {
        if (const auto set = reinterpret_cast<set_t>(dlsym(RTLD_DEFAULT, name)); set != nullptr) {
            set(static_cast<int>(count));
        }
    }
    if (const auto set = reinterpret_cast<set_dim_t>(dlsym(RTLD_DEFAULT, "bli_thread_set_num_threads"));
        set != nullptr) {
        set(static_cast<std::int64_t>(count));
    }
#if defined(KOKKOS_ENABLE_OPENMP)
    omp_set_num_threads(static_cast<int>(count));
#endif
#else
    (void) count;
#endif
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

/* BMB_KOKKOS_NATIVE (#380): 1 forces Kokkos Kernels' own kernels, 0 or
 * unset leaves the choice to it; anything else is refused (#415), as is 1
 * where configure found no dispatch classes of the shape this build
 * calls. Before anything is printed. */
int bmb_kokkos_check_native(void)
{
    const char *native = std::getenv("BMB_KOKKOS_NATIVE");

    if (native == nullptr || native[0] == '\0' || std::strcmp(native, "0") == 0) {
        return 0;
    }
    if (std::strcmp(native, "1") != 0) {
        std::fprintf(stderr, "BMB_KOKKOS_NATIVE=\"%.32s\": 1 runs Kokkos Kernels' own kernels, 0 or unset what it "
                             "chooses; nothing else.\n", native);
        return -1;
    }
#if !defined(BMB_KOKKOS_IMPL)
    std::fprintf(stderr, "BMB_KOKKOS_NATIVE=1: this Kokkos Kernels' dispatch classes are not of the shape this "
                         "build calls (configure said so); its own kernels cannot be forced.\n");
    return -1;
#else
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
    bmb_tpl_threads(count);
}

int bmb_kokkos_concurrency(void)
{
    return bmb_space ? bmb_space->concurrency() : 0;
}

const char *bmb_kokkos_space(void)
{
    return Space::name();
}

unsigned int bmb_kokkos_watch(int on)
{
    const unsigned int paths = bmb_paths;

    bmb_paths = 0;
    bmb_region_depth = 0;
    if (on && !bmb_watching) {
        const Kokkos::Tools::Experimental::EventSet tool = Kokkos::Tools::Experimental::get_callbacks();

        bmb_tool_push = tool.push_region;
        bmb_tool_pop = tool.pop_region;
        Kokkos::Tools::Experimental::set_push_region_callback(bmb_push);
        Kokkos::Tools::Experimental::set_pop_region_callback(bmb_pop);
    } else if (!on && bmb_watching) {
        Kokkos::Tools::Experimental::set_push_region_callback(bmb_tool_push);
        Kokkos::Tools::Experimental::set_pop_region_callback(bmb_tool_pop);
        bmb_tool_push = nullptr;
        bmb_tool_pop = nullptr;
    }
    bmb_watching = on != 0;
    return on ? 0 : paths;
}

const char *bmb_kokkos_tpl(void)
{
#if defined(KOKKOSKERNELS_ENABLE_TPL_BLAS) || defined(KOKKOSKERNELS_ENABLE_TPL_MKL) \
    || defined(KOKKOSKERNELS_ENABLE_TPL_ARMPL)
    static char name[96];

    if (name[0] == '\0') {
        /* OpenBLAS says its version: "OpenBLAS 0.3.34 DYNAMIC_ARCH ...",
         * of which the first two words. Another library, by the file the
         * BLAS symbol came from. */
        using config_t = char *(*) (void);
        const auto config = reinterpret_cast<config_t>(dlsym(RTLD_DEFAULT, "openblas_get_config"));
        Dl_info info;
        void *gemm = dlsym(RTLD_DEFAULT, "dgemm_");

        if (config != nullptr) {
            std::snprintf(name, sizeof(name), "%s", config());
            if (char *end = std::strchr(name, ' '); end != nullptr && (end = std::strchr(end + 1, ' ')) != nullptr) {
                *end = '\0';
            }
        } else if (gemm != nullptr && dladdr(gemm, &info) != 0 && info.dli_fname != nullptr) {
            const char *slash = std::strrchr(info.dli_fname, '/');

            std::snprintf(name, sizeof(name), "%s", slash != nullptr ? slash + 1 : info.dli_fname);
        } else {
            std::snprintf(name, sizeof(name), "an unknown library");
        }
        /* From outside, and bound for comment lines (# backend:, # path:):
         * up to the first character that is not printable ASCII. */
        for (char *c = name; *c != '\0'; c++) {
            if (*c < ' ' || *c > '~') {
                *c = '\0';
                break;
            }
        }
    }
    return name;
#else
    return nullptr;
#endif
}

const char *bmb_kokkos_version(void)
{
    static char version[256];

    if (version[0] == '\0') {
        char tpl[128];

        /* The TPL, and the library behind it (#370). */
#if defined(KOKKOSKERNELS_ENABLE_TPL_MKL)
        std::snprintf(tpl, sizeof(tpl), "TPL MKL (%s)", bmb_kokkos_tpl());
#elif defined(KOKKOSKERNELS_ENABLE_TPL_ARMPL)
        std::snprintf(tpl, sizeof(tpl), "TPL ArmPL (%s)", bmb_kokkos_tpl());
#elif defined(KOKKOSKERNELS_ENABLE_TPL_BLAS)
        std::snprintf(tpl, sizeof(tpl), "TPL BLAS (%s)", bmb_kokkos_tpl());
#else
        std::snprintf(tpl, sizeof(tpl), "no TPL");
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

/* Levels 2 and 3 (#369): gemv, ger (geru, gerc), syr and syr2 (her and her2
 * through "H"), gemm, trmm and trsm, every precision KokkosBlas has. */

void cblas_sgemv(const CBLAS_ORDER order, const CBLAS_TRANSPOSE TransA, const int M, const int N,
                 const float alpha, const float *A, const int lda, const float *X, const int incX,
                 const float beta, float *Y, const int incY)
{
    bmb_gemv<float>(order, TransA, M, N, alpha, A, lda, X, incX, beta, Y, incY, "cblas_sgemv");
}

void cblas_sgemm(const CBLAS_ORDER Order, const CBLAS_TRANSPOSE TransA, const CBLAS_TRANSPOSE TransB,
                 const int M, const int N, const int K, const float alpha, const float *A, const int lda,
                 const float *B, const int ldb, const float beta, float *C, const int ldc)
{
    bmb_gemm<float>(Order, TransA, TransB, M, N, K, alpha, A, lda, B, ldb, beta, C, ldc);
}

void cblas_strmm(const CBLAS_ORDER Order, const CBLAS_SIDE Side, const CBLAS_UPLO Uplo,
                 const CBLAS_TRANSPOSE TransA, const CBLAS_DIAG Diag, const int M, const int N,
                 const float alpha, const float *A, const int lda, float *B, const int ldb)
{
    bmb_tr<float, false>(Order, Side, Uplo, TransA, Diag, M, N, alpha, A, lda, B, ldb);
}

void cblas_strsm(const CBLAS_ORDER Order, const CBLAS_SIDE Side, const CBLAS_UPLO Uplo,
                 const CBLAS_TRANSPOSE TransA, const CBLAS_DIAG Diag, const int M, const int N,
                 const float alpha, const float *A, const int lda, float *B, const int ldb)
{
    bmb_tr<float, true>(Order, Side, Uplo, TransA, Diag, M, N, alpha, A, lda, B, ldb);
}

void cblas_dgemv(const CBLAS_ORDER order, const CBLAS_TRANSPOSE TransA, const int M, const int N,
                 const double alpha, const double *A, const int lda, const double *X, const int incX,
                 const double beta, double *Y, const int incY)
{
    bmb_gemv<double>(order, TransA, M, N, alpha, A, lda, X, incX, beta, Y, incY, "cblas_dgemv");
}

void cblas_dgemm(const CBLAS_ORDER Order, const CBLAS_TRANSPOSE TransA, const CBLAS_TRANSPOSE TransB,
                 const int M, const int N, const int K, const double alpha, const double *A, const int lda,
                 const double *B, const int ldb, const double beta, double *C, const int ldc)
{
    bmb_gemm<double>(Order, TransA, TransB, M, N, K, alpha, A, lda, B, ldb, beta, C, ldc);
}

void cblas_dtrmm(const CBLAS_ORDER Order, const CBLAS_SIDE Side, const CBLAS_UPLO Uplo,
                 const CBLAS_TRANSPOSE TransA, const CBLAS_DIAG Diag, const int M, const int N,
                 const double alpha, const double *A, const int lda, double *B, const int ldb)
{
    bmb_tr<double, false>(Order, Side, Uplo, TransA, Diag, M, N, alpha, A, lda, B, ldb);
}

void cblas_dtrsm(const CBLAS_ORDER Order, const CBLAS_SIDE Side, const CBLAS_UPLO Uplo,
                 const CBLAS_TRANSPOSE TransA, const CBLAS_DIAG Diag, const int M, const int N,
                 const double alpha, const double *A, const int lda, double *B, const int ldb)
{
    bmb_tr<double, true>(Order, Side, Uplo, TransA, Diag, M, N, alpha, A, lda, B, ldb);
}

void cblas_cgemv(const CBLAS_ORDER order, const CBLAS_TRANSPOSE TransA, const int M, const int N,
                 const void *alpha, const void *A, const int lda, const void *X, const int incX,
                 const void *beta, void *Y, const int incY)
{
    bmb_gemv<Complex>(order, TransA, M, N, bmb_scalar<Complex>(alpha), A, lda, X, incX,
                      bmb_scalar<Complex>(beta), Y, incY, "cblas_cgemv");
}

void cblas_cgemm(const CBLAS_ORDER Order, const CBLAS_TRANSPOSE TransA, const CBLAS_TRANSPOSE TransB,
                 const int M, const int N, const int K, const void *alpha, const void *A, const int lda,
                 const void *B, const int ldb, const void *beta, void *C, const int ldc)
{
    bmb_gemm<Complex>(Order, TransA, TransB, M, N, K, bmb_scalar<Complex>(alpha), A, lda, B, ldb,
                      bmb_scalar<Complex>(beta), C, ldc);
}

void cblas_ctrmm(const CBLAS_ORDER Order, const CBLAS_SIDE Side, const CBLAS_UPLO Uplo,
                 const CBLAS_TRANSPOSE TransA, const CBLAS_DIAG Diag, const int M, const int N,
                 const void *alpha, const void *A, const int lda, void *B, const int ldb)
{
    bmb_tr<Complex, false>(Order, Side, Uplo, TransA, Diag, M, N, bmb_scalar<Complex>(alpha), A, lda, B, ldb);
}

void cblas_ctrsm(const CBLAS_ORDER Order, const CBLAS_SIDE Side, const CBLAS_UPLO Uplo,
                 const CBLAS_TRANSPOSE TransA, const CBLAS_DIAG Diag, const int M, const int N,
                 const void *alpha, const void *A, const int lda, void *B, const int ldb)
{
    bmb_tr<Complex, true>(Order, Side, Uplo, TransA, Diag, M, N, bmb_scalar<Complex>(alpha), A, lda, B, ldb);
}

void cblas_zgemv(const CBLAS_ORDER order, const CBLAS_TRANSPOSE TransA, const int M, const int N,
                 const void *alpha, const void *A, const int lda, const void *X, const int incX,
                 const void *beta, void *Y, const int incY)
{
    bmb_gemv<Complex16>(order, TransA, M, N, bmb_scalar<Complex16>(alpha), A, lda, X, incX,
                        bmb_scalar<Complex16>(beta), Y, incY, "cblas_zgemv");
}

void cblas_zgemm(const CBLAS_ORDER Order, const CBLAS_TRANSPOSE TransA, const CBLAS_TRANSPOSE TransB,
                 const int M, const int N, const int K, const void *alpha, const void *A, const int lda,
                 const void *B, const int ldb, const void *beta, void *C, const int ldc)
{
    bmb_gemm<Complex16>(Order, TransA, TransB, M, N, K, bmb_scalar<Complex16>(alpha), A, lda, B, ldb,
                        bmb_scalar<Complex16>(beta), C, ldc);
}

void cblas_ztrmm(const CBLAS_ORDER Order, const CBLAS_SIDE Side, const CBLAS_UPLO Uplo,
                 const CBLAS_TRANSPOSE TransA, const CBLAS_DIAG Diag, const int M, const int N,
                 const void *alpha, const void *A, const int lda, void *B, const int ldb)
{
    bmb_tr<Complex16, false>(Order, Side, Uplo, TransA, Diag, M, N, bmb_scalar<Complex16>(alpha), A, lda, B, ldb);
}

void cblas_ztrsm(const CBLAS_ORDER Order, const CBLAS_SIDE Side, const CBLAS_UPLO Uplo,
                 const CBLAS_TRANSPOSE TransA, const CBLAS_DIAG Diag, const int M, const int N,
                 const void *alpha, const void *A, const int lda, void *B, const int ldb)
{
    bmb_tr<Complex16, true>(Order, Side, Uplo, TransA, Diag, M, N, bmb_scalar<Complex16>(alpha), A, lda, B, ldb);
}

void cblas_sger(const CBLAS_ORDER order, const int M, const int N, const float alpha, const float *X,
                const int incX, const float *Y, const int incY, float *A, const int lda)
{
    bmb_ger<float>(order, "T", M, N, alpha, X, incX, Y, incY, A, lda, "cblas_sger");
}

void cblas_ssyr(const CBLAS_ORDER order, const CBLAS_UPLO Uplo, const int N, const float alpha, const float *X,
                const int incX, float *A, const int lda)
{
    bmb_syr<float>(order, "T", Uplo, N, alpha, X, incX, A, lda, "cblas_ssyr");
}

void cblas_ssyr2(const CBLAS_ORDER order, const CBLAS_UPLO Uplo, const int N, const float alpha, const float *X,
                 const int incX, const float *Y, const int incY, float *A, const int lda)
{
    bmb_syr2<float>(order, "T", Uplo, N, alpha, X, incX, Y, incY, A, lda, "cblas_ssyr2");
}

void cblas_dger(const CBLAS_ORDER order, const int M, const int N, const double alpha, const double *X,
                const int incX, const double *Y, const int incY, double *A, const int lda)
{
    bmb_ger<double>(order, "T", M, N, alpha, X, incX, Y, incY, A, lda, "cblas_dger");
}

void cblas_dsyr(const CBLAS_ORDER order, const CBLAS_UPLO Uplo, const int N, const double alpha, const double *X,
                const int incX, double *A, const int lda)
{
    bmb_syr<double>(order, "T", Uplo, N, alpha, X, incX, A, lda, "cblas_dsyr");
}

void cblas_dsyr2(const CBLAS_ORDER order, const CBLAS_UPLO Uplo, const int N, const double alpha, const double *X,
                 const int incX, const double *Y, const int incY, double *A, const int lda)
{
    bmb_syr2<double>(order, "T", Uplo, N, alpha, X, incX, Y, incY, A, lda, "cblas_dsyr2");
}

void cblas_cgeru(const CBLAS_ORDER order, const int M, const int N, const void *alpha, const void *X,
                 const int incX, const void *Y, const int incY, void *A, const int lda)
{
    bmb_ger<Complex>(order, "T", M, N, bmb_scalar<Complex>(alpha), X, incX, Y, incY, A, lda, "cblas_cgeru");
}

void cblas_cgerc(const CBLAS_ORDER order, const int M, const int N, const void *alpha, const void *X,
                 const int incX, const void *Y, const int incY, void *A, const int lda)
{
    bmb_ger<Complex>(order, "H", M, N, bmb_scalar<Complex>(alpha), X, incX, Y, incY, A, lda, "cblas_cgerc");
}

/* her's alpha is real. */
void cblas_cher(const CBLAS_ORDER order, const CBLAS_UPLO Uplo, const int N, const float alpha, const void *X,
                const int incX, void *A, const int lda)
{
    bmb_syr<Complex>(order, "H", Uplo, N, Complex(alpha), X, incX, A, lda, "cblas_cher");
}

void cblas_cher2(const CBLAS_ORDER order, const CBLAS_UPLO Uplo, const int N, const void *alpha, const void *X,
                 const int incX, const void *Y, const int incY, void *A, const int lda)
{
    bmb_syr2<Complex>(order, "H", Uplo, N, bmb_scalar<Complex>(alpha), X, incX, Y, incY, A, lda, "cblas_cher2");
}

void cblas_zgeru(const CBLAS_ORDER order, const int M, const int N, const void *alpha, const void *X,
                 const int incX, const void *Y, const int incY, void *A, const int lda)
{
    bmb_ger<Complex16>(order, "T", M, N, bmb_scalar<Complex16>(alpha), X, incX, Y, incY, A, lda, "cblas_zgeru");
}

void cblas_zgerc(const CBLAS_ORDER order, const int M, const int N, const void *alpha, const void *X,
                 const int incX, const void *Y, const int incY, void *A, const int lda)
{
    bmb_ger<Complex16>(order, "H", M, N, bmb_scalar<Complex16>(alpha), X, incX, Y, incY, A, lda, "cblas_zgerc");
}

/* her's alpha is real. */
void cblas_zher(const CBLAS_ORDER order, const CBLAS_UPLO Uplo, const int N, const double alpha, const void *X,
                const int incX, void *A, const int lda)
{
    bmb_syr<Complex16>(order, "H", Uplo, N, Complex16(alpha), X, incX, A, lda, "cblas_zher");
}

void cblas_zher2(const CBLAS_ORDER order, const CBLAS_UPLO Uplo, const int N, const void *alpha, const void *X,
                 const int incX, const void *Y, const int incY, void *A, const int lda)
{
    bmb_syr2<Complex16>(order, "H", Uplo, N, bmb_scalar<Complex16>(alpha), X, incX, Y, incY, A, lda, "cblas_zher2");
}

} // extern "C"
