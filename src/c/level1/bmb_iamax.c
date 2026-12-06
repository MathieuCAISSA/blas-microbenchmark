#include <cblas.h>
#include <math.h>
#include <stdlib.h>

#include "bmb_bench.h"
#include "bmb_prec.h"
#include "bmb_verify.h"

/* isamax, idamax, icamax and izamax, one per precision (bmb_prec.h): the
 * index of the element of largest absolute value, |re| + |im| for a
 * complex one, the first if several; 0-based, as CBLAS gives it. BLAS
 * puts the i before the precision (BMB_CBLAS_INDEX). */
typedef struct {
    bmb_int n;
    size_t max; /* where setup() put the largest element */
    bmb_real_t *x;
    volatile size_t sink;
} bmb_ctx_t;

static void *setup(size_t dim1, size_t dim2, unsigned int thread_count)
{
    bmb_ctx_t *ctx;

    (void) dim2;
    (void) thread_count;

    ctx = malloc(sizeof(*ctx));
    if (ctx == NULL) {
        return NULL;
    }

    ctx->n = (bmb_int) dim1;
    ctx->x = bmb_bench_alloc(dim1 * BMB_ELEM_BYTES);
    if (ctx->x == NULL) {
        free(ctx);
        return NULL;
    }

    if (bmb_operand_file("X", ctx->x, dim1, 1, 1, 0)) {
        /* A file's x (#336) as it is: the answer is the first element
         * of the largest |re| + |im|, as BLAS defines it. */
        double best = -1.0;
        size_t i;

        for (i = 0; i < dim1; i++) {
            double a = fabs((double) ctx->x[BMB_PARTS * i]);

#if BMB_COMPLEX
            a += fabs((double) ctx->x[2 * i + 1]);
#endif
            if (a > best) {
                best = a;
                ctx->max = i;
            }
        }
        return ctx;
    }
    /* The fill repeats every 100 elements, its largest values tied; one
     * element larger than any other (a real part of 1, where the fill's
     * are at most 0.5), two thirds of the way in, is the answer whatever
     * the library does with ties, and --verify knows it. Scaled as the
     * fill under --fill subnormal, so that every element is subnormal
     * (#352); under --fill zero, the one that is not zero. */
    bmb_fill(ctx->x, dim1, 0, 31);
    ctx->max = 2 * dim1 / 3;
    ctx->x[BMB_PARTS * ctx->max] = bmb_bench_fill() == BMB_FILL_SUBNORMAL ? bmb_subnormal_scale() : BMB_R(1.0);

    return ctx;
}

static void call(void *vctx)
{
    bmb_ctx_t *ctx = vctx;

    ctx->sink = BMB_CBLAS_INDEX(amax)(ctx->n, (const void *) ctx->x, 1);
}

static void teardown(void *vctx)
{
    bmb_ctx_t *ctx = vctx;

    free(ctx->x);
    free(ctx);
}

/* A search: no FLOPs, as copy and swap, and x read once. */
static double bytes(size_t dim1, size_t dim2)
{
    const double d1 = (double) dim1;

    (void) dim2;
    return (double) BMB_ELEM_BYTES * d1;
}

/* --verify: the index setup() put the largest element at, exactly. */
static int verify(void *vctx, char *msg, size_t size)
{
    bmb_ctx_t *ctx = vctx;
    double got, want = (double) ctx->max;

    call(ctx);
    got = (double) ctx->sink;
    bmb_verify_perturb(&got);
    return !bmb_verify_close("the index", &got, &want, NULL, 1, 0.0, msg, size);
}

/* --input (#336): the vector x, of N elements. */
static const bmb_operand_spec_t operands[] = {
    {"X", BMB_DIM_1, BMB_DIM_ONE, BMB_WHEN_NEVER, 0, 0, BMB_SHAPE_FULL},
    {NULL, 0, 0, 0, 0, 0, 0}
};

int main(int argc, char *argv[])
{
    bmb_benchmark_t bench = {0};

    bench.routine_name = BMB_ROUTINE_INDEX(amax);
    BMB_OPERANDS(bench, operands);
    bench.dim1_label = "Vector size";
    bench.dim2_label = NULL;
    bench.use_vector_range = 1;
    bench.level = 1;
    bench.fill_alone = 1;
    bench.setup = setup;
    bench.call = call;
    bench.teardown = teardown;
    bench.verify = verify;
    bench.bytes = bytes;

    return bmb_benchmark_main(argc, argv, &bench);
}
