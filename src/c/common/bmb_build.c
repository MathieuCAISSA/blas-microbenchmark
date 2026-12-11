#include <config.h>

#include <ctype.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include "bmb_build.h"

#if defined(BMB_BACKEND_KOKKOS_KERNELS)
#include "../kokkos/bmb_kokkos.h"
#endif

#if defined(HAVE_FLEXIBLAS_API)
/* FlexiBLAS loads the BLAS library at run time, so the backend and its
 * version are read from it, once, not fixed by configure: one build then
 * gives a "flexiblas/openblas-openmp" and a "flexiblas/blis-openmp"
 * series, which the report keeps apart. Declared here rather than by
 * including flexiblas_api.h, whose location varies. */
extern int flexiblas_current_backend(char *name, size_t len);
extern void flexiblas_get_version(int *major, int *minor, int *patch);

static char bmb_flexiblas_loaded[64];

/* The library FlexiBLAS loaded, as it names it ("OPENBLAS-OPENMP"). */
static const char *bmb_flexiblas_current(void)
{
    if (bmb_flexiblas_loaded[0] == '\0'
        && flexiblas_current_backend(bmb_flexiblas_loaded, sizeof(bmb_flexiblas_loaded)) < 0) {
        bmb_flexiblas_loaded[0] = '\0';
    }
    return bmb_flexiblas_loaded[0] != '\0' ? bmb_flexiblas_loaded : "unknown";
}
#endif

const char *bmb_build_version(void)
{
    return PACKAGE_VERSION;
}

/* icx is a clang that names itself in __VERSION__ only; clang's own
 * __VERSION__ started with "4.2.1 Compatible" up to clang 13, and gcc's
 * holds the version alone. */
const char *bmb_build_compiler(void)
{
#if defined(__INTEL_LLVM_COMPILER)
    return __VERSION__;
#elif defined(__clang__)
    return "clang " __clang_version__;
#elif defined(__GNUC__)
    return "gcc " __VERSION__;
#elif defined(__VERSION__)
    return __VERSION__;
#else
    return "unknown";
#endif
}

const char *bmb_build_cflags(void)
{
    return BMB_CFLAGS;
}

void bmb_build_backend_name(const char *library, char *buf, size_t size)
{
    static const char prefix[] = "flexiblas/";
    size_t i, n = 0;

    if (size < sizeof(prefix)) {
        if (size > 0) {
            buf[0] = '\0';
        }
        return;
    }
    memcpy(buf, prefix, sizeof(prefix) - 1);
    n = sizeof(prefix) - 1;
    for (i = 0; library[i] != '\0' && n + 1 < size; i++) {
        const char c = (char) tolower((unsigned char) library[i]);

        buf[n++] = (isalnum((unsigned char) c) || strchr("._+-", c) != NULL) ? c : '-';
    }
    if (i == 0 && n + 7 < size) {
        memcpy(buf + n, "unknown", 7);
        n += 7;
    }
    buf[n] = '\0';
}

const char *bmb_build_backend(void)
{
#if defined(HAVE_FLEXIBLAS_API)
    static char name[96];

    if (name[0] == '\0') {
        bmb_build_backend_name(bmb_flexiblas_current(), name, sizeof(name));
    }
    return name;
#elif defined(BMB_BLAS_BACKEND)
    return BMB_BLAS_BACKEND;
#else
    return "unknown";
#endif
}

#if defined(BMB_BACKEND_KOKKOS_KERNELS)
const char *bmb_build_blas_version(void)
{
    return bmb_kokkos_version();
}
#elif defined(HAVE_FLEXIBLAS_API)
const char *bmb_build_blas_version(void)
{
    static char version[128];

    if (version[0] == '\0') {
        int major = 0, minor = 0, patch = 0;

        flexiblas_get_version(&major, &minor, &patch);
        snprintf(version, sizeof(version), "FlexiBLAS %d.%d.%d, %s", major, minor, patch,
                 bmb_flexiblas_current());
    }
    return version;
}
#elif defined(HAVE_MKL_GET_VERSION_STRING)
#include <mkl_service.h>

