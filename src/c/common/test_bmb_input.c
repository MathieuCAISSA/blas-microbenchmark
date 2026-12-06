/* Reading operands from files (bmb_input, #336): SHA-256 against the
 * standard's test vectors; Matrix Market's dense files, real, integer
 * and complex, general, symmetric, skew-symmetric and Hermitian, each
 * expanded to the whole matrix, comments and either case taken; NumPy's,
 * float64, float32, complex128 and complex64, in C and Fortran order, a
 * vector of one dimension, versions 1 and 2; and every refusal: another
 * extension, a sparse (coordinate) file, a field or symmetry not read, a
 * symmetric one not square, sizes that are not numbers or are 0, fewer
 * or more values than the sizes say, a value that is not a finite
 * number, a NumPy type or byte order not read, three dimensions, as
 * many bytes of values as the shape says and no other count. Each file
 * written here, in the current directory, and removed. */

#define _POSIX_C_SOURCE 200809L

#include <fcntl.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "bmb_input.h"

static int failures;

static void check(int ok, const char *what)
{
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) {
        failures++;
    }
}

static const char *sha(const char *data, size_t n, size_t repeat)
{
    static char hex[65];
    bmb_sha256_t s;
    size_t i;

    bmb_sha256_init(&s);
    for (i = 0; i < repeat; i++) {
        bmb_sha256_update(&s, data, n);
    }
    bmb_sha256_hex(&s, hex);
    return hex;
}

static void write_file(const char *path, const void *data, size_t n)
{
    /* Only its owner writes it, whatever the umask (CodeQL's
     * cpp/world-writable-file-creation, as test_bmb_machine.c). */
    const int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    FILE *out = fd < 0 ? NULL : fdopen(fd, "wb");

    if (fd >= 0 && out == NULL) {
        close(fd);
    }
    if (out == NULL || fwrite(data, 1, n, out) != n || fclose(out) != 0) {
        printf("FAIL cannot write %s\n", path);
        exit(1);
    }
}

static void write_text(const char *path, const char *text)
{
    write_file(path, text, strlen(text));
}

/* path's values as doubles, or NULL, the message in msg. */
static double *load(const char *path, bmb_input_file_t *f, char *msg, size_t size)
{
    double *v;

    if (bmb_input_probe(path, f, msg, size) != 0) {
        return NULL;
    }
    v = malloc(bmb_input_doubles(f) * sizeof(*v));
    if (v == NULL || bmb_input_read(f, v, msg, size) != 0) {
        free(v);
        return NULL;
    }
    return v;
}

static int same(const double *got, const double *want, size_t n)
{
    size_t i;

    for (i = 0; i < n; i++) {
        if (fabs(got[i] - want[i]) > 0.0) {
            return 0;
        }
    }
    return 1;
}

/* A refusal whose message holds want. */
static void refused(const char *path, const char *want, const char *what)
{
    bmb_input_file_t f;
    char msg[512] = "";
    double *v = load(path, &f, msg, sizeof(msg));

    check(v == NULL && strstr(msg, want) != NULL, what);
    if (v != NULL || strstr(msg, want) == NULL) {
        printf("     message: %s\n", msg);
    }
    free(v);
}

static void test_sha256(void)
{
    check(strcmp(sha("", 0, 1), "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855") == 0,
          "SHA-256 of nothing");
    check(strcmp(sha("abc", 3, 1), "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad") == 0,
          "SHA-256 of abc");
    check(strcmp(sha("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq", 56, 1),
                 "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1") == 0,
          "SHA-256 of 56 bytes, the padding in a block of its own");
    check(strcmp(sha("a", 1, 1000000), "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0") == 0,
          "SHA-256 of a million a, a byte at a time");
}

