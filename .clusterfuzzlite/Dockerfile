# Where ClusterFuzzLite builds the fuzz targets (build.sh), with clang and
# libFuzzer: OSS-Fuzz's builder image, pinned by digest as the actions
# are by commit (#13); Dependabot moves it. configure needs a BLAS to
# find, OpenBLAS as on the CI runners.
FROM gcr.io/oss-fuzz-base/base-builder:v1@sha256:418fb26ed23f0bd75d002ac0954684ccf2de766d72d3c809ff3f4a5ae2906bfd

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
