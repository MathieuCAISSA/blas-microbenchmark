#include <config.h>

#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bmb_threads.h"
#include "bmb_build.h"
#include "bmb_log.h"

#if defined(BMB_NO_THREAD_CONTROL)
/* Backend with no runtime thread-count API and no thread-count environment
 * variable of its own (netlib reference BLAS): nothing to set, nothing to
 * reconcile. */
#elif defined(BMB_BACKEND_KOKKOS_KERNELS)
/* Kokkos Kernels (#367): each call runs on an instance of the count's
 * threads. Kokkos's own variable
 * first, then OpenMP's, which its OpenMP backend reads when the first is
 * unset. Kokkos starts on the first point, outside the timing. */
#include "../kokkos/bmb_kokkos.h"
/* A Kokkos without OpenMP runs on one thread, and reads neither (#415):
 * OMP_NUM_THREADS=8, which a batch job often sets, would have asked it
 * for 8 and been refused. */
#if !defined(BMB_ONE_THREAD)
#define BMB_THREAD_ENV_VARS "KOKKOS_NUM_THREADS", "OMP_NUM_THREADS"
#endif
#elif defined(HAVE_FLEXIBLAS_API)
/* FlexiBLAS passes the thread count on to the library it loaded, and has
 * no variable of its own: which ones apply is known only at run time. */
extern void flexiblas_set_num_threads(int num);
#define BMB_THREAD_ENV_AT_RUN_TIME
#elif defined(HAVE_MKL_DOMAIN_SET_NUM_THREADS)
#include <mkl_service.h>
/* The count is set for MKL's BLAS domain, the highest of its controls:
 * above MKL_DOMAIN_NUM_THREADS, MKL_NUM_THREADS and OMP_NUM_THREADS, so
 * that the count recorded is the one MKL was given. Without -t, MKL's own
 * order gives it: MKL_NUM_THREADS, then OMP_NUM_THREADS. */
#define BMB_THREAD_ENV_VARS "MKL_NUM_THREADS", "OMP_NUM_THREADS"
#elif defined(HAVE_BLI_THREAD_SET_NUM_THREADS)
#include <stdint.h>
/* dim_t defaults to a 64-bit type in BLIS regardless of the CBLAS
 * integer width (BLIS_BLAS_INT_TYPE_SIZE), so declare it explicitly
 * rather than pulling in the full blis.h. */
extern void bli_thread_set_num_threads(int64_t n_threads);
/* BLIS reads BLIS_NUM_THREADS first and falls back to OMP_NUM_THREADS. */
#define BMB_THREAD_ENV_VARS "BLIS_NUM_THREADS", "OMP_NUM_THREADS"
#elif defined(HAVE_OPENBLAS_SET_NUM_THREADS)
extern void openblas_set_num_threads(int num_threads);
/* Same order OpenBLAS itself uses in blas_get_cpu_number(): its own
 * variable, then the GotoBLAS one it inherited, then OMP_NUM_THREADS.
 * Reconciling only the first would let `OMP_NUM_THREADS=4 bmb_dgemm`
 * report a single-threaded run with no warning at all. */
#define BMB_THREAD_ENV_VARS "OPENBLAS_NUM_THREADS", "GOTO_NUM_THREADS", "OMP_NUM_THREADS"
#elif defined(HAVE_OMP_SET_NUM_THREADS)
#include <omp.h>
#define BMB_THREAD_ENV_VARS "OMP_NUM_THREADS"
#endif

#if defined(BMB_THREAD_ENV_AT_RUN_TIME)
/* The variables of the library FlexiBLAS loaded, in that library's order
 * (see below); reference BLAS has none. */
static const char *const *bmb_thread_env_vars(size_t *count)
{
    static const char *const openblas[] = {"OPENBLAS_NUM_THREADS", "GOTO_NUM_THREADS", "OMP_NUM_THREADS"};
    static const char *const blis[] = {"BLIS_NUM_THREADS", "OMP_NUM_THREADS"};
    static const char *const omp[] = {"OMP_NUM_THREADS"};
    const char *backend = bmb_build_backend();

    if (strncmp(backend, "flexiblas/openblas", 18) == 0) {
        *count = sizeof(openblas) / sizeof(openblas[0]);
        return openblas;
    }
    if (strncmp(backend, "flexiblas/blis", 14) == 0) {
        *count = sizeof(blis) / sizeof(blis[0]);
        return blis;
    }
    *count = (strncmp(backend, "flexiblas/netlib", 16) == 0) ? 0 : 1;
    return omp;
}
#elif defined(BMB_THREAD_ENV_VARS)
static const char *const *bmb_thread_env_vars(size_t *count)
{
    static const char *const vars[] = { BMB_THREAD_ENV_VARS };

    *count = sizeof(vars) / sizeof(vars[0]);
    return vars;
}
#endif