static void test_mtx(void)
{
    bmb_input_file_t f;
    char msg[512];
    double *v;

    write_text("in-general.mtx", "%%MatrixMarket matrix array real general\n% a comment\n\n2 3\n"
                                 "1\n4\n2\n5\n3\n6e0\n");
    v = load("in-general.mtx", &f, msg, sizeof(msg));
    {
        const double want[6] = {1, 2, 3, 4, 5, 6};

        check(v != NULL && f.rows == 2 && f.cols == 3 && !f.complex && same(v, want, 6),
              ".mtx general: 2 x 3, read column by column, given row by row");
        check(v != NULL && strlen(f.sha256) == 64, ".mtx: its SHA-256");
    }
    free(v);

    write_text("in-int.mtx", "%%MatrixMarket MATRIX Array Integer General\n3 1\n7 -8 9\n");
    v = load("in-int.mtx", &f, msg, sizeof(msg));
    {
        const double want[3] = {7, -8, 9};

        check(v != NULL && f.rows == 3 && f.cols == 1 && same(v, want, 3),
              ".mtx integer, a column, the header in any case");
    }
    free(v);

    write_text("in-sym.mtx", "%%MatrixMarket matrix array real symmetric\n3 3\n1 2 3 4 5 6\n");
    v = load("in-sym.mtx", &f, msg, sizeof(msg));
    {
        const double want[9] = {1, 2, 3, 2, 4, 5, 3, 5, 6};

        check(v != NULL && same(v, want, 9), ".mtx symmetric: the lower triangle, mirrored");
    }
    free(v);

    write_text("in-skew.mtx", "%%MatrixMarket matrix array real skew-symmetric\n3 3\n1 2 3\n");
    v = load("in-skew.mtx", &f, msg, sizeof(msg));
    {
        const double want[9] = {0, -1, -2, 1, 0, -3, 2, 3, 0};

        check(v != NULL && same(v, want, 9), ".mtx skew-symmetric: below the diagonal, mirrored negated");
    }
    free(v);

    write_text("in-herm.mtx", "%%MatrixMarket matrix array complex hermitian\n2 2\n1 0\n2 3\n4 0\n");
    v = load("in-herm.mtx", &f, msg, sizeof(msg));
    {
        const double want[8] = {1, 0, 2, -3, 2, 3, 4, 0};

        check(v != NULL && f.complex && same(v, want, 8), ".mtx hermitian: the upper triangle conjugated");
    }
    free(v);

    write_text("in-cplx.mtx", "%%MatrixMarket matrix array complex general\n1 2\n1 -1\n2 0.5\n");
    v = load("in-cplx.mtx", &f, msg, sizeof(msg));
    {
        const double want[4] = {1, -1, 2, 0.5};

        check(v != NULL && f.complex && f.rows == 1 && f.cols == 2 && same(v, want, 4),
              ".mtx complex general: pairs");
    }
    free(v);
}

/* What a Matrix Market file is refused for, each with the message that
 * says why; and line ends of Windows, read. */
