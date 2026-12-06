#include "bmb_input.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- SHA-256 (FIPS 180-4), so that a result names the very bytes it
 * was measured on without a library for it. ---- */

static const uint32_t bmb_sha256_k[64] = {
    0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u, 0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
    0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u, 0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
    0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu, 0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
    0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u, 0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
    0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u, 0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
    0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u, 0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
    0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u, 0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
    0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u, 0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u
};

static uint32_t bmb_rotr(uint32_t x, int n)
{
    return (x >> n) | (x << (32 - n));
}

static void bmb_sha256_block(bmb_sha256_t *s, const unsigned char *p)
{
    uint32_t w[64], a, b, c, d, e, f, g, h;
    int i;

    for (i = 0; i < 16; i++) {
        w[i] = (uint32_t) p[4 * i] << 24 | (uint32_t) p[4 * i + 1] << 16 | (uint32_t) p[4 * i + 2] << 8
               | (uint32_t) p[4 * i + 3];
    }
    for (i = 16; i < 64; i++) {
        const uint32_t s0 = bmb_rotr(w[i - 15], 7) ^ bmb_rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
        const uint32_t s1 = bmb_rotr(w[i - 2], 17) ^ bmb_rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);

        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    a = s->h[0], b = s->h[1], c = s->h[2], d = s->h[3];
    e = s->h[4], f = s->h[5], g = s->h[6], h = s->h[7];
    for (i = 0; i < 64; i++) {
        const uint32_t t1 = h + (bmb_rotr(e, 6) ^ bmb_rotr(e, 11) ^ bmb_rotr(e, 25)) + ((e & f) ^ (~e & g))
                            + bmb_sha256_k[i] + w[i];
        const uint32_t t2 = (bmb_rotr(a, 2) ^ bmb_rotr(a, 13) ^ bmb_rotr(a, 22)) + ((a & b) ^ (a & c) ^ (b & c));

        h = g, g = f, f = e, e = d + t1;
        d = c, c = b, b = a, a = t1 + t2;
    }
    s->h[0] += a, s->h[1] += b, s->h[2] += c, s->h[3] += d;
    s->h[4] += e, s->h[5] += f, s->h[6] += g, s->h[7] += h;
}

void bmb_sha256_init(bmb_sha256_t *s)
{
    static const uint32_t h0[8] = {0x6a09e667u, 0xbb67ae85u, 0x3c6ef372u, 0xa54ff53au,
                                   0x510e527fu, 0x9b05688cu, 0x1f83d9abu, 0x5be0cd19u};

    memcpy(s->h, h0, sizeof(h0));
    s->length = 0;
    s->used = 0;
}

void bmb_sha256_update(bmb_sha256_t *s, const void *data, size_t n)
{
    const unsigned char *p = data;

    s->length += n;
    while (n > 0) {
        size_t take = 64 - s->used;

        if (take > n) {
            take = n;
        }
        memcpy(s->block + s->used, p, take);
        s->used += take;
        p += take;
        n -= take;
        if (s->used == 64) {
            bmb_sha256_block(s, s->block);
            s->used = 0;
        }
    }
}

void bmb_sha256_hex(bmb_sha256_t *s, char hex[65])
{
    const uint64_t bits = s->length * 8;
    unsigned char pad = 0x80, len[8];
    int i;

    bmb_sha256_update(s, &pad, 1);
    pad = 0;
    while (s->used != 56) {
        bmb_sha256_update(s, &pad, 1);
    }
    for (i = 0; i < 8; i++) {
        len[i] = (unsigned char) (bits >> (56 - 8 * i));
    }
    bmb_sha256_update(s, len, 8);
    for (i = 0; i < 8; i++) {
        snprintf(hex + 8 * i, 9, "%08x", (unsigned int) s->h[i]);
    }
}

/* ---- Reading the files ---- */

