#include <cblas.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#include "bmb_bench.h"
#include "bmb_prec.h"
#include "bmb_verify.h"

/* strsv, dtrsv, ctrsv and ztrsv, one per precision (bmb_prec.h).
 * Square routine: only dim1 (= N) is used, swept via --matrix-dim1.
 * X is overwritten in place by the call; it is restored from x0 before
 * every call so the benchmark is stable across --iterations. */
typedef struct {
    int order; /* CblasRowMajor, or CblasColMajor with --layout col */
    int col;   /* 1 with --layout col */
    bmb_int n;
    bmb_int lda;
    char uplo, trans, diag; /* --uplo, --trans, --diag */
    bmb_real_t *a;  /* N x N, in the order of --layout, the triangle --uplo gives used */
    bmb_real_t *x0; /* template */
    bmb_real_t *x;  /* working buffer, restored by reset() before each call */
} bmb_ctx_t;

/* Off the diagonal, small enough to keep the matrix diagonally dominant
 * (at most 0.5 / n, each part of a complex element half that), and
 * neither symmetric nor Hermitian: with a constant there, the upper
 * triangle read row-major equals the one read column-major, and --verify
 * could not tell a library that ignored --layout, or conjugated A. */
static bmb_real_t bmb_off_diagonal(size_t i, size_t j, size_t n)
{
    return (bmb_real_t) ((i * 7 + j * 3) % 11 + 1) / (BMB_R(24.0) * BMB_PARTS * (bmb_real_t) n);
}

static void *setup(size_t dim1, size_t dim2, unsigned int thread_count)
{
    bmb_ctx_t *ctx;
    size_t n = dim1;
    const size_t lda = bmb_bench_ld(n, n, BMB_ELEM_BYTES);
    size_t i;

    (void) dim2;
    (void) thread_count;

#if BMB_ELEM_BYTES > 8
    if (lda == 0) {
        bmb_bench_too_large();
        return NULL;
    }
#endif
    ctx = malloc(sizeof(*ctx));
    if (ctx == NULL) {
        return NULL;
    }

    ctx->n = (bmb_int) n;
    ctx->lda = (bmb_int) lda;
    ctx->uplo = bmb_bench_uplo();
    ctx->trans = bmb_bench_trans(0);
    ctx->diag = bmb_bench_diag();
    ctx->col = bmb_bench_column_major();
    ctx->order = ctx->col ? CblasColMajor : CblasRowMajor;
    ctx->a = bmb_bench_alloc(n * lda * BMB_ELEM_BYTES);
    ctx->x0 = bmb_bench_alloc(n * BMB_ELEM_BYTES);
    ctx->x = bmb_bench_alloc(n * BMB_ELEM_BYTES);
    if (ctx->a == NULL || ctx->x0 == NULL || ctx->x == NULL) {
        free(ctx->a);
        free(ctx->x0);
        free(ctx->x);
        free(ctx);
        return NULL;
    }

    for (i = 0; i < n; i++) {
        size_t j;

        for (j = 0; j < n; j++) {
            bmb_real_t *e = &ctx->a[BMB_PARTS * (i * lda + j)];

            /* Diagonally dominant so the triangular solve is well-conditioned. */
            e[0] = (i == j) ? (bmb_real_t) (n + 1) : bmb_off_diagonal(i, j, n);
#if BMB_COMPLEX
            e[1] = (i == j) ? BMB_R(0.5) : bmb_off_diagonal(j + 5, i, n);
#endif
        }
        for (j *= BMB_PARTS; j < BMB_PARTS * lda; j++) {
            ctx->a[BMB_PARTS * i * lda + j] = BMB_R(0.0);
        }
    }
    /* A file's A (#336) in place of it. */
    bmb_operand_file("A", ctx->a, n, n, lda, ctx->col);
    /* Away from zero, so that the solution stays of the size of x. */
    bmb_operand_rhs("X", ctx->x0, n);
    memcpy(ctx->x, ctx->x0, n * BMB_ELEM_BYTES);

    return ctx;
}