static void test_mtx_refused(void)
{
    bmb_input_file_t f;
    char msg[512];
    double *v;

    write_text("in.txt", "1\n");
    refused("in.txt", "neither .mtx (Matrix Market) nor .npy (NumPy)", "another extension refused");
    refused("in-none.mtx", "cannot be opened", "a file that does not exist refused");
    write_text("in-coord.mtx", "%%MatrixMarket matrix coordinate real general\n2 2 1\n1 1 1\n");
    refused("in-coord.mtx", "sparse matrix", "a coordinate (sparse) file refused, saying why");
    write_text("in-head.mtx", "%MatrixMarket matrix array real general\n1 1\n1\n");
    refused("in-head.mtx", "is not a Matrix Market file", "a first line that is not the banner refused");
    write_text("in-pat.mtx", "%%MatrixMarket matrix array pattern general\n1 1\n1\n");
    refused("in-pat.mtx", "field pattern", "the pattern field refused");
    write_text("in-hreal.mtx", "%%MatrixMarket matrix array real hermitian\n1 1\n1\n");
    refused("in-hreal.mtx", "symmetry hermitian", "a real Hermitian file refused");
    write_text("in-nsq.mtx", "%%MatrixMarket matrix array real symmetric\n2 3\n1 2 3 4 5\n");
    refused("in-nsq.mtx", "symmetric, but 2 x 3", "a symmetric file not square refused");
    write_text("in-zero.mtx", "%%MatrixMarket matrix array real general\n0 3\n");
    refused("in-zero.mtx", "two numbers from 1 to", "a size of 0 refused");
    write_text("in-sizes.mtx", "%%MatrixMarket matrix array real general\n2 x\n1 2\n");
    refused("in-sizes.mtx", "two numbers from 1 to", "a size that is not a number refused");
    write_text("in-big.mtx", "%%MatrixMarket matrix array real general\n2147483648 1\n");
    refused("in-big.mtx", "two numbers from 1 to", "a size past what an int holds refused");
    write_text("in-nosize.mtx", "%%MatrixMarket matrix array real general\n% only comments\n");
    refused("in-nosize.mtx", "no line giving the sizes", "no sizes refused");
    write_text("in-short.mtx", "%%MatrixMarket matrix array real general\n2 2\n1 2 3\n");
    refused("in-short.mtx", "fewer values than its sizes say", "fewer values refused");
    write_text("in-long.mtx", "%%MatrixMarket matrix array real general\n1 2\n1 2 3\n");
    refused("in-long.mtx", "more values than its sizes say", "more values refused");
    write_text("in-nan.mtx", "%%MatrixMarket matrix array real general\n1 2\n1 nan\n");
    refused("in-nan.mtx", "not a finite number: nan", "NaN refused");
    write_text("in-word.mtx", "%%MatrixMarket matrix array real general\n1 1\n1.5x\n");
    refused("in-word.mtx", "not a finite number: 1.5x", "a value with something after it refused");
    write_text("in-fmt.mtx", "%%MatrixMarket matrix dense real general\n1 1\n1\n");
    refused("in-fmt.mtx", "format dense, where array is read", "a format other than array refused");
    {
        /* A first line longer than the 1023 bytes a line is read in. */
        static char text[2048];

        memset(text, ' ', sizeof(text) - 1);
        memcpy(text, "%%MatrixMarket matrix array real general", 40);
        text[sizeof(text) - 2] = '\n';
        write_text("in-wide.mtx", text);
        refused("in-wide.mtx", "is not a Matrix Market file", "a line longer than 1023 bytes refused");
        /* The header, then a value of 200 digits. */
        strcpy(text, "%%MatrixMarket matrix array real general\n1 1\n");
        memset(text + strlen(text), '1', 200);
        text[sizeof("%%MatrixMarket matrix array real general\n1 1\n") - 1 + 200] = '\0';
        write_text("in-num.mtx", text);
        refused("in-num.mtx", "not a finite number: (too long)", "a value longer than 127 characters refused");
    }
    write_text("in-crlf.mtx", "%%MatrixMarket matrix array real general\r\n% Windows\r\n1 2\r\n3\r\n4\r\n");
    {
        const double want[2] = {3, 4};

        msg[0] = '\0';
        v = load("in-crlf.mtx", &f, msg, sizeof(msg));
        check(v != NULL && f.rows == 1 && f.cols == 2 && same(v, want, 2), ".mtx with CRLF line ends: read");
        free(v);
    }
}

/* Each part of each condition of the header's reading taken both ways
 * (#355): what is read, what is refused. */
