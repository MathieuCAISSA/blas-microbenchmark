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

/* axpby, an extension of the BLAS (#171) KokkosBlas has (#368), with
 * OpenBLAS's and MKL's arguments. */
void cblas_saxpby(const int N, const float alpha, const float *X, const int incX, const float beta, float *Y,
                  const int incY);
void cblas_daxpby(const int N, const double alpha, const double *X, const int incX, const double beta,
                  double *Y, const int incY);
void cblas_caxpby(const int N, const void *alpha, const void *X, const int incX, const void *beta, void *Y,
                  const int incY);
void cblas_zaxpby(const int N, const void *alpha, const void *X, const int incX, const void *beta, void *Y,
                  const int incY);
#ifdef __cplusplus
}
#endif

#endif
