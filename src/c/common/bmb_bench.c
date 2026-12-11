#define _POSIX_C_SOURCE 200809L

#include <config.h>

#include <limits.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bmb_bench.h"
#include "bmb_build.h"
#include "bmb_input.h"
#include "bmb_log.h"
#include "bmb_machine.h"
#include "bmb_print.h"
#include "bmb_result.h"
#include "bmb_star.h"
#include "bmb_threads.h"
#include "bmb_timer.h"

/* The reported time is the fastest sample, not the mean.
 *
 * A sample is already an average over a whole batch of calls, so the
 * fastest one is not a lucky single call -- it is the batch that ran with
 * the least interference. That matters: a batch lasts long enough that one
 * scheduling hiccup on a busy machine inflates a sample by a factor of
 * fifty, and with a handful of samples that drags the mean with it. Runs
 * of ddot at n=1024 on the development machine gave means of 2949, 396 and
 * 131 ns while their fastest samples were 163, 121 and 127 ns.
 *
 * The median and the quartiles go with it into every output, so that how
 * steady the samples were is never lost (#161); the mean, the standard
 * deviation and the slowest sample are added under -s. */
static int bmb_compare_times(const void *a, const void *b)
{
    const double x = *(const double *) a, y = *(const double *) b;

    return (x > y) - (x < y);
}

static double bmb_quantile(const double *sorted, unsigned int n, double p)
{
    const double h = (double) (n - 1) * p;
    const unsigned int i = (unsigned int) h;

    if (i + 1 >= n) {
        return sorted[n - 1];
    }
    return sorted[i] + (h - (double) i) * (sorted[i + 1] - sorted[i]);
}

/* The median of n sorted samples, computed apart from the quartiles so
 * that two give their mean to the last bit. */
static double bmb_median(const double *sorted, unsigned int n)
{
    return (n % 2 == 1) ? sorted[n / 2] : (sorted[n / 2 - 1] + sorted[n / 2]) / 2.0;
}

void bmb_quartiles(const double *sorted, unsigned int n, double *q1, double *q3)
{
    *q1 = bmb_quantile(sorted, n, 0.25);
    *q3 = bmb_quantile(sorted, n, 0.75);
}

/* Sorts `times`, for the median: the samples are not used afterwards. */
static void bmb_compute_stats(double *times, unsigned int n, bmb_result_row_t *row)
{
    unsigned int i;
    double sum = 0.0;
    double variance = 0.0;

    row->time_s = times[0];
    row->max_s = times[0];
    for (i = 0; i < n; i++) {
        sum += times[i];
        if (times[i] < row->time_s) {
            row->time_s = times[i];
        }
        if (times[i] > row->max_s) {
            row->max_s = times[i];
        }
    }
    row->mean_s = sum / (double) n;

    for (i = 0; i < n; i++) {
        double d = times[i] - row->mean_s;
        variance += d * d;
    }
    /* Population variance (divided by n, not n-1): the n samples are the
     * whole of what was measured, not a sample drawn from it. */
    variance /= (double) n;
    row->stddev_s = sqrt(variance);

    qsort(times, n, sizeof(*times), bmb_compare_times);
    row->median_s = bmb_median(times, n);
    bmb_quartiles(times, n, &row->q1_s, &row->q3_s);
}

/* How many calls go into one timed batch.
 *
 * Wrapping every single call in a pair of clock reads makes the clock part
 * of what gets reported: an empty timed region costs tens of nanoseconds
 * on a typical x86 box, which is the entire duration of a small level 1
 * call. Timing a batch of B calls and dividing by B spreads that cost over
 * the whole batch.
 *
 * B is chosen so a batch lasts about BMB_BATCH_TARGET_S. Anything already
 * longer than that gets B = 1 and is timed exactly as before, so nothing
 * changes for the sizes where the clock was never a problem. */
#define BMB_BATCH_TARGET_S 1.0e-4
#define BMB_BATCH_MAX      1000000u

static unsigned int bmb_batch_from(double per_call)
{
    double batch;

    /* Too short for the clock to resolve at all: take the largest batch
     * and let the second pass work from a real measurement. */
    if (per_call <= 0.0) { /* GCOVR_EXCL_BR_LINE: a call too short for the clock to resolve: not on Linux's nanosecond clock */
        return BMB_BATCH_MAX; /* GCOVR_EXCL_LINE: a call too short for the clock to resolve: not on Linux's nanosecond clock */
    }

    batch = BMB_BATCH_TARGET_S / per_call;
    if (batch <= 1.0) {
        return 1;
    }
    if (batch >= (double) BMB_BATCH_MAX) { /* GCOVR_EXCL_BR_LINE: 10^6 calls in 0.1 ms, a call of 0.1 ns: none is that short */
        return BMB_BATCH_MAX; /* GCOVR_EXCL_LINE: 10^6 calls in 0.1 ms, a call of 0.1 ns: none is that short */
    }
    return (unsigned int) batch;
}

/* The operands a point is timed on: one set, reused from call to call, as
 * a code calling the routine in a loop would; or, under --cache cold
 * (#160), `count` copies of them, each call taking the next, so that the
 * others, used in between, have pushed it out of the caches. */
typedef struct {
    void **ctx;
    unsigned int count;
    unsigned int next;   /* the copy the next call takes */
    int cold;
} bmb_operands_t;

/* How far past the last-level cache the copies other than the one in use
 * reach: twice it, so that what a cache keeps of data it has seen go by
 * is gone too. And how many copies at most, for the smallest sizes, where
 * the operands are a few bytes: past that, a point is partly warm, and a
 * warning says so. */
#define BMB_COLD_REACH    2.0
#define BMB_COLD_MAX_COPIES 16384u

/* The copies --cache cold rotates over at a point: 1 when the operands
 * alone are past the reach, as each call then pushes its own out. */
static unsigned int bmb_cold_copies(const bmb_benchmark_t *bench, size_t dim1, size_t dim2,
                                    unsigned long long llc)
{
    const double footprint = (bench->footprint != NULL) ? bench->footprint(dim1, dim2)
                                                        : bench->bytes(dim1, dim2) / 2.0;
    const double reach = BMB_COLD_REACH * (double) llc;
    double copies;

    if (footprint >= reach) {
        return 1;
    }
    copies = ceil(reach / footprint) + 1.0;
    return (copies > (double) BMB_COLD_MAX_COPIES) ? BMB_COLD_MAX_COPIES : (unsigned int) copies;
}

/* Restores, after a batch, the copies it used, in the order they will be
 * used next: under --cache cold, a reset() before the call would bring
 * the operand it restores back into the cache, so it runs right after the
 * call instead, and the copies used before the next call on this one push
 * it back out. */
static void bmb_reset_used(const bmb_benchmark_t *bench, const bmb_operands_t *ops,
                           unsigned int batch)
{
    const unsigned int used = (batch < ops->count) ? batch : ops->count;
    const unsigned int first = (ops->next + ops->count - used) % ops->count;
    unsigned int j;

    for (j = 0; j < used; j++) {
        bench->reset(ops->ctx[(first + j) % ops->count]);
    }
}

static double bmb_time_batch(const bmb_benchmark_t *bench, bmb_operands_t *ops, unsigned int batch)
{
    double t0, t1;
    unsigned int b;

    if (bench->reset != NULL && !ops->cold) {
        bench->reset(ops->ctx[0]);
    }

    /* One set of operands keeps the loop it always had: a call of a few
     * nanoseconds would carry the rotation's bookkeeping. */
    t0 = bmb_timer_now();
    if (ops->count == 1) {
        for (b = 0; b < batch; b++) {
            bench->call(ops->ctx[0]);
        }
    } else {
        for (b = 0; b < batch; b++) {
            bench->call(ops->ctx[ops->next]);
            if (++ops->next == ops->count) {
                ops->next = 0;
            }
        }
    }
    t1 = bmb_timer_now();

    if (bench->reset != NULL && ops->cold) {
        bmb_reset_used(bench, ops, batch);
    }

    return (t1 - t0) / (double) batch;
}

static unsigned int bmb_choose_batch(const bmb_benchmark_t *bench, bmb_operands_t *ops)
{
    unsigned int batch;

    if (bench->reset_every_call) {
        return 1;
    }

    /* Two passes: the first call is timed individually, so its own reading
     * carries the clock's cost and comes out too high -- which would leave
     * the batch too small and some of that cost still in the result. The
     * second pass re-measures with a real batch, where the cost is already
     * negligible, and lands on the right size. */
    batch = bmb_batch_from(bmb_time_batch(bench, ops, 1));
    if (batch == 1) {
        return 1;
    }

    return bmb_batch_from(bmb_time_batch(bench, ops, batch));
}