static void test_mtx_header(void)
{
    bmb_input_file_t f;
    char msg[512];
    double *v;

    write_text("in-tab.mtx", "%%MatrixMarket matrix array real general\n1\t2\n3 4");
    {
        const double want[2] = {3, 4};

        msg[0] = '\0';
        v = load("in-tab.mtx", &f, msg, sizeof(msg));
        check(v != NULL && f.rows == 1 && f.cols == 2 && same(v, want, 2),
              ".mtx: sizes split by a tab, the last value with no line end after it");
        free(v);
    }
    write_text("in-eof.mtx", "%%MatrixMarket matrix array real general\n1 1");
    refused("in-eof.mtx", "fewer values than its sizes say", "sizes on a last line with no end, and no value, refused");
    {
        static const char nul[] = "\0%%MatrixMarket matrix array real general\n1 1\n1\n";

        write_file("in-nul.mtx", nul, sizeof(nul) - 1);
    }
    refused("in-nul.mtx", "is not a Matrix Market file", "a first line that starts with a NUL byte refused");
    write_text("in-four.mtx", "%%MatrixMarket matrix array real\n1 1\n1\n");
    refused("in-four.mtx", "is not a Matrix Market file", "a banner of four words refused");
    write_text("in-vector.mtx", "%%MatrixMarket vector array real general\n1 1\n1\n");
    refused("in-vector.mtx", "is not a Matrix Market file", "an object other than matrix refused");
    write_text("in-longer.mtx", "%%MatrixMarket matrixx array real general\n1 1\n1\n");
    refused("in-longer.mtx", "is not a Matrix Market file", "a word longer than the one expected refused");
    write_text("in-symm.mtx", "%%MatrixMarket matrix array real triangular\n1 1\n1\n");
    refused("in-symm.mtx", "symmetry triangular", "a symmetry not read refused");
    write_text("in-comma.mtx", "%%MatrixMarket matrix array real general\n1,1\n1\n");
    refused("in-comma.mtx", "two numbers from 1 to", "sizes split by a comma refused");
    write_text("in-cols.mtx", "%%MatrixMarket matrix array real general\n1 x\n1\n");
    refused("in-cols.mtx", "two numbers from 1 to", "columns that are not a number refused");
    write_text("in-third.mtx", "%%MatrixMarket matrix array real general\n1 1 1\n1\n");
    refused("in-third.mtx", "two numbers from 1 to", "a third size refused");
    write_text("in-letter.mtx", "%%MatrixMarket matrix array real general\n1 1\nx\n");
    refused("in-letter.mtx", "not a finite number: x", "a value that is no number at all refused");
    write_text("x", "1\n");
    refused("x", "neither .mtx (Matrix Market) nor .npy (NumPy)", "a name shorter than its extension refused");
}


/* A NumPy file: version 1 (or 2), the header dict padded, then n bytes. */
static void write_npy(const char *path, int version, const char *dict, const void *data, size_t n)
{
    unsigned char buf[1024];
    const size_t lead = version == 1 ? 10 : 12, dlen = strlen(dict);
    size_t hlen = dlen + 1, total;

    while ((lead + hlen) % 64 != 0) {
        hlen++;
    }
    memcpy(buf, "\x93NUMPY", 6);
    buf[6] = (unsigned char) version;
    buf[7] = 0;
    buf[8] = (unsigned char) (hlen & 0xff);
    buf[9] = (unsigned char) (hlen >> 8);
    if (version != 1) {
        buf[10] = buf[11] = 0;
    }
    memcpy(buf + lead, dict, dlen);
    memset(buf + lead + dlen, ' ', hlen - dlen - 1);
    buf[lead + hlen - 1] = '\n';
    total = lead + hlen;
    memcpy(buf + total, data, n);
    write_file(path, buf, total + n);
}

/* The little-endian bytes of doubles and floats, whatever this machine's. */
static void le64(unsigned char *out, const double *v, size_t n)
{
    size_t i;
    int b;

    for (i = 0; i < n; i++) {
        unsigned long long u;

        memcpy(&u, &v[i], sizeof(u));
        for (b = 0; b < 8; b++) {
            out[8 * i + (size_t) b] = (unsigned char) (u >> (8 * b));
        }
    }
}

static void le32(unsigned char *out, const float *v, size_t n)
{
    size_t i;
    int b;

    for (i = 0; i < n; i++) {
        unsigned long u32;
        unsigned int u;

        memcpy(&u, &v[i], sizeof(u));
        u32 = u;
        for (b = 0; b < 4; b++) {
            out[4 * i + (size_t) b] = (unsigned char) (u32 >> (8 * b));
        }
    }
}