/* 1 when name ends with ext, in either case. */
static int bmb_ends_with(const char *name, const char *ext)
{
    size_t n = strlen(name), e = strlen(ext), i;

    if (n < e) {
        return 0;
    }
    for (i = 0; i < e; i++) {
        if (tolower((unsigned char) name[n - e + i]) != ext[i]) {
            return 0;
        }
    }
    return 1;
}

/* The whole file's SHA-256 into f, and 0; -1 on a read error. */
static int bmb_hash_file(FILE *in, bmb_input_file_t *f)
{
    unsigned char buf[65536];
    bmb_sha256_t s;
    size_t n;

    bmb_sha256_init(&s);
    while ((n = fread(buf, 1, sizeof(buf), in)) > 0) {
        bmb_sha256_update(&s, buf, n);
    }
    if (ferror(in)) { /* GCOVR_EXCL_BR_LINE: a read error on a regular file just opened, which no test can cause */
        return -1;     /* GCOVR_EXCL_LINE: a read error on a regular file just opened, which no test can cause */
    }
    bmb_sha256_hex(&s, f->sha256);
    return 0;
}

/* A size from a header: digits only, at most BMB_INPUT_MAX_DIM, and at
 * least 1. Advances *p past it. */
static int bmb_header_size(const char **p, size_t *value)
{
    const char *s = *p;
    unsigned long long v = 0;

    if (!isdigit((unsigned char) *s)) {
        return -1;
    }
    while (isdigit((unsigned char) *s)) {
        v = v * 10 + (unsigned long long) (*s - '0');
        if (v > BMB_INPUT_MAX_DIM) {
            return -1;
        }
        s++;
    }
    if (v == 0) {
        return -1;
    }
    *value = (size_t) v;
    *p = s;
    return 0;
}

/* The spaces and tabs at p, counted: a count, not a pointer, which
 * CodeQL's cpp/inconsistent-null-check took for one that may be NULL. */
static size_t bmb_spaces(const char *p)
{
    size_t n = 0;

    while (p[n] == ' ' || p[n] == '\t') {
        n++;
    }
    return n;
}

/* The value of key in NumPy's header, a Python dict literal: where it
 * starts, or NULL. */
static const char *bmb_npy_value(const char *header, const char *key)
{
    const char *p = strstr(header, key);

    if (p == NULL) {
        return NULL;
    }
    p += strlen(key);
    p += bmb_spaces(p);
    if (*p != ':') {
        return NULL;
    }
    p++;
    return p + bmb_spaces(p);
}

/* A NumPy file's header, read into f: its values' type, their order and
 * its shape, and where the values start; 0, or -1 with a message. The
 * format (numpy.lib.format): the magic string, a version, the header's
 * length, then the header, a Python dict literal, padded with spaces;
 * the values follow it, as many as the shape says and nothing more. Only
 * what NumPy writes for a float or complex array is read: a dict
 * evaluated as Python would be is not. */