/* The point's K under -K (#215), set around each point it applies to; 0
 * when dim1 stands for it. */
static size_t bmb_dim3;

/* --input (#336): the set of files the point being measured reads, and
 * the others (see bmb_in_check()). */
static size_t bmb_in_set;
static size_t bmb_in_count, bmb_in_sets;
/* Copies, not pointers into main's options: CodeQL's
 * cpp/stack-address-escape. */
static char bmb_in_names[BMB_MAX_INPUTS][BMB_MAX_INPUT_NAME + 1];
static const double *bmb_in_values[BMB_MAX_INPUTS];
static bmb_input_file_t *bmb_in_files;     /* set after set */
static bmb_result_input_t *bmb_in_record;  /* the same, for the results */
static size_t (*bmb_in_dims)[4];           /* each set's dim1, 2 and 3 */

/* --verify, for one point: one call on the operands about to be timed,
 * checked against a reference. 0 when the result is right, -2 when it is
 * wrong, -1 when it could not be checked. Under --star, what all the
 * instances agree on: the worst any found, told by the first that found
 * it, which names itself and its CPU (a core of its own may be what
 * computes wrong). */
static int bmb_verify_point(const bmb_benchmark_t *bench, void *ctx,
                            unsigned int thread_count, size_t dim1, size_t dim2)
{
    char what[512];
    char where[256];
    char who[96];
    char msg[1024];
    const int instance = bmb_star_instance();
    int v;
    int worst;
    int first;

    if (instance >= 0) {
        snprintf(who, sizeof(who), "instance %d of %u, on CPU %d", instance, thread_count,
                 bmb_star_cpu());
    } else {
        snprintf(who, sizeof(who), "%u thread%s", thread_count, thread_count == 1 ? "" : "s");
    }
    if (bmb_in_sets != 0) {
        snprintf(who + strlen(who), sizeof(who) - strlen(who), ", --input set %zu", bmb_in_set);
    }
    if (bmb_dim3 != 0) {
        snprintf(where, sizeof(where), "%s, %s %zu, %s %zu, %s %zu, %s",
                 bench->routine_name, bench->dim1_label_dim3, dim1, bench->dim2_label, dim2,
                 bench->dim3_label, bmb_dim3, who);
    } else if (bench->dim2_label != NULL) {
        snprintf(where, sizeof(where), "%s, %s %zu, %s %zu, %s", bench->routine_name,
                 bench->dim1_label, dim1, bench->dim2_label, dim2, who);
    } else {
        snprintf(where, sizeof(where), "%s, %s %zu, %s", bench->routine_name,
                 bench->dim1_label, dim1, who);
    }

    if (bench->reset != NULL) {
        bench->reset(ctx);
    }
    what[0] = '\0';
    v = bench->verify(ctx, what, sizeof(what));
    if (v < 0) {
        snprintf(msg, sizeof(msg), "%s: the result could not be checked (out of memory).", where);
        v = -1;
    } else if (v > 0) {
        snprintf(msg, sizeof(msg), "Wrong result: %s: %s. Nothing measured from here on.", where, what);
        v = -2;
    }

    worst = -(int) bmb_star_max((double) -v);
    if (worst == 0) {
        return 0;
    }
    /* The lowest instance that found the worst: every instance takes part,
     * those that did not find it with an index none has. */
    first = (instance < 0) ? instance
                           : -(int) bmb_star_max(-(double) (v == worst ? instance : BMB_STAR_MAX)); /* GCOVR_EXCL_BR_LINE: under --star, instances that disagree on a check of the same call on the same values */
    if (v == worst && first == instance) { /* GCOVR_EXCL_BR_LINE: under --star, instances that disagree on a check of the same call on the same values */
        bmb_log_error(msg);
    }
    return worst;
}

static void bmb_operands_free(const bmb_benchmark_t *bench, bmb_operands_t *ops)
{
    unsigned int i;

    for (i = 0; i < ops->count; i++) {
        bench->teardown(ops->ctx[i]);
    }
    free(ops->ctx);
}

/* Sets up the operands of a point: one set, or under --cache cold as many
 * copies as bmb_cold_copies() says. 0, or -1 when one could not be made,
 * those already made freed. */
static int bmb_operands_setup(const bmb_benchmark_t *bench, const bmb_options_t *opts,
                              unsigned int thread_count, size_t dim1, size_t dim2,
                              unsigned long long llc, bmb_operands_t *ops)
{
    const unsigned int count = opts->cache_cold ? bmb_cold_copies(bench, dim1, dim2, llc) : 1;

    ops->cold = opts->cache_cold;
    ops->next = 0;
    ops->count = 0;
    ops->ctx = malloc(count * sizeof(*ops->ctx));
    if (ops->ctx == NULL) {
        bmb_log_error("Out of memory while allocating the copies of the operands.");
        return -1;
    }
    while (ops->count < count) {
        void *ctx = bench->setup(dim1, dim2, thread_count);

        if (ctx == NULL) {
            bmb_log_error("Benchmark setup failed (out of memory?); skipping this data point.");
            bmb_operands_free(bench, ops);
            return -1;
        }
        ops->ctx[ops->count++] = ctx;
    }
    return 0;
}

/* What --cache cold could not do at the smallest sizes, said once a run:
 * the copies it is allowed do not reach past the last-level cache. */
static void bmb_warn_partly_warm(const bmb_benchmark_t *bench, size_t dim1, size_t dim2,
                                 unsigned long long llc)
{
    static int warned;
    const double footprint = (bench->footprint != NULL) ? bench->footprint(dim1, dim2)
                                                        : bench->bytes(dim1, dim2) / 2.0;
    char msg[512];

    if (warned || footprint * (double) (BMB_COLD_MAX_COPIES - 1) >= BMB_COLD_REACH * (double) llc) {
        return;
    }
    warned = 1;
    snprintf(msg, sizeof(msg),
             "--cache cold: from %s %zu down, %u copies of the operands do not reach twice the "
             "last-level cache; those points are partly warm (\"copies\" in the results).",
             bench->dim1_label, dim1, BMB_COLD_MAX_COPIES);
    bmb_log_warning(msg);
}

/* The last-level cache --cache cold must reach past, read once a run. */
static unsigned long long bmb_llc;

/* Whether the next point is the first of its thread count, which
 * --warmup-time warms up before (#164). */
static int bmb_warm_pending;

/* The most samples --min-time and --max-spread take at a point: the
 * buffer for them is set aside whole, 800 KB, rather than grown as they
 * come. And the fewest --max-spread judges a spread from. */
#define BMB_MAX_SAMPLES   100000u
#define BMB_SPREAD_SAMPLES 10u

/* Whether the n samples taken, which add up to `total` seconds, are
 * enough (#164): --min-time reached, then --max-spread, unless --max-time
 * is. The spread is the interquartile range over the median, not the
 * coefficient of variation: one preempted sample in thousands keeps a
 * standard deviation, and so the CV, from ever settling. It is judged
 * each time the samples have doubled since it was last, so that sorting
 * them costs O(n log n) in all; *check is when it is next. Sorts
 * `times`, whose order nothing after depends on. */
static int bmb_samples_enough(const bmb_options_t *opts, double *times, unsigned int n,
                              double total, unsigned int *check)
{
    double q1, q3;

    if (total >= opts->max_time) {
        return 1;
    }
    if (total < opts->min_time) {
        return 0;
    }
    if (opts->max_spread <= 0.0) {
        return 1;
    }
    if (n < *check) {
        return 0;
    }
    *check = 2 * n;
    qsort(times, n, sizeof(*times), bmb_compare_times);
    bmb_quartiles(times, n, &q1, &q3);
    return q3 - q1 <= opts->max_spread / 100.0 * bmb_median(times, n);
}

/* The path a point's calls take, where the backend has more than one
 * (#370): watched from the point's start to the end of its first call
 * outside the timing, --verify's, else the first of the warm-up, else the
 * one the batch is chosen by; no call is added for it, which would warm
 * what -x 0 leaves cold. A point with none of those (-C, -x 0, -w 0 and
 * -b) has no path. */
#if defined(BMB_BUILD_HAS_PATH)
static int bmb_watching;
#endif

