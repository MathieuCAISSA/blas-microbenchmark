#ifndef BMB_KOKKOS_H
#define BMB_KOKKOS_H

/* The Kokkos Kernels backend's side of the harness (#367): what the C
 * code asks of the C++ layer (bmb_kokkos_cblas.cpp), which runs the
 * cblas_* calls through KokkosBlas. */

#ifdef __cplusplus
extern "C" {
#endif

/* Before the first point, whether this build can run most threads at
 * once: 0, or -1 with a message for a Kokkos without OpenMP, whose calls
 * run on one thread. */
int bmb_kokkos_check_threads(unsigned int most);

/* Before anything is printed, whether BMB_KOKKOS_NATIVE asks for what
 * this build can do (#380, #415): 0, or -1 with a message. */
int bmb_kokkos_check_native(void);

/* The threads the next calls take. Kokkos is started on the first call,
 * outside the timing, and finalized at exit. */
void bmb_kokkos_set_threads(unsigned int count);

/* The threads the instance calls run on has: what -t asked for. */
int bmb_kokkos_concurrency(void);

/* "Kokkos Kernels 5.3.1, Kokkos 5.3.1, OpenMP, no TPL", or with a TPL
 * "..., TPL BLAS (OpenBLAS 0.3.34)". */
const char *bmb_kokkos_version(void);

/* The execution space the calls run on: "OpenMP" or "Serial". */
const char *bmb_kokkos_space(void);

/* The paths a KokkosBlas call takes (#370), as bits: Kokkos Kernels' own
 * kernel, or the library its TPL hands the call to. */
#define BMB_KOKKOS_NATIVE 1u
#define BMB_KOKKOS_TPL 2u

/* With on, watches the KokkosBlas calls made from now on; with 0, stops
 * and returns the paths they took, 0 when none was made. */
unsigned int bmb_kokkos_watch(int on);

/* The library behind the TPL, "OpenBLAS 0.3.34", as it names itself, or
 * its file where it does not ("libblas.so.3"); NULL in a build without a
 * TPL. */
const char *bmb_kokkos_tpl(void);

#ifdef __cplusplus
}
#endif

#endif
