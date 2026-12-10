/* A Kokkos Tools library for test_bmb_path.sh (#415), loaded through
 * KOKKOS_TOOLS_LIBS: it counts the KokkosBlas regions it is told of, and
 * says the count on standard error when Kokkos finalizes. The benchmark
 * watches the regions of a call outside the timing (#370), and must pass
 * them on to such a library, then give its callbacks back: a profiler
 * that lost them would see none of the timed calls. */

#include <stdint.h>
#include <stdio.h>
#include <string.h>

void kokkosp_init_library(int load_seq, uint64_t interface_version, uint32_t device_count, void *devices);
void kokkosp_finalize_library(void);
void kokkosp_push_profile_region(const char *name);
void kokkosp_pop_profile_region(void);

static unsigned long bmb_tool_regions;

void kokkosp_init_library(int load_seq, uint64_t interface_version, uint32_t device_count, void *devices)
{
    (void) load_seq;
    (void) interface_version;
    (void) device_count;
    (void) devices;
}

void kokkosp_finalize_library(void)
{
    fprintf(stderr, "bmb_kokkos_tool: %lu KokkosBlas regions\n", bmb_tool_regions);
}

void kokkosp_push_profile_region(const char *name)
{
    if (strncmp(name, "KokkosBlas::", 12) == 0) {
        bmb_tool_regions++;
    }
}

void kokkosp_pop_profile_region(void)
{
}