static void bmb_watch_start(bmb_result_row_t *row)
{
    row->path = 0;
#if defined(BMB_BUILD_HAS_PATH)
    bmb_build_watch(1);
    bmb_watching = 1;
#endif
}

static void bmb_watch_end(bmb_result_row_t *row)
{
#if defined(BMB_BUILD_HAS_PATH)
    if (bmb_watching) {
        row->path = bmb_build_watch(0);
        bmb_watching = 0;
    }
#else
    (void) row;
#endif
}

static int bmb_run_one(const bmb_benchmark_t *bench, const bmb_options_t *opts,
                        unsigned int thread_count, size_t dim1, size_t dim2,
                        bmb_result_row_t *row)
{
    bmb_operands_t ops = {NULL, 0, 0, 0};
    double *times;
    double total = 0.0;
    const int adaptive = opts->min_time > 0.0 || opts->max_spread > 0.0;
    const unsigned int capacity = (adaptive && opts->iterations < BMB_MAX_SAMPLES) ? BMB_MAX_SAMPLES
                                                                                   : opts->iterations;
    unsigned int batch;
    unsigned int i, n;
    unsigned int check = BMB_SPREAD_SAMPLES;
    /* Under --star, thread_count is the instances, each of one thread. */
    const int star = bmb_star_instance() >= 0;
    const unsigned int threads = star ? 1 : thread_count;
    int r;
    int v;

    bmb_threads_set(threads);
    bmb_watch_start(row);

    /* Under --star, a point one instance could not set up is skipped by
     * all, as each instance goes through the same steps; what went wrong
     * is told by the first instance it went wrong in. */
    if (star) {
        bmb_log_hold();
    }
    times = malloc(capacity * sizeof(*times));
    if (times == NULL) {
        bmb_log_error("Out of memory while allocating timing buffer.");
    }
    r = (times == NULL) ? -1 : bmb_operands_setup(bench, opts, threads, dim1, dim2, bmb_llc, &ops);
    if (bmb_star_max(r != 0) != 0) {
        if (star) {
            const int me = bmb_star_instance();
            const int first = -(int) bmb_star_max(-(double) (r != 0 ? me : BMB_STAR_MAX)); /* GCOVR_EXCL_BR_LINE: under --star, one instance failing alone; the failure library fails the same allocation in all */

            bmb_log_release(r != 0 && first == me); /* GCOVR_EXCL_BR_LINE: under --star, one instance failing alone; the failure library fails the same allocation in all */
        }
        if (r == 0) { /* GCOVR_EXCL_BR_LINE: under --star, one instance failing alone; the failure library fails the same allocation in all */
            bmb_operands_free(bench, &ops); /* GCOVR_EXCL_LINE: under --star, one instance failing alone; the failure library fails the same allocation in all */
        }
        bmb_watch_end(row);
        free(times);
        return -1;
    }
    if (star) {
        bmb_log_release(0);
    }
    /* Once a run, or under --star once by instance 0. */
    if (ops.cold && bmb_star_instance() <= 0) {
        bmb_warn_partly_warm(bench, dim1, dim2, bmb_llc);
    }

    /* Checked on the very operands that are timed next, at this size and
     * thread count: a library can be right at one and wrong at another. */
    if (opts->verify) {
        v = bmb_verify_point(bench, ops.ctx[0], thread_count, dim1, dim2);
        bmb_watch_end(row);
        if (v != 0) {
            bmb_operands_free(bench, &ops);
            free(times);
            return v;
        }
        /* Under --cache cold, the copy --verify called is restored and
         * goes last, so the next call does not find it just restored. */
        if (ops.cold) {
            if (bench->reset != NULL) {
                bench->reset(ops.ctx[0]);
            }
            ops.next = 1 % ops.count;
        }
    }

    /* Before the first point of a thread count, calls for --warmup-time:
     * the CPU leaves its idle clock, the library its threads' sleep. */
    if (bmb_warm_pending) {
        const double t0 = bmb_timer_now();

        while (bmb_timer_now() - t0 < opts->warmup_time) {
            (void) bmb_time_batch(bench, &ops, 1);
            bmb_watch_end(row);
        }
        bmb_warm_pending = 0;
    }
    for (i = 0; i < opts->warmup; i++) {
        (void) bmb_time_batch(bench, &ops, 1);
        bmb_watch_end(row);
    }

    /* A routine whose operand must be restored before every call is timed
     * one call at a time, whatever -b says: N calls in a row would run on
     * an operand drifting towards infinity or denormals (#48). */
    batch = (opts->batch != 0 && !bench->reset_every_call) ? opts->batch
                                                           : bmb_choose_batch(bench, &ops);
    bmb_watch_end(row);
    /* Under --star, the largest any instance chose: each batch is then
     * long enough in all. */
    batch = (unsigned int) bmb_star_max((double) batch);

    /* Each sample is the mean over `batch` calls. reset() runs before the
     * batch, or after it under --cache cold, never inside it: restoring an
     * operand is bookkeeping, and for dtrmm/dtrsm it is an O(M*N) copy that
     * would otherwise be a large part of what gets reported as the
     * routine's time. Under --star, every instance starts each batch at
     * once, leaving the barrier together, and the sample is the slowest's
     * time, which they all then hold and judge the same. */
    for (n = 0; n < capacity;) {
        times[n] = bmb_star_max(bmb_time_batch(bench, &ops, batch));
        total += times[n++] * (double) batch;
        if (n >= opts->iterations && bmb_samples_enough(opts, times, n, total, &check)) {
            break;
        }
    }

    row->copies = ops.count;
    row->samples = n;
    bmb_operands_free(bench, &ops);

    row->thread_count = thread_count;
    row->dim1 = dim1;
    row->dim2 = dim2;
    row->dim3 = bmb_dim3;
    row->set = bmb_in_set;
    row->batch = batch;
    bmb_compute_stats(times, n, row);

    /* Rates come from the reported time, i.e. the fastest sample. GFLOP/s
     * and GB/s are decimal (1e9), as they conventionally are for compute
     * and bandwidth figures. Under --star, the instances' sum: each did
     * the work in the time the slowest took. */
    row->gflops = 0.0;
    row->gbytes_s = 0.0;
    if (row->time_s > 0.0) { /* GCOVR_EXCL_BR_LINE: a call too short for the clock to resolve: not on Linux's nanosecond clock */
        const double copies = star ? (double) thread_count : 1.0;

        if (bench->flops != NULL) {
            row->gflops = copies * bench->flops(dim1, dim2) / row->time_s / 1.0e9;
        }
        if (bench->bytes != NULL) {
            row->gbytes_s = copies * bench->bytes(dim1, dim2) / row->time_s / 1.0e9;
        }
    }

    free(times);
    return 0;
}

/* BMB_COUNTS, a testing aid as BMB_VERIFY_CORRUPT is: each point's
 * counts, as the routine declares them, written to stderr in place of
 * measuring it, so that nothing is allocated whatever the size.
 * test_bmb_counts.sh holds them to the BLAS conventions (#205). */
static int bmb_counts_only;

static void bmb_print_count(const char *name, double (*count)(size_t, size_t),
                            size_t dim1, size_t dim2)
{
    if (count != NULL) {
        fprintf(stderr, " %s %.17g", name, count(dim1, dim2));
    } else {
        fprintf(stderr, " %s -", name);
    }
}

static int bmb_record(const bmb_benchmark_t *bench, const bmb_options_t *opts,
                       unsigned int thread_count, size_t dim1, size_t dim2,
                       bmb_result_set_t *rs)
{
    bmb_result_row_t row;
    int r;

    if (bmb_counts_only) {
        fprintf(stderr, "counts: %s %zu %zu", bench->routine_name, dim1, dim2);
        if (bmb_dim3 != 0) {
            fprintf(stderr, " K %zu", bmb_dim3);
        }
        bmb_print_count("flops", bench->flops, dim1, dim2);
        bmb_print_count("bytes", bench->bytes, dim1, dim2);
        bmb_print_count("footprint", bench->footprint, dim1, dim2);
        fputc('\n', stderr);
        return 0;
    }
    r = bmb_run_one(bench, opts, thread_count, dim1, dim2, &row);
    if (r != 0) {
        return r;
    }
    /* Under --star, the calling process prints and keeps it. */
    if (bmb_star_instance() >= 0) {
        return (bmb_star_instance() == 0) ? bmb_star_send(&row) : 0;
    }

    bmb_print_txt_row(stdout, rs, &row);

    /* Kept as well, because the file output needs the whole set: a failure
     * here costs the file, not the row the user has already seen. */
    if (bmb_result_set_add(rs, &row) != 0) {
        bmb_log_error("Out of memory while recording results.");
        return -1;
    }

    return 0;
}

