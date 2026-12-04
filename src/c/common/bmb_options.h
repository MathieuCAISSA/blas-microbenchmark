#ifndef BMB_OPTIONS_H
#define BMB_OPTIONS_H

#include <stddef.h>

typedef enum {
    BMB_FORMAT_CSV,
    BMB_FORMAT_JSON
} bmb_output_format_t;

/* A sweep is expanded into its explicit list of points when the command
 * line is parsed, so the benchmark loop is a plain iteration and the
 * endpoint cannot be missed by an off-by-one in a stride. The bound keeps
 * the struct small enough to hold by value and rules out a spec like
 * 1:1000000:1 asking for a million measurements. */
#define BMB_MAX_SWEEP_POINTS 256

/* --batch-mode (#159): a call per matrix, every BLAS has it; one
 * cblas_?gemm_batch call of one group; one cblas_?gemm_batch_strided call. */
typedef enum { BMB_BATCH_LOOP, BMB_BATCH_GROUP, BMB_BATCH_STRIDED } bmb_batch_mode_t;

/* The largest --batch-count: past it, the arrays of a group call are
 * the larger part of what is measured. */
#define BMB_MAX_BATCH_COUNT 1000000

/* A bmb_batch_mode_t's name, as --batch-mode takes it and the results
 * record it. */
const char *bmb_batch_mode_name(int mode);

/* --fill (#335): the values the operands hold. pattern, the default, is
 * the fill every result had before the option; random, uniform values of
 * the same range from a fixed seed; subnormal, values whose products are
 * subnormal; zero, every operand zero (bmb_prec.h). */
typedef enum { BMB_FILL_PATTERN, BMB_FILL_RANDOM, BMB_FILL_SUBNORMAL, BMB_FILL_ZERO } bmb_fill_t;

/* A bmb_fill_t's name, as --fill takes it and the results record it. */
const char *bmb_fill_name(int fill);

/* --input (#336): an operand read from files, NAME=FILE[,FILE...], one
 * file a point. The operands given are at most BMB_MAX_INPUTS, each
 * named by a letter or two (A, B, C, X, Y...), and each gives as many
 * files as the others: file k of each makes point k, the set k. */
#define BMB_MAX_INPUTS 8
#define BMB_MAX_INPUT_NAME 7
typedef struct {
    char name[BMB_MAX_INPUT_NAME + 1]; /* in upper case */
    char *list;                        /* the files, each ended by a NUL */
    const char **files;                /* into list, one a set */
} bmb_input_spec_t;

typedef struct {
    size_t values[BMB_MAX_SWEEP_POINTS]; /* measured in this order */
    size_t count;
} bmb_range_t;

/* The default size of each level (#165): out of the last-level cache at
 * levels 1 and 2, where bandwidth is what is measured; under a second a
 * dgemm call at level 3 on one core; none a power of two, which would put
 * every row of a matrix on the same cache sets (#163). */
#define BMB_DEFAULT_VECTOR_SIZE  10000000u
#define BMB_DEFAULT_LEVEL2_SIZE  5000u
#define BMB_DEFAULT_LEVEL3_SIZE  2000u

/* Reduces range to the single point value. */
void bmb_range_set_single(bmb_range_t *range, size_t value);

/* Writes a short human-readable form of range into buf ("4", or
 * "1, 2, 4, 8", elided with an ellipsis when there are many points). What
 * does not fit in size bytes is left out whole, never cut. */
void bmb_range_describe(const bmb_range_t *range, char *buf, size_t size);

