# Where ClusterFuzzLite builds the fuzz targets (build.sh), with clang and
# libFuzzer: OSS-Fuzz's builder image, pinned by digest as the actions
# are by commit (#13); Dependabot moves it. configure needs a BLAS to
# find, OpenBLAS as on the CI runners.
FROM gcr.io/oss-fuzz-base/base-builder:v1@sha256:2e30be41ad03cb314da9e391c1e3ffac654ea7f340835710d2fdf9cff699139a

# The distribution's packages are whatever its archive holds that day:
# the base image is the pin.
# hadolint ignore=DL3008
RUN apt-get update \
    && apt-get install -y --no-install-recommends \
        autoconf automake libtool pkg-config libopenblas-dev zip \
    && rm -rf /var/lib/apt/lists/*

COPY . $SRC/blas-microbenchmark
WORKDIR $SRC/blas-microbenchmark
COPY .clusterfuzzlite/build.sh $SRC/