const char *bmb_build_blas_version(void)
{
    static char version[256];

    if (version[0] == '\0') {
        mkl_get_version_string(version, (int) sizeof(version));
    }
    return version;
}
#elif defined(HAVE_OPENBLAS_GET_CONFIG)
/* Declared here rather than by including a backend header: only OpenBLAS
 * builds resolve this, and cblas.h does not declare it. */
extern char *openblas_get_config(void);

const char *bmb_build_blas_version(void)
{
    return openblas_get_config();
}
#elif defined(HAVE_BLI_INFO_GET_VERSION_STR)
extern const char *bli_info_get_version_str(void);

const char *bmb_build_blas_version(void)
{
    return bli_info_get_version_str();
}
#else
const char *bmb_build_blas_version(void)
{
    return NULL;
}
#endif

const char *bmb_build_batch_crash(const char *blas_version, int strided)
{
#if defined(__x86_64__) || defined(__aarch64__) || defined(__powerpc64__) || defined(__loongarch64)
    static const char prefix[] = "OpenBLAS ";
    const char *word;
    int major = 0, minor = 0, patch = 0, used = 0;
    long version;

    if (blas_version == NULL || strncmp(blas_version, prefix, sizeof(prefix) - 1) != 0
        || sscanf(blas_version + sizeof(prefix) - 1, "%d.%d.%d%n", &major, &minor, &patch, &used) != 3) {
        return NULL;
    }
    /* 0.3.34 is 334: OpenBLAS's minor and patch numbers stay below 100. */
    version = major * 10000L + minor * 100L + patch;
    if (strncmp(blas_version + sizeof(prefix) - 1 + used, ".dev", 4) == 0) {
        version++;
    }
    for (word = strstr(blas_version, "DYNAMIC_ARCH"); word != NULL; word = strstr(word + 1, "DYNAMIC_ARCH")) {
        if (word[-1] == ' ' && (word[12] == ' ' || word[12] == '\0')) {
            break;
        }
    }
    if (word == NULL || version > 334) {
        return NULL;
    }
    if (strided) {
        return version >= 331 ? "OpenBLAS 0.3.31 to 0.3.34 built with DYNAMIC_ARCH (OpenMathLib/OpenBLAS#6086, "
                                "fixed in 0.3.35)"
                              : NULL;
    }
    return version >= 328 ? "OpenBLAS 0.3.28 to 0.3.34 built with DYNAMIC_ARCH (OpenMathLib/OpenBLAS#5980, "
                            "fixed in 0.3.35)"
                          : NULL;
#else
    (void) blas_version;
    (void) strided;
    return NULL;
#endif
}

#if defined(BMB_BACKEND_KOKKOS_KERNELS)
unsigned int bmb_build_watch(int on)
{
    const unsigned int paths = bmb_kokkos_watch(on);

    return ((paths & BMB_KOKKOS_NATIVE) != 0 ? BMB_BUILD_PATH_NATIVE : 0)
           | ((paths & BMB_KOKKOS_TPL) != 0 ? BMB_BUILD_PATH_TPL : 0);
}

const char *bmb_build_path(unsigned int paths)
{
    static char name[128];
    const char *tpl = bmb_kokkos_tpl();

    if (tpl == NULL) { /* GCOVR_EXCL_BR_LINE: a TPL's name, in the kokkos-kernels job's tpl-blas leg, which no coverage job is */
        tpl = "a TPL";
    }
    if (paths == (BMB_BUILD_PATH_NATIVE | BMB_BUILD_PATH_TPL)) { /* GCOVR_EXCL_BR_LINE: a TPL's paths, in the kokkos-kernels job's tpl-blas leg, which no coverage job is */
        snprintf(name, sizeof(name), "native and via %s", tpl); /* GCOVR_EXCL_LINE: a TPL's paths, in the tpl-blas leg, which no coverage job is */
    } else if (paths == BMB_BUILD_PATH_TPL) { /* GCOVR_EXCL_BR_LINE: a TPL's paths, in the tpl-blas leg, which no coverage job is */
        snprintf(name, sizeof(name), "via %s", tpl); /* GCOVR_EXCL_LINE: a TPL's paths, in the tpl-blas leg, which no coverage job is */
    } else {
        snprintf(name, sizeof(name), "native");
    }
    return name;
}