static void call(void *vctx)
{
    bmb_ctx_t *ctx = vctx;

    BMB_CBLAS(trsv)(ctx->order, BMB_CBLAS_UPLO(ctx->uplo), BMB_CBLAS_TRANS(ctx->trans),
                    BMB_CBLAS_DIAG(ctx->diag), ctx->n,
                    (const void *) ctx->a, ctx->lda, (void *) ctx->x, 1);
}

static void reset(void *vctx)
{
    bmb_ctx_t *ctx = vctx;

    memcpy(ctx->x, ctx->x0, (size_t) ctx->n * BMB_ELEM_BYTES);
}

static void teardown(void *vctx)
{
    bmb_ctx_t *ctx = vctx;

    free(ctx->a);
    free(ctx->x0);
    free(ctx->x);
    free(ctx);
}

static double flops(size_t dim1, size_t dim2)
{
    const double d1 = (double) dim1;

    (void) dim2;
    return BMB_FLOP_FACTOR * d1 * (d1 + 1.0);
}

static double bytes(size_t dim1, size_t dim2)
{
    const double d1 = (double) dim1;

    (void) dim2;
    return (double) BMB_ELEM_BYTES * (d1 * (d1 + 1.0) / 2.0 + 2.0 * d1);
}

/* --verify: the residual, in double. op(A), the triangle --uplo gives
 * with --trans and --diag, times the solution must give back the
 * template, which the driver has just restored x from. */
static int verify(void *vctx, char *msg, size_t size)
{
    bmb_ctx_t *ctx = vctx;
    const size_t p = BMB_PARTS;
    size_t n = (size_t) ctx->n, i;
    double *ux = malloc((4 * p + 1) * n * sizeof(double));
    int ok;

    if (ux == NULL) {
        return -1;
    }
    double *uxabs = ux + p * n, *scale = uxabs + n, *x = scale + p * n, *x0 = x + p * n;

    if (!bmb_verify_skip()) {
        call(ctx);
    }
    bmb_perturb(&ctx->x[0]);
    bmb_to_double(x, ctx->x, n);
    bmb_to_double(x0, ctx->x0, n);
    bmb_matvec(BMB_VERIFY_TRI(ctx->uplo, ctx->trans, ctx->diag), ctx->col, n, n, ctx->a,
               (size_t) ctx->lda, x, NULL, ux, uxabs);
    for (i = 0; i < n; i++) {
#if BMB_COMPLEX
        scale[2 * i] = scale[2 * i + 1] = uxabs[i] + (fabs(x0[2 * i]) + fabs(x0[2 * i + 1]));
#else
        scale[i] = uxabs[i] + fabs(x0[i]);
#endif
    }
    ok = bmb_verify_close(ctx->uplo == 'U' && ctx->trans == 'N' ? "U*x, the residual" BMB_PARTS_NOTE
                                                                 : "op(A)*x, the residual" BMB_PARTS_NOTE,
                          ux, x0, scale, p * n,
                          bmb_tolerance(n), msg, size);
    free(ux);
    return !ok;
}

/* --input (#336): A, N x N, its triangle --uplo gives read, and x, of N elements. */
static const bmb_operand_spec_t operands[] = {
    {"A", BMB_DIM_1, BMB_DIM_1, BMB_WHEN_NEVER, 0, 0, BMB_SHAPE_FULL},
    {"X", BMB_DIM_1, BMB_DIM_ONE, BMB_WHEN_NEVER, 0, 0, BMB_SHAPE_FULL},
    {NULL, 0, 0, 0, 0, 0, 0}
};

int main(int argc, char *argv[])
{
    bmb_benchmark_t bench = {0};

    bench.routine_name = BMB_ROUTINE(trsv);
    BMB_OPERANDS(bench, operands);
    bench.dim1_label = "Matrix dim (N)";
    bench.dim2_label = NULL;
    bench.use_vector_range = 0;
    bench.level = 2;
    bench.fill_alone = 1;
    bench.args = BMB_ARG_UPLO | BMB_ARG_TRANS | BMB_ARG_DIAG;
    bench.trans_letters = BMB_TRANS_LETTERS;
    bench.setup = setup;
    bench.call = call;
    bench.reset = reset;
    bench.reset_every_call = 1;
    bench.teardown = teardown;
    bench.verify = verify;
    bench.flops = flops;
    bench.bytes = bytes;

    return bmb_benchmark_main(argc, argv, &bench);
}
