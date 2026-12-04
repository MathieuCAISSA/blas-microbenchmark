#include <stdlib.h>

#include "bmb_result.h"

void bmb_result_set_init(bmb_result_set_t *rs, const char *routine_name,
                          const char *dim1_label, const char *dim2_label,
                          int has_stats, int has_flops, int has_bytes)
{
    rs->routine_name = routine_name;
    rs->dim1_label = dim1_label;
    rs->dim2_label = dim2_label;
    rs->dim3_label = NULL;
    rs->args = 0;
    rs->trans[0] = '\0';
    rs->uplo = 0;
    rs->side = 0;
    rs->diag = 0;
    rs->batch_count = 1;
    rs->batch_mode = 0;
    rs->label = NULL;
    rs->peak_gflops = 0.0;
    rs->peak_gbs = 0.0;
    rs->verified = 0;
    rs->layout = NULL;
    rs->packed = 0;
    rs->argc = 0;
    rs->argv = NULL;
    rs->warmup = 0;
    rs->iterations = 0;
    rs->batch = 0;
    rs->cache_cold = 0;
    rs->fill = "pattern";
    rs->align = 0;
    rs->ld_pad = 0;
    rs->warmup_time = 0.0;
    rs->min_time = 0.0;
    rs->max_spread = 0.0;
    rs->max_time = 0.0;
    rs->input_type = NULL;
    rs->accumulator_type = NULL;
    rs->star_cpus = NULL;
    rs->inputs = NULL;
    rs->input_count = 0;
    rs->input_sets = 0;
    rs->has_stats = has_stats;
    rs->has_flops = has_flops;
    rs->has_bytes = has_bytes;
    rs->rows = NULL;
    rs->count = 0;
    rs->capacity = 0;
}

int bmb_result_set_add(bmb_result_set_t *rs, const bmb_result_row_t *row)
{
    if (rs->count == rs->capacity) {
        size_t new_capacity = (rs->capacity == 0) ? 8 : rs->capacity * 2;
        bmb_result_row_t *new_rows = realloc(rs->rows, new_capacity * sizeof(*new_rows));

        if (new_rows == NULL) {
            return -1;
        }
        rs->rows = new_rows;
        rs->capacity = new_capacity;
    }

    rs->rows[rs->count++] = *row;
    return 0;
}

void bmb_result_set_free(bmb_result_set_t *rs)
{
    free(rs->rows);
    rs->rows = NULL;
    rs->count = 0;
    rs->capacity = 0;
}