static int bmb_probe_npy(FILE *in, bmb_input_file_t *f, char *msg, size_t size)
{
    unsigned char lead[12];
    char header[4096];
    size_t len, lead_len, values;
    const char *p;
    long end;

    if (fread(lead, 1, 10, in) != 10 || memcmp(lead, "\x93NUMPY", 6) != 0) {
        snprintf(msg, size, "%s is not a NumPy file (.npy): it does not start as one", f->path);
        return -1;
    }
    /* Version 1 gives the header's length in 2 bytes, 2 and 3 in 4;
     * version 3 differs from 2 only in the header's encoding, UTF-8, and
     * the keys read are ASCII. */
    if (lead[6] == 1) {
        len = (size_t) lead[8] | (size_t) lead[9] << 8;
        lead_len = 10;
    } else if (lead[6] == 2 || lead[6] == 3) {
        if (fread(lead + 10, 1, 2, in) != 2) {
            snprintf(msg, size, "%s: its NumPy header is cut short", f->path);
            return -1;
        }
        len = (size_t) lead[8] | (size_t) lead[9] << 8 | (size_t) lead[10] << 16 | (size_t) lead[11] << 24;
        lead_len = 12;
    } else {
        snprintf(msg, size, "%s: NumPy format version %d, where 1, 2 and 3 are read", f->path, lead[6]);
        return -1;
    }
    if (len >= sizeof(header) || fread(header, 1, len, in) != len) {
        snprintf(msg, size, "%s: its NumPy header is cut short, or longer than 4095 bytes", f->path);
        return -1;
    }
    header[len] = '\0';
    f->offset = (long) (lead_len + len);

    /* The type: '<' little-endian, which every machine this runs on is;
     * big-endian or another type is refused, not converted. */
    p = bmb_npy_value(header, "'descr'");
    if (p != NULL && strncmp(p, "'<f8'", 5) == 0) {
        f->bytes = 8;
    } else if (p != NULL && strncmp(p, "'<f4'", 5) == 0) {
        f->bytes = 4;
    } else if (p != NULL && strncmp(p, "'<c16'", 6) == 0) {
        f->bytes = 8, f->complex = 1;
    } else if (p != NULL && strncmp(p, "'<c8'", 5) == 0) {
        f->bytes = 4, f->complex = 1;
    } else {
        snprintf(msg, size, "%s: its values are not float32, float64, complex64 or complex128, "
                 "little-endian, which are read", f->path);
        return -1;
    }
    /* True: column by column, as Matrix Market gives them too. */
    p = bmb_npy_value(header, "'fortran_order'");
    if (p != NULL && strncmp(p, "True", 4) == 0) {
        f->fortran = 1;
    } else if (p == NULL || strncmp(p, "False", 5) != 0) {
        snprintf(msg, size, "%s: its NumPy header has no fortran_order", f->path);
        return -1;
    }
    /* A tuple: (n,) a vector, (m, n) a matrix; Python allows a trailing
     * comma after either. */
    p = bmb_npy_value(header, "'shape'");
    if (p == NULL || *p != '(') {
        snprintf(msg, size, "%s: its NumPy header has no shape", f->path);
        return -1;
    }
    p += 1 + bmb_spaces(p + 1);
    if (bmb_header_size(&p, &f->rows) != 0) {
        snprintf(msg, size, "%s: a shape of one or two sizes from 1 to %u is read", f->path, BMB_INPUT_MAX_DIM);
        return -1;
    }
    p += bmb_spaces(p);
    if (*p == ',') {
        p += 1 + bmb_spaces(p + 1);
    }
    if (*p == ')') {
        f->cols = 1;
        f->vector = 1;
    } else {
        if (bmb_header_size(&p, &f->cols) == 0) {
            p += bmb_spaces(p);
            if (*p == ',') {
                p += 1 + bmb_spaces(p + 1);
            }
        }
        if (f->cols == 0 || *p != ')') {
            snprintf(msg, size, "%s: a shape of one or two sizes from 1 to %u is read", f->path,
                     BMB_INPUT_MAX_DIM);
            return -1;
        }
    }

    /* As many bytes of values as the shape says, no more, no less. */
    values = bmb_input_doubles(f);
    if (values == 0 || values > (size_t) -1 / (size_t) f->bytes) { /* GCOVR_EXCL_BR_LINE: values is 0 only on a 32-bit size_t */
        snprintf(msg, size, "%s: a shape too large for this machine's sizes", f->path);
        return -1;
    }
    if (fseek(in, 0, SEEK_END) != 0 || (end = ftell(in)) < 0) { /* GCOVR_EXCL_BR_LINE: fseek or ftell failing on a regular file */
        /* GCOVR_EXCL_START: fseek or ftell failing on a regular file */
        snprintf(msg, size, "%s cannot be read", f->path);
        return -1;
        /* GCOVR_EXCL_STOP */
    }
    if ((unsigned long) (end - f->offset) != values * (size_t) f->bytes) {
        snprintf(msg, size, "%s holds %ld bytes of values, where its shape says %zu", f->path,
                 end - f->offset, values * (size_t) f->bytes);
        return -1;
    }
    return 0;
}

/* Reads a line into buf (without its end), 0; -1 at the end of the file
 * or for a line longer than size - 1. */
