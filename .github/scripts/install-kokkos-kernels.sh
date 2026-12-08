#!/bin/sh
# Builds Kokkos and Kokkos Kernels from their release tarballs into PREFIX,
# for the kokkos-kernels CI job (#371): Ubuntu's packages are too old
# (Kokkos 3.7; Kokkos Kernels only inside Trilinos 13.2).
#
#   install-kokkos-kernels.sh PREFIX VARIANT
#
# VARIANT:
#   native    OpenMP, no TPL: Kokkos Kernels' own kernels
#   tpl-blas  OpenMP, its TPL on Ubuntu's OpenBLAS (libopenblas-dev), which
#             has LAPACK: Kokkos Kernels' complex rot calls crot_ and zrot_
#   serial    Serial only, no TPL: one thread
#
# Only the BLAS component, in the four precisions the benchmarks have.
# The tarballs are checked against the SHA-256s Kokkos publishes with each
# release; a new version changes the three lines below together.
set -eu

KOKKOS_VERSION=5.3.1
KOKKOS_SHA256=7b0f5499a9543ceb2d3741f5c7f07e02821bf1954499ded4d4223054953f8998
KOKKOS_KERNELS_SHA256=1ded8ec8b51b66e594db35daa8ea7ddb6619a9ba5abe7c224c81958350232ee1

prefix=${1:?usage: install-kokkos-kernels.sh PREFIX native|tpl-blas|serial}
variant=${2:?usage: install-kokkos-kernels.sh PREFIX native|tpl-blas|serial}

case $variant in
    native | tpl-blas) devices="-DKokkos_ENABLE_OPENMP=ON -DKokkos_ENABLE_SERIAL=ON" ;;
    serial) devices="-DKokkos_ENABLE_SERIAL=ON" ;;
    *) echo "install-kokkos-kernels.sh: unknown variant '$variant'" >&2; exit 2 ;;
esac
case $variant in
    tpl-blas)
        # Without a Fortran compiler, CMake cannot work out how BLAS's
        # symbols are named: dgemm_, as gfortran and OpenBLAS name them.
        tpl="-DKokkosKernels_ENABLE_TPL_BLAS=ON -DKokkosKernels_ENABLE_TPL_LAPACK=OFF
             -DBLAS_LIBRARIES=openblas -DBLAS_LIBRARY_DIRS=/usr/lib/x86_64-linux-gnu" ;;
    *) tpl="-DKokkosKernels_ENABLE_TPL_BLAS=OFF" ;;
esac

work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
cd "$work"

fetch() {
    curl -fsSL -o "$1-$KOKKOS_VERSION.tar.gz" \
        "https://github.com/kokkos/$1/releases/download/$KOKKOS_VERSION/$1-$KOKKOS_VERSION.tar.gz"
    echo "$2  $1-$KOKKOS_VERSION.tar.gz" | sha256sum -c
    tar xzf "$1-$KOKKOS_VERSION.tar.gz"
}
fetch kokkos "$KOKKOS_SHA256"
fetch kokkos-kernels "$KOKKOS_KERNELS_SHA256"

jobs=$(nproc)
# shellcheck disable=SC2086 # the device options, one word each
cmake -S "kokkos-$KOKKOS_VERSION" -B build-kokkos -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_INSTALL_PREFIX="$prefix" -DCMAKE_CXX_STANDARD=20 -DBUILD_SHARED_LIBS=ON $devices
cmake --build build-kokkos -j "$jobs"
cmake --install build-kokkos

# shellcheck disable=SC2086 # the TPL options, one word each
cmake -S "kokkos-kernels-$KOKKOS_VERSION" -B build-kk -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_INSTALL_PREFIX="$prefix" -DBUILD_SHARED_LIBS=ON -DKokkos_ROOT="$prefix" \
    -DKokkosKernels_ENABLE_ALL_COMPONENTS=OFF -DKokkosKernels_ENABLE_COMPONENT_BLAS=ON \
    -DKokkosKernels_INST_FLOAT=ON -DKokkosKernels_INST_COMPLEX_FLOAT=ON \
    -DKokkosKernels_INST_COMPLEX_DOUBLE=ON "-DF77_BLAS_MANGLE=(name,NAME) name ## _" \
    -DCMAKE_INSTALL_RPATH="$prefix/lib" $tpl
cmake --build build-kk -j "$jobs"
cmake --install build-kk