static void test_npy(void)
{
    bmb_input_file_t f;
    char msg[512];
    unsigned char bytes[256];
    double *v;

    {
        const double data[6] = {1, 2, 3, 4, 5, 6};

        le64(bytes, data, 6);
        write_npy("in-c.npy", 1, "{'descr': '<f8', 'fortran_order': False, 'shape': (2, 3), }", bytes, 48);
        v = load("in-c.npy", &f, msg, sizeof(msg));
        check(v != NULL && f.npy && f.bytes == 8 && f.rows == 2 && f.cols == 3 && same(v, data, 6),
              ".npy float64, C order, 2 x 3");
        free(v);
        write_npy("in-f.npy", 2, "{'descr': '<f8', 'fortran_order': True, 'shape': (2, 3), }", bytes, 48);
        v = load("in-f.npy", &f, msg, sizeof(msg));
        {
            const double want[6] = {1, 3, 5, 2, 4, 6};

            check(v != NULL && f.fortran && same(v, want, 6), ".npy version 2, Fortran order: column by column");
        }
        free(v);
        write_npy("in-short.npy", 1, "{'descr': '<f8', 'fortran_order': False, 'shape': (2, 3), }", bytes, 40);
        refused("in-short.npy", "holds 40 bytes of values, where its shape says 48", "a .npy cut short refused");
        write_npy("in-3d.npy", 1, "{'descr': '<f8', 'fortran_order': False, 'shape': (1, 2, 3), }", bytes, 48);
        refused("in-3d.npy", "a shape of one or two sizes", "three dimensions refused");
        write_npy("in-be.npy", 1, "{'descr': '>f8', 'fortran_order': False, 'shape': (2, 3), }", bytes, 48);
        refused("in-be.npy", "little-endian", "big-endian refused");
        write_npy("in-i8.npy", 1, "{'descr': '<i8', 'fortran_order': False, 'shape': (2, 3), }", bytes, 48);
        refused("in-i8.npy", "not float32, float64", "integers refused");
        write_npy("in-0.npy", 1, "{'descr': '<f8', 'fortran_order': False, 'shape': (0, 3), }", bytes, 0);
        refused("in-0.npy", "a shape of one or two sizes", "a size of 0 refused");
    }
    {
        const float data[3] = {0.5f, -1.0f, 2.0f};

        le32(bytes, data, 3);
        write_npy("in-vec.npy", 1, "{'descr': '<f4', 'fortran_order': False, 'shape': (3,), }", bytes, 12);
        v = load("in-vec.npy", &f, msg, sizeof(msg));
        {
            const double want[3] = {0.5, -1.0, 2.0};

            check(v != NULL && f.vector && f.bytes == 4 && f.rows == 3 && f.cols == 1 && same(v, want, 3),
                  ".npy float32, a vector of one dimension: 3 x 1");
        }
        free(v);
    }
    {
        const double data[4] = {1, -1, 2, 0.25};

        le64(bytes, data, 4);
        write_npy("in-z.npy", 1, "{'descr': '<c16', 'fortran_order': False, 'shape': (1, 2), }", bytes, 32);
        v = load("in-z.npy", &f, msg, sizeof(msg));
        check(v != NULL && f.complex && f.bytes == 8 && same(v, data, 4), ".npy complex128: pairs");
        free(v);
    }
    {
        const double nan[1] = {NAN};

        le64(bytes, nan, 1);
        write_npy("in-nan.npy", 1, "{'descr': '<f8', 'fortran_order': False, 'shape': (1,), }", bytes, 8);
        refused("in-nan.npy", "element (0, 0) is not a finite number", "a NaN in a .npy refused");
    }
    {
        const float data[4] = {1.0f, -1.0f, 0.5f, 2.0f};
        const double want[4] = {1, -1, 0.5, 2};

        le32(bytes, data, 4);
        write_npy("in-c8.npy", 1, "{'descr': '<c8', 'fortran_order': False, 'shape': (2,), }", bytes, 16);
        v = load("in-c8.npy", &f, msg, sizeof(msg));
        check(v != NULL && f.complex && f.bytes == 4 && f.rows == 2 && same(v, want, 4), ".npy complex64: pairs");
        free(v);
    }
    write_npy("in-nofo.npy", 1, "{'descr': '<f8', 'shape': (1,), }", bytes, 8);
    refused("in-nofo.npy", "has no fortran_order", "a header without fortran_order refused");
    write_npy("in-colon.npy", 1, "{'descr': '<f8', 'fortran_order': False, 'shape' (1,), }", bytes, 8);
    refused("in-colon.npy", "has no shape", "a key without its colon refused");
    write_npy("in-huge.npy", 1, "{'descr': '<f8', 'fortran_order': False, 'shape': (2147483647, 2147483647), }",
              bytes, 8);
    refused("in-huge.npy", "a shape too large for this machine's sizes", "a shape past size_t's bytes refused");
    {
        /* Version 2 cut inside its 4 bytes of length; version 4; a header
         * of 5000 bytes, past the 4095 read. */
        static const unsigned char v2[9] = {0x93, 'N', 'U', 'M', 'P', 'Y', 2, 0, 0};
        static const unsigned char v4[12] = {0x93, 'N', 'U', 'M', 'P', 'Y', 4, 0, 16, 0, 0, 0};
        static const unsigned char wide[12] = {0x93, 'N', 'U', 'M', 'P', 'Y', 2, 0, 0x88, 0x13, 0, 0};

        write_file("in-v2.npy", v2, sizeof(v2));
        refused("in-v2.npy", "is not a NumPy file", "a version 2 lead of 9 bytes refused");
        write_file("in-v2.npy", wide, 10);
        refused("in-v2.npy", "its NumPy header is cut short", "a version 2 lead cut inside its length refused");
        write_file("in-v4.npy", v4, sizeof(v4));
        refused("in-v4.npy", "NumPy format version 4, where 1, 2 and 3 are read", "version 4 refused");
        write_file("in-wide.npy", wide, sizeof(wide));
        refused("in-wide.npy", "longer than 4095 bytes", "a header of 5000 bytes refused");
    }
    {
        const double one[1] = {7};
        const double data[2] = {1, 2};

        le64(bytes, one, 1);
        write_npy("in-v3.npy", 3, "{'descr': '<f8', 'fortran_order': False, 'shape': (1,), }", bytes, 8);
        v = load("in-v3.npy", &f, msg, sizeof(msg));
        check(v != NULL && f.rows == 1 && same(v, one, 1), ".npy version 3: read as version 2");
        free(v);
        write_npy("in-paren.npy", 1, "{'descr': '<f8', 'fortran_order': False, 'shape': (1), }", bytes, 8);
        v = load("in-paren.npy", &f, msg, sizeof(msg));
        check(v != NULL && f.rows == 1 && f.vector, ".npy shape (1), no comma: a vector");
        free(v);
        le64(bytes, data, 2);
        write_npy("in-two.npy", 1, "{'descr': '<f8', 'fortran_order': False, 'shape': (1, 2,), }", bytes, 16);
        v = load("in-two.npy", &f, msg, sizeof(msg));
        check(v != NULL && f.rows == 1 && f.cols == 2 && same(v, data, 2), ".npy shape (1, 2,): a trailing comma");
        free(v);
    }
    write_npy("in-nodescr.npy", 1, "{'fortran_order': False, 'shape': (1,), }", bytes, 8);
    refused("in-nodescr.npy", "not float32, float64", "a header without descr refused");
    write_npy("in-fo.npy", 1, "{'descr': '<f8', 'fortran_order': 0, 'shape': (1,), }", bytes, 8);
    refused("in-fo.npy", "has no fortran_order", "a fortran_order neither True nor False refused");
    write_npy("in-noshape.npy", 1, "{'descr': '<f8', 'fortran_order': False, }", bytes, 8);
    refused("in-noshape.npy", "has no shape", "a header without shape refused");
    write_npy("in-int.npy", 1, "{'descr': '<f8', 'fortran_order': False, 'shape': 1, }", bytes, 8);
    refused("in-int.npy", "has no shape", "a shape that is not a tuple refused");
    write_npy("in-xcol.npy", 1, "{'descr': '<f8', 'fortran_order': False, 'shape': (1, x), }", bytes, 8);
    refused("in-xcol.npy", "a shape of one or two sizes", "a second size that is not a number refused");
    write_npy("in-open.npy", 1, "{'descr': '<f8', 'fortran_order': False, 'shape': (1, 1 }", bytes, 8);
    refused("in-open.npy", "a shape of one or two sizes", "a shape never closed refused");
    {
        /* A version 1 header said to be 100 bytes, in a file of 20. */
        static const unsigned char cut[20] = {0x93, 'N', 'U', 'M', 'P', 'Y', 1, 0, 100, 0, '{'};

        write_file("in-hcut.npy", cut, sizeof(cut));
        refused("in-hcut.npy", "its NumPy header is cut short", "a header shorter than its length says refused");
    }
    write_text("in-junk.npy", "not numpy at all");
    refused("in-junk.npy", "is not a NumPy file", "a file that does not start as a .npy refused");
}