void bmb_threads_set(unsigned int count)
{
#if defined(BMB_NO_THREAD_CONTROL)
    (void) count;
#elif defined(BMB_BACKEND_KOKKOS_KERNELS)
    bmb_kokkos_set_threads(count);
#elif defined(HAVE_FLEXIBLAS_API)
    flexiblas_set_num_threads((int) count);
#elif defined(HAVE_MKL_DOMAIN_SET_NUM_THREADS)
    mkl_domain_set_num_threads((int) count, MKL_DOMAIN_BLAS);
#elif defined(HAVE_BLI_THREAD_SET_NUM_THREADS)
    bli_thread_set_num_threads((int64_t) count);
#elif defined(HAVE_OPENBLAS_SET_NUM_THREADS)
    openblas_set_num_threads((int) count);
#elif defined(HAVE_OMP_SET_NUM_THREADS)
    omp_set_num_threads((int) count);
#else
    (void) count;
#endif
}

void bmb_threads_resolve(bmb_options_t *opts)
{
#if defined(BMB_THREAD_ENV_VARS) || defined(BMB_THREAD_ENV_AT_RUN_TIME)
    size_t n;
    const char *const *env_vars = bmb_thread_env_vars(&n);
    size_t i;

#if defined(HAVE_MKL_DOMAIN_SET_NUM_THREADS)
    /* Its BLAS entry would be overridden by the count set for that domain,
     * and its syntax (MKL_DOMAIN_BLAS=4, ...) is not a count to record. */
    {
        const char *domain = getenv("MKL_DOMAIN_NUM_THREADS");

        if (domain != NULL && domain[0] != '\0') {
            bmb_log_warning("MKL_DOMAIN_NUM_THREADS is ignored for BLAS: the thread count is "
                            "set by -t, or else MKL_NUM_THREADS or OMP_NUM_THREADS.");
        }
    }
#endif

    /* The backend's own precedence order, so the variable reported here is
     * the one it would actually have obeyed. */
    for (i = 0; i < n; i++) {
        const char *env_val = getenv(env_vars[i]);
        unsigned long env_count;
        char *endptr;

        if (env_val == NULL || env_val[0] == '\0') {
            continue;
        }

        /* A plain positive decimal, no larger than the int the library
         * takes. strtoul alone would turn "-2" into 4294967294 threads,
         * and the run would be labelled with it. */
        errno = 0;
        env_count = strtoul(env_val, &endptr, 10);
        if (env_val[0] < '0' || env_val[0] > '9' || *endptr != '\0' || errno != 0
            || env_count == 0 || env_count > (unsigned long) INT_MAX) {
            char msg[256];

            snprintf(msg, sizeof(msg),
                     "%s=\"%.32s\" is not a number of threads; ignored.", env_vars[i], env_val);
            bmb_log_warning(msg);
            continue;
        }

        if (opts->thread_count_set) {
            if (opts->thread_count.count != 1
                || opts->thread_count.values[0] != (size_t) env_count) {
                char requested[128];
                char msg[256];

                bmb_range_describe(&opts->thread_count, requested, sizeof(requested));
                snprintf(msg, sizeof(msg),
                         "%s is ignored! Set to %lu but option -t is set to %s.",
                         env_vars[i], env_count, requested);
                bmb_log_warning(msg);
            }
            return;
        }

        bmb_range_set_single(&opts->thread_count, (size_t) env_count);
        return;
    }
#else
    (void) opts;
#endif
}

int bmb_threads_can_run(const bmb_options_t *opts)
{
#if defined(BMB_BACKEND_KOKKOS_KERNELS)
    size_t most = 1;
    size_t i;

    if (bmb_kokkos_check_native() != 0) {
        return -1;
    }
    for (i = 0; !opts->star && i < opts->thread_count.count; i++) {
        if (opts->thread_count.values[i] > most) {
            most = opts->thread_count.values[i];
        }
    }
    return bmb_kokkos_check_threads((unsigned int) most);
#else
    (void) opts;
    return 0;
#endif
}

void bmb_threads_check_usable(const bmb_options_t *opts, long usable_cpus)
{
#if defined(BMB_THREAD_ENV_VARS) || defined(BMB_THREAD_ENV_AT_RUN_TIME)
    size_t most = 0;
    size_t i;

    /* None is what a library that takes no thread count reads: Netlib,
     * which FlexiBLAS can load. */
    bmb_thread_env_vars(&i);
    if (i == 0) { /* GCOVR_EXCL_BR_LINE: only FlexiBLAS with Netlib loaded has none, which the flexiblas job tests; no coverage build has FlexiBLAS */
        return; /* GCOVR_EXCL_LINE: only FlexiBLAS with Netlib loaded has none, which the flexiblas job tests; no coverage build has FlexiBLAS */
    }
    for (i = 0; i < opts->thread_count.count; i++) {
        if (opts->thread_count.values[i] > most) {
            most = opts->thread_count.values[i];
        }
    }
    if (usable_cpus > 0 && most > (size_t) usable_cpus) {
        char msg[256];

        snprintf(msg, sizeof(msg),
                 "The run uses up to %zu threads, but this process may only run on %ld CPU%s "
                 "(its CPU affinity or its cgroup's CPU quota): the threads will take turns, "
                 "and the timings will show it.",
                 most, usable_cpus, (usable_cpus == 1) ? "" : "s");
        bmb_log_warning(msg);
    }
#else
    (void) opts;
    (void) usable_cpus;
#endif
}