static int bmb_read_line(FILE *in, char *buf, size_t size)
{
    size_t n;

    if (fgets(buf, (int) size, in) == NULL) {
        return -1;
    }
    n = strlen(buf);
    if (n > 0 && buf[n - 1] == '\n') {
        buf[--n] = '\0';
    } else if (!feof(in)) {
        return -1;
    }
    if (n > 0 && buf[n - 1] == '\r') {
        buf[--n] = '\0';
    }
    return 0;
}

/* word, one of Matrix Market's, compared in either case. */
static int bmb_word_is(const char *word, const char *want)
{
    while (*word != '\0' && *want != '\0') {
        if (tolower((unsigned char) *word) != *want) {
            return 0;
        }
        word++, want++;
    }
    return *word == *want;
}

static int bmb_probe_mtx(FILE *in, bmb_input_file_t *f, char *msg, size_t size)
{
    char line[1024], banner[16], object[32], format[32], field[32], symmetry[32];
    const char *p;
    long pos;

    if (bmb_read_line(in, line, sizeof(line)) != 0
        || sscanf(line, "%15s %31s %31s %31s %31s", banner, object, format, field, symmetry) != 5
        || !bmb_word_is(banner, "%%matrixmarket") || !bmb_word_is(object, "matrix")) {
        snprintf(msg, size, "%s is not a Matrix Market file (.mtx): its first line is not "
                 "\"%%%%MatrixMarket matrix array <field> <symmetry>\"", f->path);
        return -1;
    }
    if (bmb_word_is(format, "coordinate")) {
        snprintf(msg, size, "%s is a sparse matrix (Matrix Market's coordinate format): "
                 "the BLAS takes dense matrices, the array format", f->path);
        return -1;
    }
    if (!bmb_word_is(format, "array")) {
        snprintf(msg, size, "%s: Matrix Market format %s, where array is read", f->path, format);
        return -1;
    }
    if (bmb_word_is(field, "complex")) {
        f->complex = 1;
    } else if (!bmb_word_is(field, "real") && !bmb_word_is(field, "integer")) {
        snprintf(msg, size, "%s: Matrix Market field %s, where real, integer and complex are read", f->path, field);
        return -1;
    }
    if (bmb_word_is(symmetry, "general")) {
        f->symmetry = BMB_INPUT_GENERAL;
    } else if (bmb_word_is(symmetry, "symmetric")) {
        f->symmetry = BMB_INPUT_SYMMETRIC;
    } else if (bmb_word_is(symmetry, "skew-symmetric")) {
        f->symmetry = BMB_INPUT_SKEW;
    } else if (bmb_word_is(symmetry, "hermitian") && f->complex) {
        f->symmetry = BMB_INPUT_HERMITIAN;
    } else {
        snprintf(msg, size, "%s: Matrix Market symmetry %s, where general, symmetric, skew-symmetric "
                 "and, for a complex matrix, hermitian are read", f->path, symmetry);
        return -1;
    }
    /* Comments, then the sizes. */
    do {
        if (bmb_read_line(in, line, sizeof(line)) != 0) {
            snprintf(msg, size, "%s: no line giving the sizes", f->path);
            return -1;
        }
        p = line + bmb_spaces(line);
    } while (*p == '%' || *p == '\0');
    if (bmb_header_size(&p, &f->rows) != 0 || (*p != ' ' && *p != '\t')
        || (p += bmb_spaces(p), bmb_header_size(&p, &f->cols)) != 0 || p[bmb_spaces(p)] != '\0') {
        snprintf(msg, size, "%s: its sizes are not two numbers from 1 to %u, rows then columns", f->path,
                 BMB_INPUT_MAX_DIM);
        return -1;
    }
    if (f->symmetry != BMB_INPUT_GENERAL && f->rows != f->cols) {
        snprintf(msg, size, "%s: %s, but %zu x %zu", f->path, symmetry, f->rows, f->cols);
        return -1;
    }
    /* Two sizes up to INT_MAX, times two parts, fit a 64-bit size_t:
     * only a 32-bit build can refuse them here. */
    if (bmb_input_doubles(f) == 0) { /* GCOVR_EXCL_BR_LINE: only a 32-bit size_t, which no coverage job has */
        /* GCOVR_EXCL_START: only a 32-bit size_t, which no coverage job has */
        snprintf(msg, size, "%s: a size too large for this machine's sizes", f->path);
        return -1;
        /* GCOVR_EXCL_STOP */
    }
    pos = ftell(in);
    if (pos < 0) { /* GCOVR_EXCL_BR_LINE: ftell failing on a regular file */
        /* GCOVR_EXCL_START: ftell failing on a regular file */
        snprintf(msg, size, "%s cannot be read", f->path);
        return -1;
        /* GCOVR_EXCL_STOP */
    }
    f->offset = pos;
    return 0;
}

