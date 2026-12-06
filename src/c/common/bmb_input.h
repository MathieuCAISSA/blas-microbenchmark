#ifndef BMB_INPUT_H
#define BMB_INPUT_H

#include <stddef.h>
#include <stdint.h>

/* Operands read from files (--input, #336): a matrix or a vector in
 * Matrix Market's dense format (.mtx, "array") or NumPy's (.npy), told
 * apart by the name's extension.
 *
 * bmb_input_probe() reads what a file says it holds, and its SHA-256,
 * without keeping its values: the sizes it gives are checked against the
 * routine and against the memory before anything is allocated.
 * bmb_input_read() then reads the values, as doubles. */

typedef enum {
    BMB_INPUT_GENERAL,
    BMB_INPUT_SYMMETRIC,  /* Matrix Market's: the lower triangle stored */
    BMB_INPUT_SKEW,       /* skew-symmetric: below the diagonal only */
    BMB_INPUT_HERMITIAN   /* the lower triangle, the upper its conjugate */
} bmb_input_symmetry_t;

typedef struct {
    const char *path;
    int npy;              /* 1: NumPy's format; 0: Matrix Market's */
    size_t rows, cols;    /* a vector is rows x 1, whichever way given */
    int vector;           /* 1 when the file holds one dimension */
    int complex;          /* 1: each element a (real, imaginary) pair */
    int bytes;            /* .npy: each real part's bytes, 4 or 8; .mtx: 0,
                           * decimal text */
    int fortran;          /* .npy: stored column by column */
    int symmetry;         /* .mtx: a bmb_input_symmetry_t */
    long offset;          /* where the values start */
    char sha256[65];      /* of the whole file, in hexadecimal */
} bmb_input_file_t;

/* The largest number of rows or columns a file may give: what a BLAS
 * dimension (an int) holds. */
#define BMB_INPUT_MAX_DIM 2147483647u

/* Reads path's header into f and hashes the file. 0, or -1 with msg
 * saying what is wrong (a file that cannot be read, another format,
 * a coordinate (sparse) Matrix Market file, a type or shape this does
 * not read). */
int bmb_input_probe(const char *path, bmb_input_file_t *f, char *msg, size_t size);

/* The doubles f's values take: rows x cols, twice that for a complex
 * file; 0 when that would wrap size_t. */
size_t bmb_input_doubles(const bmb_input_file_t *f);

/* Reads f's values into dst, bmb_input_doubles(f) of them, row by row,
 * each complex element a (real, imaginary) pair; a symmetric, skew or
 * Hermitian Matrix Market file expanded to the whole matrix. 0, or -1
 * with msg saying what is wrong (fewer values than the header says, a
 * value that is not a finite number, values past the last). */
int bmb_input_read(const bmb_input_file_t *f, double *dst, char *msg, size_t size);

/* SHA-256 of n bytes, as 64 hexadecimal digits and a NUL in hex.
 * Exported for its unit test. */
typedef struct {
    uint32_t h[8];
    uint64_t length;
    unsigned char block[64];
    size_t used;
} bmb_sha256_t;

void bmb_sha256_init(bmb_sha256_t *s);
void bmb_sha256_update(bmb_sha256_t *s, const void *data, size_t n);
void bmb_sha256_hex(bmb_sha256_t *s, char hex[65]);

#endif /* BMB_INPUT_H */