#endif
#if defined(BMB_BACKEND_KOKKOS_KERNELS)
/* The execution space Kokkos runs the calls on (#367). */
const char *bmb_build_kernels(void)
{
    return bmb_kokkos_space();
}
#elif defined(HAVE_OPENBLAS_GET_CORENAME)
extern char *openblas_get_corename(void);

const char *bmb_build_kernels(void)
{
    return openblas_get_corename();
}
#elif defined(HAVE_BLI_ARCH_QUERY_ID)
/* arch_t is an enum, passed as an int. */
extern int bli_arch_query_id(void);
extern const char *bli_arch_string(int id);

const char *bmb_build_kernels(void)
{
    return bli_arch_string(bli_arch_query_id());
}
#elif defined(HAVE_MKL_CBWR_GET_AUTO_BRANCH)
#include <mkl_service.h>

/* The branch MKL's dispatch takes on this CPU, under
 * MKL_ENABLE_INSTRUCTIONS if it is set. AUTO is MKL naming none, as it
 * does on an AMD EPYC. The constants a release does not have are left
 * out, and a branch none of them names is given by its number. */
const char *bmb_build_kernels(void)
{
    static char other[32];
    const int branch = mkl_cbwr_get_auto_branch();

    /* GCOVR_EXCL_START: only the branch the runner's CPU takes, Intel or AMD, which test_bmb_kernels.sh checks */
    switch (branch) {
    case MKL_CBWR_AUTO:
        return "AUTO";
    case MKL_CBWR_COMPATIBLE:
        return "COMPATIBLE";
    case MKL_CBWR_SSE2:
        return "SSE2";
#if defined(MKL_CBWR_SSE4_2)
    case MKL_CBWR_SSE4_2:
        return "SSE4_2";
#endif
#if defined(MKL_CBWR_AVX2)
    case MKL_CBWR_AVX2:
        return "AVX2";
#endif
#if defined(MKL_CBWR_AVX512)
    case MKL_CBWR_AVX512:
        return "AVX512";
#endif
#if defined(MKL_CBWR_AVX512_E1)
    case MKL_CBWR_AVX512_E1:
        return "AVX512_E1";
#endif
#if defined(MKL_CBWR_AVX10)
    case MKL_CBWR_AVX10:
        return "AVX10";
#endif
    default:
        snprintf(other, sizeof(other), "branch %d", branch);
        return other;
    }
    /* GCOVR_EXCL_STOP */
}
#endif

const char *bmb_build_missing(const char *routine)
{
#if defined(BMB_BACKEND_MISSING)
    static char what[96];
    char word[24];

    snprintf(word, sizeof(word), " %s ", routine);
    if (strstr(BMB_BACKEND_MISSING, word) != NULL) {
        /* CBLAS's complex dotu returns through a pointer, as cblas_?dotu_sub. */
        const char *sub = strcmp(routine, "cdotu") == 0 || strcmp(routine, "zdotu") == 0 ? "_sub" : "";

        snprintf(what, sizeof(what), "cblas_%s%s in its CBLAS layer over KokkosBlas", routine, sub);
        return what;
    }
#else
    (void) routine;
#endif
    return NULL;
}

unsigned int bmb_build_int_bits(void)
{
    return BMB_BLAS_INT_BITS;
}