/* One (dim1, dim2) point, at every K -K gives for a routine that has
 * one apart (#215), or once. */
static int bmb_record_k(const bmb_benchmark_t *bench, const bmb_options_t *opts,
                        unsigned int thread_count, size_t dim1, size_t dim2,
                        bmb_result_set_t *rs)
{
    size_t i3;
    int r = 0;

    if (bench->dim3_label == NULL || !opts->matrix_dim3_set) {
        return bmb_record(bench, opts, thread_count, dim1, dim2, rs);
    }
    for (i3 = 0; i3 < opts->matrix_dim3.count && r != -2; i3++) {
        int r3;

        bmb_dim3 = opts->matrix_dim3.values[i3];
        r3 = bmb_record(bench, opts, thread_count, dim1, dim2, rs);
        bmb_dim3 = 0;
        if (r3 != 0) {
            r = r3;
        }
    }
    return r;
}

static int bmb_sweep_dim1(const bmb_benchmark_t *bench, const bmb_options_t *opts,
                           unsigned int thread_count, bmb_result_set_t *rs);

/* --star (#173): the CPUs the instances are pinned to, one a core, and
 * the same as a list for the results. */
static int bmb_star_cpus[BMB_STAR_MAX];
static int bmb_star_cpu_count;
static char bmb_star_cpu_list[8 * BMB_STAR_MAX];

/* A row an instance sent, printed and kept as bmb_record() does. */
static int bmb_star_row(const bmb_result_row_t *row, void *arg)
{
    bmb_result_set_t *rs = arg;

    bmb_print_txt_row(stdout, rs, row);
    if (bmb_result_set_add(rs, row) != 0) { /* GCOVR_EXCL_BR_LINE: out of memory */
        bmb_log_error("Out of memory while recording results."); /* GCOVR_EXCL_LINE: out of memory */
        return -1; /* GCOVR_EXCL_LINE: out of memory */
    }
    return 0;
}

/* One thread count under --star: as many instances, each measuring the
 * sweep, instance 0 sending its rows here. In an instance, its status. */
static int bmb_sweep_star(const bmb_benchmark_t *bench, const bmb_options_t *opts,
                          unsigned int instances, bmb_result_set_t *rs)
{
    int i;

    /* What is buffered would be written again by every instance. */
    fflush(stdout);
    fflush(stderr);
    i = bmb_star_start(instances, bmb_star_cpus);
    if (i == -2) { /* GCOVR_EXCL_BR_LINE: out of memory, file descriptors or processes */
        return -1; /* GCOVR_EXCL_LINE: out of memory, file descriptors or processes */
    }
    if (i >= 0) {
        int r = bmb_sweep_dim1(bench, opts, instances, rs);

        bmb_star_finish();
        return r;
    }
    return bmb_star_wait(bmb_star_row, rs);
}

/* Checks --star against the cores this process may run on, before the
 * header: -t's counts are instances, one a core, and without -t there is
 * one on each. 0, or -1 (logged). */
static int bmb_star_check(bmb_options_t *opts)
{
    char msg[256];
    size_t i;

    bmb_star_cpu_count = bmb_star_cpus_at("", NULL, bmb_star_cpus, BMB_STAR_MAX);
    if (bmb_star_cpu_count == 0) { /* GCOVR_EXCL_BR_LINE: the calling process's own affinity can always be read on Linux */
        bmb_log_error("--star: the CPUs this process may run on cannot be read."); /* GCOVR_EXCL_LINE: the calling process's own affinity can always be read on Linux */
        return -1; /* GCOVR_EXCL_LINE: the calling process's own affinity can always be read on Linux */
    }
    if (!opts->thread_count_set) {
        bmb_range_set_single(&opts->thread_count, (size_t) bmb_star_cpu_count);
    }
    for (i = 0; i < opts->thread_count.count; i++) {
        if (opts->thread_count.values[i] > (size_t) bmb_star_cpu_count) {
            snprintf(msg, sizeof(msg),
                     "--star: %zu instances, but this process may run on %d core%s: "
                     "each instance has a core of its own.",
                     opts->thread_count.values[i], bmb_star_cpu_count,
                     bmb_star_cpu_count == 1 ? "" : "s");
            bmb_log_error(msg);
            return -1;
        }
    }

    bmb_star_describe(bmb_star_cpus, bmb_star_cpu_count, bmb_star_cpu_list, sizeof(bmb_star_cpu_list));
    return 0;
}

static int bmb_in_sweep(const bmb_benchmark_t *bench, const bmb_options_t *opts,
                        unsigned int thread_count, bmb_result_set_t *rs);

static int bmb_sweep_dim1(const bmb_benchmark_t *bench, const bmb_options_t *opts,
                           unsigned int thread_count, bmb_result_set_t *rs)
{
    const bmb_range_t *range1 = bench->use_vector_range ? &opts->vector_size : &opts->matrix_dim1;
    const bmb_range_t *range2 = &opts->matrix_dim2;
    size_t i1;
    int status = 0;

    if (bmb_in_sets != 0) {
        return bmb_in_sweep(bench, opts, thread_count, rs);
    }

    for (i1 = 0; i1 < range1->count; i1++) {
        size_t d1 = range1->values[i1];

        int r = 0;

        if (bench->dim2_label != NULL && !opts->matrix_dim2_set) {
            /* No -M: square matrices, dim2 following dim1 point by point.
             * Taking -M's *range* from -m instead, as this once did, made
             * `-m 512:2048` measure all nine M x N combinations where three
             * were asked for -- N^2 runs for N sizes, most of them shapes
             * nobody requested, while --help promised square matrices. */
            r = bmb_record_k(bench, opts, thread_count, d1, d1, rs);
        } else if (bench->dim2_label != NULL) {
            size_t i2;

            /* -M given: every combination, the grid a heatmap needs. */
            for (i2 = 0; i2 < range2->count && r != -2; i2++) {
                int r2 = bmb_record_k(bench, opts, thread_count, d1, range2->values[i2], rs);

                if (r2 != 0) {
                    r = r2;
                }
            }
        } else {
            r = bmb_record(bench, opts, thread_count, d1, 0, rs);
        }
        /* A wrong result ends the run: numbers for a library that computes
         * the wrong thing are not worth having. */
        if (r == -2) {
            return -2;
        }
        if (r != 0) {
            status = -1;
        }
    }

    return status;
}

/* A size option that this particular routine has no use for would
 * otherwise be accepted and quietly dropped, leaving the user reading
 * numbers for a size they never asked for. */
static int bmb_column_major;

int bmb_bench_column_major(void)
{
    return bmb_column_major;
}

size_t bmb_bench_dim3(size_t dim1)
{
    return bmb_dim3 != 0 ? bmb_dim3 : dim1;
}

/* The run's arguments (#221), the defaults filled in by
 * bmb_check_args(). */
static char bmb_trans[3] = "NN";
static char bmb_uplo = 'U';
static char bmb_side = 'L';
static char bmb_diag = 'N';

char bmb_bench_trans(int i)
{
    return bmb_trans[i];
}

char bmb_bench_uplo(void)
{
    return bmb_uplo;
}

char bmb_bench_side(void)
{
    return bmb_side;
}

char bmb_bench_diag(void)
{
    return bmb_diag;
}

static unsigned int bmb_batch_count = 1;
static int bmb_batch_mode = BMB_BATCH_LOOP;

unsigned int bmb_bench_batch_count(void)
{
    return bmb_batch_count;
}

int bmb_bench_batch_mode(void)
{
    return bmb_batch_mode;
}

static int bmb_fill = BMB_FILL_PATTERN;
static int bmb_fill_alone = 0;

int bmb_bench_fill(void)
{
    return bmb_fill;
}

int bmb_bench_fill_alone(void)
{
    return bmb_fill_alone;
}

void bmb_bench_set_fill(int fill, int alone)
{
    bmb_fill = fill;
    bmb_fill_alone = alone;
}

/* The smallest size of a sweep. */
static size_t bmb_range_min(const bmb_range_t *range)
{
    size_t min = range->values[0];
    size_t i;

    for (i = 1; i < range->count; i++) {
        if (range->values[i] < min) {
            min = range->values[i];
        }
    }
    return min;
}

/* An argument the routine does not have is refused, never ignored: a
 * --uplo L that changed nothing would be read as the lower triangle's
 * number. */
