AM_CPPFLAGS = -I$(top_builddir) $(BMB_CBLAS_CPPFLAGS)
AM_CFLAGS = $(BMB_WARN_CFLAGS) $(BMB_FP_CFLAGS)
AM_CXXFLAGS = $(BMB_WARN_CFLAGS) $(BMB_FP_CFLAGS) $(BMB_KOKKOS_CXXFLAGS)

noinst_LIBRARIES = libbmbcommon.a

libbmbcommon_a_SOURCES = \
	bmb_build.c bmb_build.h \
	bmb_log.c bmb_log.h \
	bmb_machine.c bmb_machine.h \
	bmb_timer.c bmb_timer.h \
	bmb_options.c bmb_options.h \
	bmb_result.c bmb_result.h \
	bmb_print.c bmb_print.h \
	bmb_threads.c bmb_threads.h \
	bmb_bench.c bmb_bench.h \
	bmb_star.c bmb_star.h \
	bmb_verify.c bmb_verify.h \
	bmb_input.c bmb_input.h \
	bmb_prec.h

# The option layer decides which sizes get measured and rejects the ones
# that cannot be, so its mistakes are silent: a sweep that drops its
# endpoint or a size that truncates to zero still produces a plausible
# table. It gets unit tests of its own, whatever the backend.
check_PROGRAMS = test_bmb_options test_bmb_machine
test_bmb_options_SOURCES = test_bmb_options.c
test_bmb_options_LDADD = libbmbcommon.a

# The arithmetic every --verify check rests on: the reference products,
# the comparison, the tolerance. Each benchmark's own check is tested end
# to end by ../test_bmb_verify.sh.
check_PROGRAMS += test_bmb_verify
test_bmb_verify_SOURCES = test_bmb_verify.c
test_bmb_verify_LDADD = libbmbcommon.a -lm

# The driver's refusal of a benchmark without a check, which no routine
# is: --verify would otherwise time numbers nobody checked.
check_PROGRAMS += test_bmb_bench
test_bmb_bench_SOURCES = test_bmb_bench.c
test_bmb_bench_LDADD = libbmbcommon.a

# The output layer's corners no benchmark reaches: column names from
# labels with any character, a routine without an operation count, a
# stream already in error.
check_PROGRAMS += test_bmb_print
test_bmb_print_SOURCES = test_bmb_print.c
test_bmb_print_LDADD = libbmbcommon.a

# The machine probe reads procfs and sysfs, whose contents vary by kernel,
# architecture and container, so it is checked on every CI runner.
test_bmb_machine_SOURCES = test_bmb_machine.c
test_bmb_machine_LDADD = libbmbcommon.a

# Which CPUs --star pins its instances to, over generated sysfs trees.
check_PROGRAMS += test_bmb_star
test_bmb_star_SOURCES = test_bmb_star.c
test_bmb_star_LDADD = libbmbcommon.a

# The fill most operands get, the same bytes whatever the build (#340):
# no multiply-add fused into one rounding; and the other fills --fill
# chooses (#335). In both real precisions.
check_PROGRAMS += test_bmb_fill_s test_bmb_fill_d
test_bmb_fill_s_SOURCES = test_bmb_fill.c
test_bmb_fill_s_CPPFLAGS = $(AM_CPPFLAGS) -DBMB_PREC_S
test_bmb_fill_s_LDADD = libbmbcommon.a -lm
test_bmb_fill_d_SOURCES = test_bmb_fill.c
test_bmb_fill_d_CPPFLAGS = $(AM_CPPFLAGS) -DBMB_PREC_D
test_bmb_fill_d_LDADD = libbmbcommon.a -lm

# The reader of --input's files (#336): Matrix Market's dense format and
# NumPy's, every refusal, and the SHA-256 each run records.
check_PROGRAMS += test_bmb_input
test_bmb_input_SOURCES = test_bmb_input.c
test_bmb_input_LDADD = libbmbcommon.a -lm

# The parser again, on inputs nobody wrote: a libFuzzer target that
# ClusterFuzzLite runs (.clusterfuzzlite/), built here with a main of its
# own that replays its seed corpus, so it keeps compiling and passing.
check_PROGRAMS += fuzz_bmb_options
fuzz_bmb_options_SOURCES = fuzz_bmb_options.c
fuzz_bmb_options_LDADD = libbmbcommon.a

# Netlib reference BLAS is Fortran-only in the general case, so this
# backend brings its own cblas_* layer forwarding to the Fortran symbols.
if BLAS_BACKEND_NETLIB
libbmbcommon_a_SOURCES += ../netlib/bmb_netlib_cblas.c ../netlib/cblas.h

# That layer has to translate row-major calls to the column-major Fortran
# ABI, which is easy to get silently wrong, so it gets its own correctness
# test on top of the per-benchmark smoke tests.
check_PROGRAMS += test_netlib_cblas
test_netlib_cblas_SOURCES = ../netlib/test_netlib_cblas.c
test_netlib_cblas_LDADD = libbmbcommon.a
endif

# Kokkos Kernels (#367) has no CBLAS interface: this backend brings one,
# in C++, over KokkosBlas, and stubs for the routines it does not give.
if BLAS_BACKEND_KOKKOS_KERNELS
libbmbcommon_a_SOURCES += ../kokkos/bmb_kokkos_cblas.cpp ../kokkos/bmb_kokkos_missing.c \
	../kokkos/bmb_kokkos.h ../kokkos/bmb_kokkos_native.hpp ../kokkos/cblas.h

