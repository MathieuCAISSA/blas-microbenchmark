#!/bin/sh
# The Spack package (packaging/spack) built against one BLAS and checked by
# its own tests (spack test run), twice:
#
#     .github/scripts/spack-check.sh BLAS SRC
#
# - this commit, from SRC, the unpacked tarball of `make dist`, through a
#   Spack environment that develops it: the recipe as it is, on the code
#   as it is;
# - the latest release in the recipe, as users get it: Spack fetches the
#   tarball from GitHub and checks its sha256 against the recipe.
#
# BLAS is a provider (openblas, blis, amdblis, netlib-lapack, flexiblas,
# intel-oneapi-mkl), or kokkos-kernels: the +kokkos variant on Kokkos
# Kernels' own kernels, on OpenMP (#372). spack must be on PATH, with this repository's package
# repository added. The CI job installs a distribution's BLAS too where it
# can: the package's test_linked_library then fails if the benchmarks
# load that one instead of the one Spack built (#58).
set -e

blas=${1:?usage: $0 BLAS SRC}
src=${2:?usage: $0 BLAS SRC}
src=$(cd "$src" && pwd)
version=$(basename "$src" | sed 's/^blas-microbenchmark-//')
env=${TMPDIR:-/tmp}/spack-check-$blas
jobs=$(nproc 2>/dev/null || echo 2)
release=$(spack versions --safe blas-microbenchmark | awk '$1 != "main" { print $1; exit }')
test -n "$release" || { echo "FAIL: no released version in the recipe"; exit 1; }

# spec VERSION: the spec of blas-microbenchmark at VERSION against BLAS.
spec() {
    case $blas in
        kokkos-kernels) echo "blas-microbenchmark@=$1 +kokkos ^kokkos-kernels +openmp ^kokkos +openmp" ;;
        *) echo "blas-microbenchmark@=$1 ^[virtuals=blas] $blas" ;;
    esac
}

echo "::group::this commit ($version) ^$blas"
rm -rf "$env"
spack env create -d "$env"
# shellcheck disable=SC2046 # the spec, word by word
spack -e "$env" add $(spec "$version")
spack -e "$env" develop --no-clone --path "$src" "blas-microbenchmark@=$version"
spack -e "$env" install -j "$jobs" --fail-fast
# spack test run exits non-zero when a test fails; the details are in
# spack test results. An alias left by an earlier run would be refused.
spack test remove -y "dev-$blas" "release-$blas" >/dev/null 2>&1 || true
spack -e "$env" test run --alias "dev-$blas" blas-microbenchmark \
    || { spack test results -l "dev-$blas"; exit 1; }
echo "::endgroup::"

echo "::group::the release, $release ^$blas"
# A backend newer than the release (MKL and AOCL-BLAS, new in 1.5.0,
# Kokkos Kernels in 1.12.0) is refused by the recipe's own conflict, which
# says so; any other failure to concretize is one.
# shellcheck disable=SC2046 # the spec, word by word
if ! spack spec -I $(spec "$release") >"$env.spec" 2>&1; then
    cat "$env.spec"
    grep -q "is new in" "$env.spec" || exit 1
    echo "::endgroup::"
    echo "ok   blas-microbenchmark ^$blas: this commit builds with Spack and passes spack test; $release has no backend for it"
    exit 0
fi
# shellcheck disable=SC2046 # the spec, word by word
spack install -j "$jobs" --fail-fast $(spec "$release")
# shellcheck disable=SC2046 # the spec, word by word
spack test run --alias "release-$blas" $(spec "$release") \
    || { spack test results -l "release-$blas"; exit 1; }
echo "::endgroup::"

echo "ok   blas-microbenchmark ^$blas: this commit and $release build with Spack and pass spack test"