typedef struct {
    unsigned int warmup;      /* -x, --warmup */
    unsigned int iterations;  /* -i, --iterations */
    unsigned int batch;       /* -b, --batch; 0 = choose automatically */

    bmb_range_t vector_size;  /* -v, --vector-size    (level 1) */
    int vector_size_set;      /* whether -v/--vector-size was given */

    bmb_range_t matrix_dim1;  /* -m, --matrix-dim1    (level 2 & 3) */
    int matrix_dim1_set;      /* whether -m/--matrix-dim1 was given */
    bmb_range_t matrix_dim2;  /* -M, --matrix-dim2    (level 2 & 3) */
    int matrix_dim2_set;      /* whether -M was given; without it dim2
                               * follows dim1 point by point (square
                               * matrices) and matrix_dim2 is unused */
    bmb_range_t matrix_dim3;  /* -K, --matrix-dim3    (GEMM's K, #215) */
    int matrix_dim3_set;      /* whether -K was given; without it K is
                               * dim1 (M) and matrix_dim3 is unused */

    bmb_range_t thread_count; /* -t, --thread-count */
    int thread_count_set;     /* whether -t/--thread-count was given */
    int star;                 /* --star (#173): -t's counts are instances
                               * of one thread, each on a core of its own */

    int statistics;           /* -s, --statistics */
    int verify;               /* -c, --verify */
    int column_major;         /* -L, --layout col: matrices stored and
                               * passed column-major, as Fortran does */
    int layout_set;           /* whether -L/--layout was given */
    /* The routine's arguments (#221), one value per run; empty or 0 when
     * not given, the routine's default then. Upper case, whichever case
     * they were given in. Which a routine takes, and which letters, is
     * the routine's to say (bmb_benchmark_t.args). */
    char trans[3];            /* --trans: N, T or C; two for GEMM, A then B */
    char uplo;                /* --uplo: U or L */
    char side;                /* --side: L or R */
    char diag;                /* --diag: N or U */
    /* Batched calls (#159): how many matrices, 0 when not given (1, one
     * call), and how they are passed, -1 when not given (loop). */
    unsigned int batch_count; /* --batch-count */
    int batch_mode;           /* --batch-mode: a bmb_batch_mode_t */
    int cache_cold;           /* -k, --cache cold: each timed call finds its
                               * operands out of the caches (#160) */
    int fill;                 /* --fill: a bmb_fill_t (#335) */
    /* --input (#336): the operands read from files, and the sets of them,
     * each a point; 0 and 0 without. */
    bmb_input_spec_t inputs[BMB_MAX_INPUTS];
    size_t input_count;
    size_t input_sets;
    unsigned int align;       /* -a, --align: the bytes every operand is
                               * aligned to (#163) */
    unsigned int ld_pad;      /* -p, --ld-pad: what is added to a matrix's
                               * leading dimension, in elements (#163) */
    int ld_pad_set;           /* whether -p/--ld-pad was given */
    /* Time-based warm-up and sampling (#164), in seconds; 0 is off. */
    double warmup_time;       /* -w, --warmup-time: calls repeated for this
                               * long before the first point of each thread
                               * count, on top of -x */
    double min_time;          /* -T, --min-time: samples beyond -i until
                               * their total reaches it */
    double max_spread;        /* -e, --max-spread: then samples until their
                               * interquartile range is at most this, in
                               * percent of their median */
    double max_time;          /* -E, --max-time: past it, sampling stops
                               * whatever -T and -e ask */

    char *label;              /* -l, --label; NULL when not given */

    /* The machine's peak, as the user gives it (#249), for the report to
     * judge the rates by; 0 when not given, never estimated. */
    double peak_gflops;       /* --peak-gflops: one core's, in GFLOP/s */
    double peak_gbs;          /* --peak-gbs: the memory bandwidth, GB/s */

    char *output_file;        /* -o, --output */
    bmb_output_format_t output_format;
    int output_format_set;    /* whether -f/--output-format was given */
} bmb_options_t;

typedef enum {
    BMB_OPTIONS_OK = 0,
    BMB_OPTIONS_HELP,
    BMB_OPTIONS_VERSION,
    BMB_OPTIONS_ERROR
} bmb_options_status_t;

/* Parses argv into opts, filling defaults for anything not given on the
 * command line. Returns BMB_OPTIONS_HELP for -h/--help, BMB_OPTIONS_VERSION
 * for -V/--version (the message has already been printed in both cases),
 * and BMB_OPTIONS_ERROR on a malformed command line (an error message has
 * already been printed). In all three the caller should stop and return
 * early. */
bmb_options_status_t bmb_options_parse(int argc, char *argv[], bmb_options_t *opts);

void bmb_options_free(bmb_options_t *opts);

void bmb_options_print_help(const char *prog_name);

void bmb_options_print_version(void);

#endif /* BMB_OPTIONS_H */
