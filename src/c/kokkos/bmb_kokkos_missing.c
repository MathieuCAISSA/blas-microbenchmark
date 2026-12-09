/* The cblas_* symbols of the routines KokkosBlas lacks, or this layer
 * does not give: KokkosBlas has no routine computing what BLAS's does
 * (#368, #369). Every benchmark links against the whole CBLAS
 * interface it was compiled for, so each symbol must exist; but its
 * benchmark exits 77 before any call (BMB_BACKEND_MISSING, configure.ac),
 * so these never run. They are defined without their parameters, which
 * only the linker's name lookup sees, and abort if one ever runs.
 * cblas.h is left out on purpose: its prototypes would not match. */
#include <stdio.h>
#include <stdlib.h>

/* GCOVR_EXCL_START: never runs, by design: each routine's benchmark exits 77 before any call (bmb_build_missing) */
static void bmb_kokkos_missing(const char *name)
{
    fprintf(stderr, "%s: not in this build's Kokkos Kernels layer, and called all the same.\n", name);
    abort();
}

#define BMB_MISSING(name)                                                                                      \
    void name(void);                                                                                           \
    void name(void)                                                                                            \
    {                                                                                                          \
        bmb_kokkos_missing(#name);                                                                             \
    }

BMB_MISSING(cblas_ccopy)
BMB_MISSING(cblas_cdotu_sub)
BMB_MISSING(cblas_chemm)
BMB_MISSING(cblas_chemv)
BMB_MISSING(cblas_cher2k)
BMB_MISSING(cblas_cherk)
BMB_MISSING(cblas_csymm)
BMB_MISSING(cblas_csyr2k)
BMB_MISSING(cblas_csyrk)
BMB_MISSING(cblas_ctrmv)
BMB_MISSING(cblas_ctrsv)
BMB_MISSING(cblas_dcopy)
BMB_MISSING(cblas_dgbmv)
BMB_MISSING(cblas_dspmv)
BMB_MISSING(cblas_dsymm)
BMB_MISSING(cblas_dsymv)
BMB_MISSING(cblas_dsyr2k)
BMB_MISSING(cblas_dsyrk)
BMB_MISSING(cblas_dtbsv)
BMB_MISSING(cblas_dtpsv)
BMB_MISSING(cblas_dtrmv)
BMB_MISSING(cblas_dtrsv)
BMB_MISSING(cblas_icamax)
BMB_MISSING(cblas_izamax)
BMB_MISSING(cblas_scopy)
BMB_MISSING(cblas_sgbmv)
BMB_MISSING(cblas_sspmv)
BMB_MISSING(cblas_ssymm)
BMB_MISSING(cblas_ssymv)
BMB_MISSING(cblas_ssyr2k)
BMB_MISSING(cblas_ssyrk)
BMB_MISSING(cblas_stbsv)
BMB_MISSING(cblas_stpsv)
BMB_MISSING(cblas_strmv)
BMB_MISSING(cblas_strsv)
BMB_MISSING(cblas_zcopy)
BMB_MISSING(cblas_zdotu_sub)
BMB_MISSING(cblas_zhemm)
BMB_MISSING(cblas_zhemv)
BMB_MISSING(cblas_zher2k)
BMB_MISSING(cblas_zherk)
BMB_MISSING(cblas_zsymm)
BMB_MISSING(cblas_zsyr2k)
BMB_MISSING(cblas_zsyrk)
BMB_MISSING(cblas_ztrmv)
BMB_MISSING(cblas_ztrsv)
/* GCOVR_EXCL_STOP */