/* A file changed between the probe, which reads its sizes, and the read
 * of its values: removed, or cut short. */
static void test_changed(void)
{
    bmb_input_file_t f;
    char msg[512] = "";
    double v[6];
    unsigned char bytes[64];
    const double data[6] = {1, 2, 3, 4, 5, 6};

    le64(bytes, data, 6);
    write_npy("in-gone.npy", 1, "{'descr': '<f8', 'fortran_order': False, 'shape': (2, 3), }", bytes, 48);
    check(bmb_input_probe("in-gone.npy", &f, msg, sizeof(msg)) == 0, "in-gone.npy probed");
    remove("in-gone.npy");
    check(bmb_input_read(&f, v, msg, sizeof(msg)) != 0 && strstr(msg, "cannot be opened") != NULL,
          "a file removed after its probe: cannot be opened");
    write_npy("in-cut.npy", 1, "{'descr': '<f8', 'fortran_order': False, 'shape': (2, 3), }", bytes, 48);
    check(bmb_input_probe("in-cut.npy", &f, msg, sizeof(msg)) == 0, "in-cut.npy probed");
    write_npy("in-cut.npy", 1, "{'descr': '<f8', 'fortran_order': False, 'shape': (2, 3), }", bytes, 40);
    check(bmb_input_read(&f, v, msg, sizeof(msg)) != 0 && strstr(msg, "cut short") != NULL,
          "a .npy cut short after its probe: cut short");
}