static int bmb_check_args(const bmb_benchmark_t *bench, const bmb_options_t *opts)
{
    const size_t want = (bench->args & BMB_ARG_TRANS2) ? 2 : 1;
    char msg[512];
    size_t i;

    if (opts->trans[0] != '\0') {
        if (!(bench->args & (BMB_ARG_TRANS | BMB_ARG_TRANS2))) {
            snprintf(msg, sizeof(msg), "--trans: %s has no matrix to transpose.", bench->routine_name);
            bmb_log_error(msg);
            return -1;
        }
        if (strlen(opts->trans) != want) {
            snprintf(msg, sizeof(msg), "--trans: %s takes %s.", bench->routine_name,
                     want == 2 ? "two letters, A's then B's (NT, TN, ...)" : "one letter");
            bmb_log_error(msg);
            return -1;
        }
        for (i = 0; i < want; i++) {
            if (strchr(bench->trans_letters, opts->trans[i]) == NULL) {
                /* The note is for a real routine, named s or d as BLAS
                 * names them: a complex one refusing C (syrk, syr2k) has
                 * a transpose without conjugate (#271). */
                snprintf(msg, sizeof(msg), "--trans: %s takes %s, not %c%s.", bench->routine_name,
                         bench->trans_letters, opts->trans[i],
                         opts->trans[i] == 'C' && strchr("sd", bench->routine_name[0]) != NULL
                             ? " (a real matrix's conjugate transpose is T)" : "");
                bmb_log_error(msg);
                return -1;
            }
        }
        memcpy(bmb_trans, opts->trans, want);
    }
    if (opts->uplo != 0 && !(bench->args & BMB_ARG_UPLO)) {
        snprintf(msg, sizeof(msg), "--uplo: %s has no triangle to choose.", bench->routine_name);
        bmb_log_error(msg);
        return -1;
    }
    if (opts->side != 0 && !(bench->args & BMB_ARG_SIDE)) {
        snprintf(msg, sizeof(msg), "--side: %s has no side to choose.", bench->routine_name);
        bmb_log_error(msg);
        return -1;
    }
    if (opts->diag != 0 && !(bench->args & BMB_ARG_DIAG)) {
        snprintf(msg, sizeof(msg), "--diag: %s has no triangular matrix to give a unit diagonal.",
                 bench->routine_name);
        bmb_log_error(msg);
        return -1;
    }
    bmb_uplo = opts->uplo != 0 ? opts->uplo : 'U';
    bmb_side = opts->side != 0 ? opts->side : 'L';
    bmb_diag = opts->diag != 0 ? opts->diag : 'N';
    if ((opts->batch_count != 0 || opts->batch_mode >= 0) && !(bench->args & BMB_ARG_BATCH)) {
        snprintf(msg, sizeof(msg), "--batch-count, --batch-mode: %s has no batched form; GEMM has.",
                 bench->routine_name);
        bmb_log_error(msg);
        return -1;
    }
    bmb_batch_count = opts->batch_count != 0 ? opts->batch_count : 1;
    bmb_batch_mode = opts->batch_mode >= 0 ? opts->batch_mode : BMB_BATCH_LOOP;
    if ((bench->args & BMB_ARG_BATCH) && !(bench->batch_modes & (1u << bmb_batch_mode))) {
        snprintf(msg, sizeof(msg), "--batch-mode %s: this build's %s has no %s call; nothing measured.",
                 bmb_batch_mode_name(bmb_batch_mode), bmb_build_backend(),
                 bmb_batch_mode == BMB_BATCH_GROUP ? "cblas_?gemm_batch" : "cblas_?gemm_batch_strided");
        bmb_log_warning(msg);
        return BMB_EXIT_SKIPPED;
    }
    /* A batch call the library would crash on (#330), not made: told,
     * with the upstream issue, rather than a segmentation fault. The
     * smallest product of the run is that of the smallest sizes: -M and
     * -K are swept against -m, and without them N and K follow M, so
     * either way the smallest of each is a point. Under BMB_COUNTS
     * nothing is called. */
    if ((bench->args & BMB_ARG_BATCH) && bmb_batch_mode != BMB_BATCH_LOOP && !bmb_counts_only) {
        const char *why = bmb_build_batch_crash(bmb_build_blas_version(), bmb_batch_mode == BMB_BATCH_STRIDED);
        double m = (double) bmb_range_min(&opts->matrix_dim1);
        double n = opts->matrix_dim2_set ? (double) bmb_range_min(&opts->matrix_dim2) : m;
        double k = opts->matrix_dim3_set ? (double) bmb_range_min(&opts->matrix_dim3) : m;

        if (why != NULL && m * n * k <= BMB_BUILD_BATCH_SMALL) { /* GCOVR_EXCL_BR_LINE: only an OpenBLAS 0.3.28 to 0.3.34 built with DYNAMIC_ARCH, which no coverage job builds against */
            /* GCOVR_EXCL_START: only an OpenBLAS 0.3.28 to 0.3.34 built with DYNAMIC_ARCH, which no coverage job builds against */
            snprintf(msg, sizeof(msg),
                     "--batch-mode %s: this build's %s crashes on a batch of matrices whose M x N x K "
                     "is at most 100^3, as %s does; nothing measured. Sizes all past it, or "
                     "--batch-mode loop, can be.",
                     bmb_batch_mode_name(bmb_batch_mode), bmb_build_backend(), why);
            bmb_log_warning(msg);
            return BMB_EXIT_SKIPPED;
            /* GCOVR_EXCL_STOP */
        }
    }
    return 0;
}

size_t bmb_bench_matrix_bytes(size_t rows, size_t cols, size_t size)
{
    if (rows > SIZE_MAX / size / cols) {
        return 0;
    }
    return rows * cols * size;
}

/* --align and --ld-pad (#163), set once a run. */
static size_t bmb_align = 64;
static size_t bmb_ld_pad;

void *bmb_bench_alloc(size_t bytes)
{
    void *p = NULL;

    return (posix_memalign(&p, bmb_align, bytes) == 0) ? p : NULL;
}

/* The parser keeps a size plus --ld-pad within the int BLAS takes (see
 * BMB_MAX_LD_PAD), so only the bytes can wrap. */
size_t bmb_bench_ld(size_t outer, size_t inner, size_t size)
{
    const size_t ld = inner + bmb_ld_pad;

    return (bmb_bench_matrix_bytes(outer, ld, size) != 0) ? ld : 0;
}

void bmb_bench_too_large(void)
{
    bmb_log_error("These matrices would take more bytes than size_t can count.");
}

static void bmb_warn_unused_options(const bmb_benchmark_t *bench, const bmb_options_t *opts)
{
    char msg[256];

    if (opts->batch > 1 && bench->reset_every_call) {
        snprintf(msg, sizeof(msg),
                 "--batch is ignored for %s: its operand is restored before every call, "
                 "so it is timed one call at a time.", bench->routine_name);
        bmb_log_warning(msg);
    }
    if (opts->vector_size_set && !bench->use_vector_range) {
        snprintf(msg, sizeof(msg),
                 "--vector-size is ignored for %s: it takes its size from --matrix-dim1.",
                 bench->routine_name);
        bmb_log_warning(msg);
    }
    if (opts->matrix_dim1_set && bench->use_vector_range) {
        snprintf(msg, sizeof(msg),
                 "--matrix-dim1 is ignored for %s: it takes its size from --vector-size.",
                 bench->routine_name);
        bmb_log_warning(msg);
    }
    if (opts->layout_set && bench->use_vector_range) {
        snprintf(msg, sizeof(msg), "--layout is ignored for %s: it has no matrix.",
                 bench->routine_name);
        bmb_log_warning(msg);
    }
    if (opts->ld_pad_set && bench->use_vector_range) {
        snprintf(msg, sizeof(msg), "--ld-pad is ignored for %s: it has no matrix.",
                 bench->routine_name);
        bmb_log_warning(msg);
    }
    if (opts->ld_pad_set && bench->packed) {
        snprintf(msg, sizeof(msg),
                 "--ld-pad is ignored for %s: its matrix is packed, with no leading dimension.",
                 bench->routine_name);
        bmb_log_warning(msg);
    }
    if (opts->matrix_dim2_set && bench->dim2_label == NULL) {
        snprintf(msg, sizeof(msg),
                 "--matrix-dim2 is ignored for %s: it has a single size dimension (%s).",
                 bench->routine_name, bench->dim1_label);
        bmb_log_warning(msg);
    }
    if (opts->matrix_dim3_set && bench->dim3_label == NULL) {
        snprintf(msg, sizeof(msg), "--matrix-dim3 is ignored for %s: only GEMM has a K apart.",
                 bench->routine_name);
        bmb_log_warning(msg);
    }
}

