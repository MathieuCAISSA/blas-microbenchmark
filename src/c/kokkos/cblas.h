#ifndef BMB_KOKKOS_CBLAS_H
#define BMB_KOKKOS_CBLAS_H

/* The CBLAS interface of the Kokkos Kernels backend (#367): the same
 * declarations as the Netlib backend's, the routines this project
 * benchmarks, which bmb_kokkos_cblas.cpp defines over KokkosBlas where it
 * has them and bmb_kokkos_missing.c stubs where it does not. Its
 * directory is on the include path only under
 * --with-blas-backend=kokkos-kernels. */

/* C linkage for the C++ layer that defines them. */
#ifdef __cplusplus
extern "C" {
#endif
#include "../netlib/cblas.h"
#ifdef __cplusplus
}
#endif

#endif
