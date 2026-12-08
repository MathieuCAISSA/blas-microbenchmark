#ifndef BMB_KOKKOS_H
#define BMB_KOKKOS_H

/* The Kokkos Kernels backend's side of the harness (#367): what the C
 * code asks of the C++ layer (bmb_kokkos_cblas.cpp), which runs the
 * cblas_* calls through KokkosBlas. */

#ifdef __cplusplus
extern "C" {
#endif

/* The most threads a point of this run takes, before the first: the
 * size of Kokkos's thread pool. 0, or -1 when this build cannot run that
 * many (a Kokkos with Serial only has one), with a message. */
int bmb_kokkos_reserve_threads(unsigned int most);

/* The threads the next calls take. Kokkos is started on the first call,
 * outside the timing, and finalized at exit. */
void bmb_kokkos_set_threads(unsigned int count);

/* The threads the instance calls run on has: what -t asked for. */
int bmb_kokkos_concurrency(void);

/* "Kokkos Kernels 5.3.1, Kokkos 5.3.1, OpenMP, no TPL". */
const char *bmb_kokkos_version(void);

/* The execution space the calls run on: "OpenMP" or "Serial". */
const char *bmb_kokkos_space(void);

#ifdef __cplusplus
}
#endif

#endif