/* --input (#336): operands read from files.
 *
 * Before anything is measured, every file of every set is probed (its
 * header, its SHA-256) and checked against the routine: a name it has, a
 * shape it takes, sizes the other files agree with, values of its kind
 * (real or complex), all of a set within half the machine's memory; then
 * read once, so that a value that is not a number stops the run before
 * its first point, not in the middle of it. A band matrix's K is read
 * from its values then. At each point, its set's files are read again,
 * into doubles that setup() copies (bmb_operand(), bmb_prec.h). */

const double *bmb_bench_input(const char *name)
{
    size_t i;

    for (i = 0; i < bmb_in_count; i++) {
        if (strcmp(bmb_in_names[i], name) == 0) {
            return bmb_in_values[i];
        }
    }
    return NULL;
}

void bmb_bench_set_input(const char *name, const double *values)
{
    size_t i;

    for (i = 0; i < bmb_in_count; i++) {
        if (strcmp(bmb_in_names[i], name) == 0) {
            bmb_in_values[i] = values;
            return;
        }
    }
    if (bmb_in_count < BMB_MAX_INPUTS) {
        snprintf(bmb_in_names[bmb_in_count], sizeof(bmb_in_names[0]), "%s", name);
        bmb_in_values[bmb_in_count++] = values;
    }
}

static const bmb_operand_spec_t *bmb_in_spec(const bmb_benchmark_t *bench, const char *name)
{
    const bmb_operand_spec_t *s;

    for (s = bench->operands; s->name != NULL; s++) {
        if (strcmp(s->name, name) == 0) {
            return s;
        }
    }
    return NULL;
}

/* The size code of an operand's rows (1) or columns (0), --trans and
 * --side taken into account. */
static int bmb_in_code(const bmb_operand_spec_t *s, int rows)
{
    int alt;

    switch (s->when) {
    case BMB_WHEN_TRANS_A:
        alt = bmb_trans[0] != 'N';
        break;
    case BMB_WHEN_TRANS_B:
        alt = bmb_trans[1] != 'N';
        break;
    case BMB_WHEN_SIDE_R:
        alt = bmb_side == 'R';
        break;
    default:
        alt = 0;
        break;
    }
    return rows ? (alt ? s->rows_t : s->rows) : (alt ? s->cols_t : s->cols);
}

static const char *bmb_in_label(const bmb_benchmark_t *bench, int code)
{
    if (code == BMB_DIM_1) {
        return bench->dim3_label != NULL ? bench->dim1_label_dim3 : bench->dim1_label;
    }
    return code == BMB_DIM_2 ? bench->dim2_label : bench->dim3_label;
}

static const char *bmb_in_type(const bmb_input_file_t *f)
{
    if (!f->npy) {
        return "text";
    }
    if (f->complex) {
        return f->bytes == 4 ? "complex64" : "complex128";
    }
    return f->bytes == 4 ? "float32" : "float64";
}

/* The names of the operands a file can give, "A, B or C", into buf; with
 * code nonzero, only those one of whose sizes it is, with this run's
 * --trans and --side. */
static void bmb_in_names_of(const bmb_benchmark_t *bench, int code, char *buf, size_t size)
{
    const bmb_operand_spec_t *s, *last = NULL;
    size_t used = 0;

    buf[0] = '\0';
    for (s = bench->operands; s->name != NULL; s++) {
        if (code == 0 || bmb_in_code(s, 1) == code || bmb_in_code(s, 0) == code
            || (code == BMB_DIM_2 && s->shape != BMB_SHAPE_FULL)) {
            if (last != NULL) {
                used += (size_t) snprintf(buf + used, size - used, "%s%s", used != 0 ? ", " : "",
                                          last->name);
                if (used >= size) { /* GCOVR_EXCL_BR_LINE: a table of a few names of a letter or two fills under 128 bytes */
                    return;         /* GCOVR_EXCL_LINE: a table of a few names of a letter or two fills under 128 bytes */
                }
            }
            last = s;
        }
    }
    if (last != NULL) { /* GCOVR_EXCL_BR_LINE: every size a routine needs is one of its operands' */
        snprintf(buf + used, size - used, "%s%s", used != 0 ? " or " : "", last->name);
    }
}

/* How far from the diagonal an n x n band matrix's nonzero elements
 * reach: either side, or within --uplo's triangle. */
static size_t bmb_in_band(const double *v, size_t n, int parts, int shape)
{
    size_t i, j, k = 0;
    int p;

    for (i = 0; i < n; i++) {
        for (j = 0; j < n; j++) {
            const size_t d = i > j ? i - j : j - i;

            if (d <= k || (shape == BMB_SHAPE_BAND_UPLO && (bmb_uplo == 'U' ? j < i : j > i))) {
                continue;
            }
            for (p = 0; p < parts; p++) {
                if (fabs(v[(i * n + j) * (size_t) parts + (size_t) p]) > 0.0) {
                    k = d;
                }
            }
        }
    }
    return k;
}

/* The machine's memory, in bytes, from /proc/meminfo; 0 when unknown. */
static unsigned long long bmb_in_memory(void)
{
    FILE *f = fopen("/proc/meminfo", "r");
    char line[256];
    unsigned long long kb = 0;

    if (f == NULL) { /* GCOVR_EXCL_BR_LINE: Linux always has /proc/meminfo, and MemTotal in it */
        return 0;    /* GCOVR_EXCL_LINE: Linux always has /proc/meminfo, and MemTotal in it */
    }
    while (fgets(line, sizeof(line), f) != NULL) { /* GCOVR_EXCL_BR_LINE: Linux always has /proc/meminfo, and MemTotal in it */
        if (sscanf(line, "MemTotal: %llu kB", &kb) == 1) { /* GCOVR_EXCL_BR_LINE: MemTotal is /proc/meminfo's first line */
            break;
        }
    }
    fclose(f);
    return kb * 1024ull;
}

static void bmb_in_free(void)
{
    free(bmb_in_files);
    free(bmb_in_record);
    free(bmb_in_dims);
    bmb_in_files = NULL;
    bmb_in_record = NULL;
    bmb_in_dims = NULL;
}

/* One size of set `set` that operand `name` gives: 0, or -1 when another
 * operand gave it otherwise. */
static int bmb_in_put(const bmb_benchmark_t *bench, size_t set, size_t dims[4], const char *from[4],
                      int code, size_t value, const char *name)
{
    char msg[512];

    if (dims[code] == 0) {
        dims[code] = value;
        from[code] = name;
        return 0;
    }
    if (dims[code] == value) {
        return 0;
    }
    snprintf(msg, sizeof(msg), "--input, set %zu: %s's file makes %s %zu, and %s's %zu.", set,
             from[code], bmb_in_label(bench, code), dims[code], name, value);
    bmb_log_error(msg);
    return -1;
}

/* Reads file i of set into a new buffer of doubles, NULL with a message
 * when it cannot. */
static double *bmb_in_load(size_t set, size_t i)
{
    const bmb_input_file_t *f = &bmb_in_files[set * bmb_in_count + i];
    double *v = malloc(bmb_input_doubles(f) * sizeof(*v));
    char why[512], msg[640];

    if (v == NULL) {
        snprintf(msg, sizeof(msg), "--input %s: out of memory reading %s.", bmb_in_names[i], f->path);
        bmb_log_error(msg);
        return NULL;
    }
    if (bmb_input_read(f, v, why, sizeof(why)) != 0) {
        snprintf(msg, sizeof(msg), "--input %s: %s", bmb_in_names[i], why);
        bmb_log_error(msg);
        free(v);
        return NULL;
    }
    return v;
}

/* Every set's files, checked and their sizes inferred, as said above. 0,
 * or -1 with a message. */