int bmb_input_probe(const char *path, bmb_input_file_t *f, char *msg, size_t size)
{
    FILE *in;
    int r;

    memset(f, 0, sizeof(*f));
    f->path = path;
    if (bmb_ends_with(path, ".npy")) {
        f->npy = 1;
    } else if (!bmb_ends_with(path, ".mtx")) {
        snprintf(msg, size, "%s: neither .mtx (Matrix Market) nor .npy (NumPy)", path);
        return -1;
    }
    in = fopen(path, "rb");
    if (in == NULL) {
        snprintf(msg, size, "%s cannot be opened", path);
        return -1;
    }
    r = f->npy ? bmb_probe_npy(in, f, msg, size) : bmb_probe_mtx(in, f, msg, size);
    if (r == 0 && (fseek(in, 0, SEEK_SET) != 0 || bmb_hash_file(in, f) != 0)) { /* GCOVR_EXCL_BR_LINE: fseek or a read failing on a regular file */
        snprintf(msg, size, "%s cannot be read", path); /* GCOVR_EXCL_LINE: fseek or a read failing on a regular file */
        r = -1;                                         /* GCOVR_EXCL_LINE: fseek or a read failing on a regular file */
    }
    fclose(in);
    return r;
}

size_t bmb_input_doubles(const bmb_input_file_t *f)
{
    const size_t parts = f->complex ? 2 : 1;

    /* Sizes up to INT_MAX, two parts: past a 32-bit size_t only. */
    if (f->rows > (size_t) -1 / f->cols / parts) { /* GCOVR_EXCL_BR_LINE: only a 32-bit size_t, which no coverage job has */
        return 0;                                  /* GCOVR_EXCL_LINE: only a 32-bit size_t, which no coverage job has */
    }
    return f->rows * f->cols * parts;
}

/* An IEEE double or float from its little-endian bytes. */
static double bmb_le_value(const unsigned char *b, int bytes)
{
    uint64_t u = 0;
    int i;

    for (i = bytes - 1; i >= 0; i--) {
        u = u << 8 | b[i];
    }
    if (bytes == 4) {
        uint32_t u32 = (uint32_t) u;
        float v;

        memcpy(&v, &u32, sizeof(v));
        return v;
    } else {
        double v;

        memcpy(&v, &u, sizeof(v));
        return v;
    }
}

static int bmb_read_npy(FILE *in, const bmb_input_file_t *f, double *dst, char *msg, size_t size)
{
    const size_t parts = f->complex ? 2 : 1, elem = parts * (size_t) f->bytes;
    unsigned char buf[16];
    size_t k, p;

    for (k = 0; k < f->rows * f->cols; k++) {
        const size_t i = f->fortran ? k % f->rows : k / f->cols, j = f->fortran ? k / f->rows : k % f->cols;

        if (fread(buf, 1, elem, in) != elem) {
            snprintf(msg, size, "%s: cut short", f->path);
            return -1;
        }
        for (p = 0; p < parts; p++) {
            const double v = bmb_le_value(buf + p * (size_t) f->bytes, f->bytes);

            if (!isfinite(v)) {
                snprintf(msg, size, "%s: element (%zu, %zu) is not a finite number", f->path, i, j);
                return -1;
            }
            dst[(i * f->cols + j) * parts + p] = v;
        }
    }
    return 0;
}

