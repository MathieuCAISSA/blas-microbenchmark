#ifndef BMB_RESULT_H
#define BMB_RESULT_H

#include <stddef.h>

/* The arguments a routine can take (bmb_benchmark_t.args, bmb_result_set_t.args, #221). */
#define BMB_ARG_TRANS 1u  /* one --trans letter */
#define BMB_ARG_TRANS2 2u /* two, GEMM's: A's then B's */
#define BMB_ARG_UPLO 4u
#define BMB_ARG_SIDE 8u
#define BMB_ARG_DIAG 16u
#define BMB_ARG_BATCH 32u /* --batch-count and --batch-mode (#159) */

typedef struct {
    unsigned int thread_count;
    size_t dim1;
    size_t dim2; /* only meaningful when the result set's dim2_label is non-NULL */
    size_t dim3; /* GEMM's K under -K: only meaningful when dim3_label is non-NULL */
    /* The fastest sample, which is the headline figure: each sample is
     * already a mean over `batch` calls, and the fastest one is the least
     * contaminated by whatever else the machine was doing. */
    double time_s;
    unsigned int batch;  /* calls averaged into each sample */
    double gflops;       /* 0 when the routine declares no operation count */
    double gbytes_s;     /* 0 when the routine declares no memory traffic */
    /* The spread across samples, shown by -s. */
    double mean_s;
    double stddev_s;
    double max_s;
    /* The samples' median and quartiles, always written (#161): the
     * fastest sample says how fast the routine can go, these how steady
     * that was. */
    double median_s;
    double q1_s;
    double q3_s;
    unsigned int copies; /* --cache cold: the copies of the operands rotated over */
    unsigned int samples; /* the samples taken: -i, or more with -T and -e (#164) */
    size_t set;          /* --input (#336): the set of files measured */
    unsigned int path;   /* BMB_BUILD_PATH_* bits its calls took, where a
                          * backend has more than one path (#370); 0 */
} bmb_result_row_t;

/* --input (#336): a file an operand was read from. */
typedef struct {
    const char *name;    /* the operand: A, B, X... */
    const char *path;    /* as the command line gave it */
    const char *sha256;  /* of the whole file, 64 hexadecimal digits */
    size_t rows, cols;
    const char *type;    /* float32, float64, complex64, complex128 (.npy),
                          * or text (.mtx) */
} bmb_result_input_t;

typedef struct {
    const char *routine_name;
    const char *dim1_label; /* e.g. "Vector size", "Matrix dim (N)", "Matrix dim1 (M)" */
    const char *dim2_label; /* NULL if the routine has a single size dimension */
    const char *dim3_label; /* GEMM's K under -K (#215); NULL otherwise */
    /* The routine's arguments (#221): those it takes (BMB_ARG_*), and
     * their values, the defaults where none was given. */
    unsigned int args;
    char trans[3];
    char uplo;
    char side;
    char diag;
    unsigned int batch_count; /* matrices per call, under BMB_ARG_BATCH */
    int batch_mode;           /* a bmb_batch_mode_t */
    const char *label;      /* --label, or NULL; owned by the options */
    double peak_gflops;     /* --peak-gflops, a core's; 0 when not given */
    double peak_gbs;        /* --peak-gbs; 0 when not given */
    int verified;           /* --verify: every point was checked */
    const char *layout;     /* "row" or "col" for routines with a matrix;
                             * NULL for vector routines, which have none */
    int packed;             /* a matrix without a leading dimension (#244):
                             * no padding to record */
    /* How the run was made, for the files to say (#161). argv is main's,
     * argc 0 when there is none; batch is the size every point used, 0
     * when it was chosen per point. */
    int argc;
    char *const *argv;
    unsigned int warmup;
    unsigned int iterations;
    unsigned int batch;
    int cache_cold;         /* --cache cold (#160) */
    const char *fill;       /* --fill's name (#335) */
    unsigned int align;     /* --align, in bytes (#163) */
    unsigned int ld_pad;    /* --ld-pad, in elements (#163); written
                             * for the routines with a matrix only */
    double warmup_time;     /* --warmup-time, --min-time, --max-spread */
    double min_time;        /* (in percent) and --max-time (#164) */
    double max_spread;
    double max_time;
    const char *input_type;       /* #322: "bf16", or NULL */
    const char *accumulator_type; /* "fp32", with input_type */
    const char *star_cpus;  /* --star (#173): the CPUs the instances are
                             * pinned to, in order, "0-3"; NULL without */
    /* --input (#336): input_count files a set, input_sets sets, set after
     * set; NULL and 0 without. */
    const bmb_result_input_t *inputs;
    size_t input_count;
    size_t input_sets;
    int has_stats;
    int has_flops;
    int has_bytes;
    bmb_result_row_t *rows;
    size_t count;
    size_t capacity;
} bmb_result_set_t;

void bmb_result_set_init(bmb_result_set_t *rs, const char *routine_name,
                          const char *dim1_label, const char *dim2_label,
                          int has_stats, int has_flops, int has_bytes);
int bmb_result_set_add(bmb_result_set_t *rs, const bmb_result_row_t *row);
void bmb_result_set_free(bmb_result_set_t *rs);

#endif /* BMB_RESULT_H */