# Its views over the benchmark's buffers, its thread counts and its
# provenance, checked against plain loops.
check_PROGRAMS += test_kokkos_cblas
test_kokkos_cblas_SOURCES = ../kokkos/test_kokkos_cblas.c
test_kokkos_cblas_LDADD = libbmbcommon.a
endif

TESTS = $(check_PROGRAMS)

# Listed unconditionally so `make dist` ships them whatever this build was
# configured for.
EXTRA_libbmbcommon_a_SOURCES = ../netlib/bmb_netlib_cblas.c ../netlib/cblas.h \
	../kokkos/bmb_kokkos_cblas.cpp ../kokkos/bmb_kokkos_missing.c ../kokkos/bmb_kokkos.h ../kokkos/bmb_kokkos_native.hpp ../kokkos/cblas.h
MACHINE_FIXTURES = \
	fixtures/machine/README \
	fixtures/machine/aarch64/proc/cpuinfo \
	fixtures/machine/x86/proc/cpuinfo \
	fixtures/machine/x86/sys/devices/system/cpu/cpu0/cache/index0/level \
	fixtures/machine/x86/sys/devices/system/cpu/cpu0/cache/index0/size \
	fixtures/machine/x86/sys/devices/system/cpu/cpu0/cache/index0/type \
	fixtures/machine/x86/sys/devices/system/cpu/cpu0/cache/index1/level \
	fixtures/machine/x86/sys/devices/system/cpu/cpu0/cache/index1/size \
	fixtures/machine/x86/sys/devices/system/cpu/cpu0/cache/index1/type \
	fixtures/machine/x86/sys/devices/system/cpu/cpu0/cache/index2/level \
	fixtures/machine/x86/sys/devices/system/cpu/cpu0/cache/index2/size \
	fixtures/machine/x86/sys/devices/system/cpu/cpu0/cache/index2/type \
	fixtures/machine/x86/sys/devices/system/cpu/cpu0/cache/index3/level \
	fixtures/machine/x86/sys/devices/system/cpu/cpu0/cache/index3/size \
	fixtures/machine/x86/sys/devices/system/cpu/cpu0/cache/index3/type \
	fixtures/machine/x86/sys/devices/system/node/node0/cpulist \
	fixtures/machine/x86/sys/devices/system/node/node1/cpulist \
	fixtures/machine/x86/sys/devices/system/node/online \
	fixtures/machine/x86/sys/devices/system/cpu/cpu0/cpufreq/scaling_governor \
	fixtures/machine/x86/sys/devices/system/cpu/cpu1/cpufreq/scaling_governor \
	fixtures/machine/x86/sys/devices/system/cpu/intel_pstate/no_turbo \
	fixtures/machine/laptop/sys/devices/system/cpu/cpu0/cpufreq/scaling_governor \
	fixtures/machine/laptop/sys/devices/system/cpu/cpu1/cpufreq/scaling_governor \
	fixtures/machine/laptop/sys/devices/system/cpu/intel_pstate/no_turbo \
	fixtures/machine/amd/sys/devices/system/cpu/cpu0/cpufreq/scaling_governor \
	fixtures/machine/amd/sys/devices/system/cpu/cpu1/cpufreq/scaling_governor \
	fixtures/machine/amd/sys/devices/system/cpu/cpu2/online \
	fixtures/machine/amd/sys/devices/system/cpu/cpufreq/boost \
	fixtures/machine/container/proc/self/status \
	fixtures/machine/container/proc/self/cgroup \
	fixtures/machine/container/sys/fs/cgroup/cpu.max \
	fixtures/machine/slurm/proc/self/status \
	fixtures/machine/slurm/proc/self/cgroup \
	fixtures/machine/slurm/sys/fs/cgroup/job/cpu.max \
	fixtures/machine/slurm/sys/fs/cgroup/job/step/cpu.max \
	fixtures/machine/pinned/proc/self/status \
	fixtures/machine/pinned/proc/self/cgroup \
	fixtures/machine/pinned/sys/fs/cgroup/user.slice/cpu.max \
	fixtures/machine/bad-quota/proc/self/status \
	fixtures/machine/bad-quota/proc/self/cgroup \
	fixtures/machine/bad-quota/sys/fs/cgroup/cpu.max

FUZZ_CORPUS = \
	fuzz/bmb_options.dict \
	fuzz/bmb_options/above-ceiling \
	fuzz/bmb_options/arguments \
	fuzz/bmb_options/batch \
	fuzz/bmb_options/cache \
	fuzz/bmb_options/ceiling \
	fuzz/bmb_options/counts \
	fuzz/bmb_options/fill \
	fuzz/bmb_options/input \
	fuzz/bmb_options/input-nine \
	fuzz/bmb_options/gemm-k \
	fuzz/bmb_options/grid \
	fuzz/bmb_options/help \
	fuzz/bmb_options/label \
	fuzz/bmb_options/layout-memory \
	fuzz/bmb_options/label-newline \
	fuzz/bmb_options/peak \
	fuzz/bmb_options/linear-sweep \
	fuzz/bmb_options/quick-start \
	fuzz/bmb_options/refused \
	fuzz/bmb_options/sampling \
	fuzz/bmb_options/star \
	fuzz/bmb_options/thread-list \
	fuzz/bmb_options/threads \
	fuzz/bmb_options/too-many \
	fuzz/bmb_options/unknown \
	fuzz/bmb_options/vector-sweep \
	fuzz/bmb_options/verify \
	fuzz/bmb_options/version

EXTRA_DIST = ../netlib/test_netlib_cblas.c ../kokkos/test_kokkos_cblas.c ../mkl/cblas.h $(MACHINE_FIXTURES) $(FUZZ_CORPUS)