static int bmb_in_check(const bmb_benchmark_t *bench, const bmb_options_t *opts)
{
    const size_t n = opts->input_count, sets = opts->input_sets;
    const unsigned long long memory = bmb_in_memory();
    char msg[1024], why[512], names[128];
    size_t set, i;

    if (bench->operands == NULL) {
        snprintf(msg, sizeof(msg), "--input: %s takes no operand from a file.", bench->routine_name);
        bmb_log_error(msg);
        return -1;
    }
    bmb_in_count = n;
    bmb_in_sets = sets;
    for (i = 0; i < n; i++) {
        snprintf(bmb_in_names[i], sizeof(bmb_in_names[0]), "%s", opts->inputs[i].name);
        bmb_in_values[i] = NULL;
        if (bmb_in_spec(bench, opts->inputs[i].name) == NULL) {
            bmb_in_names_of(bench, 0, names, sizeof(names));
            snprintf(msg, sizeof(msg), "--input %s: %s has no operand %s; a file can give %s.",
                     opts->inputs[i].name, bench->routine_name, opts->inputs[i].name, names);
            bmb_log_error(msg);
            return -1;
        }
    }
    bmb_in_files = calloc(sets * n, sizeof(*bmb_in_files));
    bmb_in_record = calloc(sets * n, sizeof(*bmb_in_record));
    bmb_in_dims = calloc(sets, sizeof(*bmb_in_dims));
    if (bmb_in_files == NULL || bmb_in_record == NULL || bmb_in_dims == NULL) {
        bmb_log_error("Out of memory while reading --input."); /* GCOVR_EXCL_LINE: out of memory */
        return -1;                                             /* GCOVR_EXCL_LINE: out of memory */
    }
    for (set = 0; set < sets; set++) {
        size_t *dims = bmb_in_dims[set];
        const char *from[4] = {NULL, NULL, NULL, NULL};
        unsigned long long total = 0;
        int code, band = 0;

        for (i = 0; i < n; i++) {
            bmb_input_file_t *f = &bmb_in_files[set * n + i];
            const bmb_operand_spec_t *s = bmb_in_spec(bench, bmb_in_names[i]);
            const int r = bmb_in_code(s, 1), c = bmb_in_code(s, 0);
            size_t rows, cols;

            if (bmb_input_probe(opts->inputs[i].files[set], f, why, sizeof(why)) != 0) {
                snprintf(msg, sizeof(msg), "--input %s: %s", bmb_in_names[i], why);
                bmb_log_error(msg);
                return -1;
            }
            if (f->complex != bench->operands_complex) {
                snprintf(msg, sizeof(msg), "--input %s: %s holds %s values, and %s takes %s ones.",
                         bmb_in_names[i], f->path, f->complex ? "complex" : "real", bench->routine_name,
                         bench->operands_complex ? "complex" : "real");
                bmb_log_error(msg);
                return -1;
            }
            rows = f->rows;
            cols = f->cols;
            /* A vector given as a row. */
            if (c == BMB_DIM_ONE && rows == 1 && cols != 1) {
                rows = cols;
                cols = 1;
            }
            /* A vector's rows are a size, its columns 1 (bmb_bench.h). */
            if (c == BMB_DIM_ONE && cols != 1) {
                snprintf(msg, sizeof(msg), "--input %s: %s is %zu x %zu, and %s's %s is a vector.",
                         bmb_in_names[i], f->path, f->rows, f->cols, bench->routine_name,
                         bmb_in_names[i]);
                bmb_log_error(msg);
                return -1;
            }
            if (r == c && rows != cols) {
                snprintf(msg, sizeof(msg), "--input %s: %s is %zu x %zu, and %s's %s is square.",
                         bmb_in_names[i], f->path, f->rows, f->cols, bench->routine_name, bmb_in_names[i]);
                bmb_log_error(msg);
                return -1;
            }
            if (s->shape != BMB_SHAPE_FULL) {
                band = 1;
            }
            if (bmb_in_put(bench, set, dims, from, r, rows, bmb_in_names[i]) != 0
                || (c != BMB_DIM_ONE && bmb_in_put(bench, set, dims, from, c, cols, bmb_in_names[i]) != 0)) {
                return -1;
            }
            /* A file of doubles that size_t cannot count, or that the
             * memory cannot hold with the routine's copy of it. */
            if (bmb_input_doubles(f) == 0 || bmb_input_doubles(f) > SIZE_MAX / 16) { /* GCOVR_EXCL_BR_LINE: 0 only on a 32-bit size_t; past SIZE_MAX / 16, huge.mtx in test_bmb_input.sh */
                total = ULLONG_MAX;
            } else if (total != ULLONG_MAX) {
                total += (unsigned long long) bmb_input_doubles(f) * 8ull;
            }
            bmb_in_record[set * n + i].name = bmb_in_names[i];
            bmb_in_record[set * n + i].path = f->path;
            bmb_in_record[set * n + i].sha256 = f->sha256;
            bmb_in_record[set * n + i].rows = f->rows;
            bmb_in_record[set * n + i].cols = f->cols;
            bmb_in_record[set * n + i].type = bmb_in_type(f);
        }
        for (code = BMB_DIM_1; code <= BMB_DIM_3; code++) {
            const int need = code == BMB_DIM_1 || (code == BMB_DIM_2 && bench->dim2_label != NULL && !band)
                             || (code == BMB_DIM_3 && bench->dim3_label != NULL);

            if (need && dims[code] == 0) {
                bmb_in_names_of(bench, code, names, sizeof(names));
                snprintf(msg, sizeof(msg), "--input, set %zu: no file gives %s's %s: give %s.", set,
                         bench->routine_name, bmb_in_label(bench, code), names);
                bmb_log_error(msg);
                return -1;
            }
            /* A file's size is at most INT_MAX: only --ld-pad takes it past. */
            if (dims[code] + opts->ld_pad > (size_t) INT_MAX) {
                snprintf(msg, sizeof(msg),
                         "--input, set %zu: %s %zu, with --ld-pad %u, is past 2147483647, the most --input takes.", set,
                         bmb_in_label(bench, code), dims[code], opts->ld_pad);
                bmb_log_error(msg);
                return -1;
            }
        }
        /* After the sizes: one past the BLAS's int is refused as such, not
         * as memory a machine may well have. */
        if (total == ULLONG_MAX) {
            snprintf(msg, sizeof(msg), "--input, set %zu: its files' values are more doubles than this machine's "
                     "sizes can count.", set);
            bmb_log_error(msg);
            return -1;
        }
        if (memory != 0 && total > memory / 2) { /* GCOVR_EXCL_BR_LINE: memory is never 0: Linux always has /proc/meminfo, and MemTotal in it */
            snprintf(msg, sizeof(msg),
                     "--input, set %zu: its files' values take %.3g GB as doubles, more than half "
                     "this machine's memory (%.3g GB), which the routine's operands need as well.",
                     set, (double) total / 1e9, (double) memory / 1e9);
            bmb_log_error(msg);
            return -1;
        }
        /* The values, read once now: a band matrix's K, and every file
         * known to be readable before the first point. */
        for (i = 0; i < n; i++) {
            const bmb_operand_spec_t *s = bmb_in_spec(bench, bmb_in_names[i]);
            double *v = bmb_in_load(set, i);

            if (v == NULL) {
                return -1;
            }
            if (s->shape != BMB_SHAPE_FULL) {
                dims[BMB_DIM_2] = bmb_in_band(v, dims[BMB_DIM_1], bench->operands_complex ? 2 : 1, s->shape); /* GCOVR_EXCL_BR_LINE: no complex routine has a band operand yet, gbmv and tbsv being real */
            }
            free(v);
        }
        for (i = 0; i < n; i++) {
            const bmb_input_file_t *f = &bmb_in_files[set * n + i];

            if (f->npy && f->bytes > bench->operand_bytes) {
                snprintf(msg, sizeof(msg), "--input %s: %s's %s values are rounded to the routine's %s.",
                         bmb_in_names[i], f->path, bmb_in_type(f),
                         bench->operand_bytes == 2 ? "bfloat16" : "single precision");
                bmb_log_warning(msg);
            }
        }
    }
    return 0;
}

/* Every set, a point each, at this thread count. */
static int bmb_in_sweep(const bmb_benchmark_t *bench, const bmb_options_t *opts,
                        unsigned int thread_count, bmb_result_set_t *rs)
{
    double *values[BMB_MAX_INPUTS];
    size_t set, i;
    int status = 0;

    for (set = 0; set < bmb_in_sets; set++) {
        const size_t *dims = bmb_in_dims[set];
        int r = 0;

        for (i = 0; i < bmb_in_count; i++) {
            values[i] = r == 0 ? bmb_in_load(set, i) : NULL;
            bmb_in_values[i] = values[i];
            if (values[i] == NULL) {
                r = -1;
            }
        }
        if (r == 0) {
            bmb_in_set = set;
            bmb_dim3 = bench->dim3_label != NULL ? dims[BMB_DIM_3] : 0;
            r = bmb_record(bench, opts, thread_count, dims[BMB_DIM_1],
                           bench->dim2_label != NULL ? dims[BMB_DIM_2] : 0, rs);
            bmb_dim3 = 0;
        }
        for (i = 0; i < bmb_in_count; i++) {
            free(values[i]);
            bmb_in_values[i] = NULL;
        }
        if (r == -2) {
            return -2;
        }
        if (r != 0) {
            status = -1;
        }
    }
    return status;
}