int main(void)
{
    static const char *const files[] = {
        "in-general.mtx", "in-int.mtx", "in-sym.mtx", "in-skew.mtx", "in-herm.mtx", "in-cplx.mtx", "in.txt",
        "in-coord.mtx", "in-head.mtx", "in-pat.mtx", "in-hreal.mtx", "in-nsq.mtx", "in-zero.mtx",
        "in-sizes.mtx", "in-big.mtx", "in-nosize.mtx", "in-short.mtx", "in-long.mtx", "in-nan.mtx",
        "in-word.mtx", "in-c.npy", "in-f.npy", "in-short.npy", "in-3d.npy", "in-be.npy", "in-i8.npy",
        "in-0.npy", "in-vec.npy", "in-z.npy", "in-nan.npy", "in-junk.npy", "in-fmt.mtx", "in-wide.mtx",
        "in-num.mtx", "in-crlf.mtx", "x", "in-c8.npy", "in-nofo.npy", "in-colon.npy", "in-huge.npy", "in-v2.npy",
        "in-v4.npy", "in-wide.npy", "in-gone.npy", "in-cut.npy", "in-tab.mtx", "in-eof.mtx", "in-nul.mtx",
        "in-four.mtx", "in-vector.mtx", "in-longer.mtx", "in-symm.mtx", "in-comma.mtx", "in-cols.mtx",
        "in-third.mtx", "in-letter.mtx", "in-v3.npy", "in-paren.npy", "in-two.npy", "in-nodescr.npy", "in-fo.npy",
        "in-noshape.npy", "in-int.npy", "in-xcol.npy", "in-open.npy", "in-hcut.npy"
    };
    size_t i;

    test_sha256();
    test_mtx();
    test_mtx_refused();
    test_mtx_header();
    test_npy();
    test_changed();
    for (i = 0; i < sizeof(files) / sizeof(files[0]); i++) {
        remove(files[i]);
    }
    if (failures != 0) {
        printf("%d check(s) failed\n", failures);
        return 1;
    }
    printf("all checks passed\n");
    return 0;
}