/* The next whitespace-separated word of in into buf: 1; 0 at the end of
 * the file; -1 for a word longer than size - 1. */
static int bmb_read_word(FILE *in, char *buf, size_t size)
{
    size_t n = 0;
    int c;

    do {
        c = getc(in);
    } while (c != EOF && isspace(c));
    if (c == EOF) {
        return 0;
    }
    while (c != EOF && !isspace(c)) {
        if (n + 1 >= size) {
            return -1;
        }
        buf[n++] = (char) c;
        c = getc(in);
    }
    buf[n] = '\0';
    return 1;
}

static int bmb_read_number(FILE *in, const bmb_input_file_t *f, double *v, char *msg, size_t size)
{
    char word[128], *end;
    int r = bmb_read_word(in, word, sizeof(word));

    if (r == 0) {
        snprintf(msg, size, "%s: fewer values than its sizes say", f->path);
        return -1;
    }
    if (r < 0 || (*v = strtod(word, &end), end == word || *end != '\0') || !isfinite(*v)) {
        snprintf(msg, size, "%s: a value that is not a finite number: %.40s", f->path, r < 0 ? "(too long)" : word);
        return -1;
    }
    return 0;
}

static int bmb_read_mtx(FILE *in, const bmb_input_file_t *f, double *dst, char *msg, size_t size)
{
    const size_t parts = f->complex ? 2 : 1;
    char word[8];
    size_t i, j, p;

    for (j = 0; j < f->cols; j++) {
        /* Column by column; below the diagonal only, or from it, for the
         * symmetric kinds. */
        i = f->symmetry == BMB_INPUT_GENERAL ? 0 : f->symmetry == BMB_INPUT_SKEW ? j + 1 : j;
        if (f->symmetry == BMB_INPUT_SKEW) {
            for (p = 0; p < parts; p++) {
                dst[(j * f->cols + j) * parts + p] = 0.0;
            }
        }
        for (; i < f->rows; i++) {
            double v[2] = {0.0, 0.0};

            for (p = 0; p < parts; p++) {
                if (bmb_read_number(in, f, &v[p], msg, size) != 0) {
                    return -1;
                }
                dst[(i * f->cols + j) * parts + p] = v[p];
            }
            if (f->symmetry != BMB_INPUT_GENERAL && i != j) {
                const double re = f->symmetry == BMB_INPUT_SKEW ? -v[0] : v[0];
                const double im = f->symmetry == BMB_INPUT_SKEW ? -v[1]
                                  : f->symmetry == BMB_INPUT_HERMITIAN ? -v[1] : v[1];

                dst[(j * f->cols + i) * parts] = re;
                if (parts == 2) {
                    dst[(j * f->cols + i) * parts + 1] = im;
                }
            }
        }
    }
    if (bmb_read_word(in, word, sizeof(word)) != 0) {
        snprintf(msg, size, "%s: more values than its sizes say", f->path);
        return -1;
    }
    return 0;
}

int bmb_input_read(const bmb_input_file_t *f, double *dst, char *msg, size_t size)
{
    FILE *in = fopen(f->path, "rb");
    int r;

    if (in == NULL) {
        snprintf(msg, size, "%s cannot be opened", f->path);
        return -1;
    }
    if (fseek(in, f->offset, SEEK_SET) != 0) { /* GCOVR_EXCL_BR_LINE: fseek failing on a regular file */
        /* GCOVR_EXCL_START: fseek failing on a regular file */
        snprintf(msg, size, "%s cannot be read", f->path);
        fclose(in);
        return -1;
        /* GCOVR_EXCL_STOP */
    }
    r = f->npy ? bmb_read_npy(in, f, dst, msg, size) : bmb_read_mtx(in, f, dst, msg, size);
    fclose(in);
    return r;
}