int bmb_benchmark_main(int argc, char *argv[], const bmb_benchmark_t *bench)
{
    bmb_options_t opts;
    bmb_result_set_t rs;
    size_t ti;
    int status = EXIT_SUCCESS;
    char advice[512];
    const char *counts = getenv("BMB_COUNTS");

    /* Freed on the early exits too: -o may already have been parsed by the
     * time -h, -V or a bad option is reached, and leaving it allocated makes
     * every run under a leak checker report a finding that is not one. */
    switch (bmb_options_parse(argc, argv, &opts)) {
    case BMB_OPTIONS_HELP:
    case BMB_OPTIONS_VERSION:
        bmb_options_free(&opts);
        return EXIT_SUCCESS;
    case BMB_OPTIONS_ERROR:
        bmb_options_free(&opts);
        return EXIT_FAILURE;
    case BMB_OPTIONS_OK:
    default:
        break;
    }

    if (bench->level == 3 && !opts.matrix_dim1_set) {
        bmb_range_set_single(&opts.matrix_dim1, BMB_DEFAULT_LEVEL3_SIZE);
    }
    bmb_counts_only = counts != NULL && counts[0] != '\0' && counts[0] != '0';
    if ((bench->missing != NULL || bmb_build_missing(bench->routine_name) != NULL) && !bmb_counts_only) {
        snprintf(advice, sizeof(advice), "%s: this build's %s has no %s; nothing measured.",
                 bench->routine_name, bmb_build_backend(),
                 bench->missing != NULL ? bench->missing : bmb_build_missing(bench->routine_name));
        bmb_log_warning(advice);
        bmb_options_free(&opts);
        return BMB_EXIT_SKIPPED;
    }
    bmb_warn_unused_options(bench, &opts);
    /* Under --star, each instance's library is given one thread, whatever
     * the variables say: they would not count instances. */
    if (opts.star) {
        if (bmb_star_check(&opts) != 0) {
            bmb_options_free(&opts);
            return EXIT_FAILURE;
        }
    } else {
        bmb_threads_resolve(&opts);
    }
    {
        int checked = bmb_check_args(bench, &opts);

        if (checked != 0) {
            bmb_options_free(&opts);
            return checked == BMB_EXIT_SKIPPED ? BMB_EXIT_SKIPPED : EXIT_FAILURE;
        }
    }
    if (opts.verify && bench->verify == NULL) {
        bmb_log_error("--verify: this benchmark has no check of its result.");
        bmb_options_free(&opts);
        return EXIT_FAILURE;
    }
    if (opts.input_count != 0 && bmb_in_check(bench, &opts) != 0) {
        bmb_in_free();
        bmb_options_free(&opts);
        return EXIT_FAILURE;
    }
    if (opts.cache_cold) {
        /* Without the size of what to push the operands out of, or of the
         * operands, a cold run would be a guess: refused, not guessed. */
        bmb_llc = bmb_machine_last_level_cache(bmb_machine());
        if (bmb_llc == 0) {
            bmb_log_error("--cache cold: the size of the last-level cache cannot be read here "
                          "(/sys/devices/system/cpu/cpu0/cache), and the copies of the operands "
                          "are counted from it.");
            bmb_options_free(&opts);
            return EXIT_FAILURE;
        }
        if (bench->footprint == NULL && bench->bytes == NULL) {
            bmb_log_error("--cache cold: this benchmark does not say how many bytes its operands take.");
            bmb_options_free(&opts);
            return EXIT_FAILURE;
        }
    }

    /* A warning, never a refusal: a laptop still gets its numbers, and the
     * provenance says under what conditions they were measured. */
    bmb_machine_frequency_advice(bmb_machine(), advice, sizeof(advice));
    if (advice[0] != '\0') {
        bmb_log_warning(advice);
    }
    bmb_threads_check_usable(&opts, bmb_machine()->usable_cpus);
    if (bmb_threads_can_run(&opts) != 0) {
        bmb_options_free(&opts);
        return EXIT_FAILURE;
    }

    bmb_result_set_init(&rs, bench->routine_name, bench->dim1_label, bench->dim2_label,
                        opts.statistics, bench->flops != NULL, bench->bytes != NULL);
    /* K apart: -K's, or the files'. */
    if (bench->dim3_label != NULL && (opts.matrix_dim3_set || opts.input_count != 0)) {
        rs.dim1_label = bench->dim1_label_dim3;
        rs.dim3_label = bench->dim3_label;
    }
    rs.inputs = bmb_in_record;
    rs.input_count = bmb_in_count;
    rs.input_sets = bmb_in_sets;
    rs.args = bench->args;
    memcpy(rs.trans, bmb_trans, sizeof(rs.trans));
    if (!(bench->args & BMB_ARG_TRANS2)) {
        rs.trans[1] = '\0';
    }
    rs.uplo = bmb_uplo;
    rs.side = bmb_side;
    rs.diag = bmb_diag;
    rs.batch_count = bmb_batch_count;
    rs.batch_mode = bmb_batch_mode;
    rs.label = opts.label;
    rs.peak_gflops = opts.peak_gflops;
    rs.peak_gbs = opts.peak_gbs;
    rs.verified = opts.verify;
    rs.argc = argc;
    rs.argv = argv;
    rs.warmup = opts.warmup;
    rs.iterations = opts.iterations;
    /* The batch size used, not the one asked for: -b does not batch a
     * routine whose operand is restored before every call. */
    rs.batch = bench->reset_every_call ? 1 : opts.batch;
    rs.cache_cold = opts.cache_cold;
    rs.fill = bmb_fill_name(opts.fill);
    bmb_bench_set_fill(opts.fill, bench->fill_alone);
    rs.align = opts.align;
    rs.ld_pad = bench->packed ? 0 : opts.ld_pad;
    rs.packed = bench->packed;
    rs.warmup_time = opts.warmup_time;
    rs.min_time = opts.min_time;
    rs.max_spread = opts.max_spread;
    rs.max_time = opts.max_time;
    rs.star_cpus = opts.star ? bmb_star_cpu_list : NULL;
    rs.input_type = bench->input_type;
    rs.accumulator_type = bench->accumulator_type;
    bmb_align = opts.align;
    bmb_ld_pad = opts.ld_pad;
    if (!bench->use_vector_range) {
        rs.layout = opts.column_major ? "col" : "row";
        bmb_column_major = opts.column_major;
    }
    bmb_print_txt_begin(stdout, &rs);

    for (ti = 0; ti < opts.thread_count.count; ti++) {
        unsigned int thread_count = (unsigned int) opts.thread_count.values[ti];
        int r;

        bmb_warm_pending = opts.warmup_time > 0.0;
        /* BMB_COUNTS measures nothing, so has nothing to run at once. */
        if (opts.star && !bmb_counts_only) {
            r = bmb_sweep_star(bench, &opts, thread_count, &rs);
            if (bmb_star_instance() >= 0) {
                /* An instance's rows went to the calling process, which
                 * prints and saves them. */
                bmb_result_set_free(&rs);
                bmb_in_free();
                bmb_options_free(&opts);
                return bmb_star_exit_code(r);
            }
        } else {
            r = bmb_sweep_dim1(bench, &opts, thread_count, &rs);
        }

        if (r == -2) {
            status = BMB_EXIT_WRONG_RESULT;
            break;
        }
        if (r != 0) {
            status = EXIT_FAILURE;
        }
    }

    bmb_print_path(stdout, &rs);

    /* After a wrong result, no file: it would be read as a complete set
     * of verified results. */
    if (status != BMB_EXIT_WRONG_RESULT && bmb_print_save(&rs, &opts) != 0) {
        status = EXIT_FAILURE;
    }
    if (bmb_print_check_stream(stdout, "the results to stdout") != 0) {
        status = EXIT_FAILURE;
    }

    bmb_result_set_free(&rs);
    bmb_in_free();
    bmb_options_free(&opts);

    return status;
}
