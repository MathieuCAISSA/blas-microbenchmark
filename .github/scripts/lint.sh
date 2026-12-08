#!/bin/sh
# The linters, the same locally as in CI (#374): what a contributor runs
# before pushing (make lint), and what the lint job runs. From the top of
# the source tree, after configure, with the build directory:
#
#   .github/scripts/lint.sh build
#
# Each linter reads the files it applies to:
#   - cppcheck: the C, and the Kokkos Kernels layer's C++ (cppcheck.sh);
#   - ShellCheck: every *.sh in git, at -S warning;
#   - ruff: the Python, bmb_mcp, the Spack package, the ReFrame tests
#     (ruff.toml says which rules);
#   - actionlint: the GitHub workflows, their run: scripts with ShellCheck;
#   - hadolint: the Dockerfile;
#   - mandoc: the man pages' lint (test_man_render.sh, BMB_MAN_STRICT=1).
# A linter that is not installed is skipped, saying how to get it; under
# BMB_LINT_STRICT=1, as in CI, that fails. Every linter runs, whatever an
# earlier one found; any finding fails the whole.
set -e

build=${1:?usage: $0 BUILD_DIR}
test -f "$build/config.h" || { echo "lint: no $build/config.h: run configure first" >&2; exit 1; }
test -e .git || { echo "lint: run from the top of a git checkout: the files linted are git's" >&2; exit 1; }

status=0
ran=0
skipped=

# have TOOL HOW: whether TOOL is on the PATH; if not, say HOW to get it.
have() {
    if command -v "$1" >/dev/null 2>&1; then
        return 0
    fi
    echo "lint: $1 is not installed ($2): skipped"
    skipped="$skipped $1"
    return 1
}

# lint NAME COMMAND...: runs a linter, and says what it found.
lint() {
    name=$1
    shift
    echo "lint: $name"
    if "$@"; then
        ran=$((ran + 1))
    else
        echo "lint: $name found something (above)"
        status=1
    fi
}

if have cppcheck "apt install cppcheck, or pip install cppcheck"; then
    lint cppcheck .github/scripts/cppcheck.sh "$build"
fi
if have shellcheck "apt install shellcheck, or pip install shellcheck-py"; then
    lint shellcheck sh -c "git ls-files -z '*.sh' | xargs -0 shellcheck -S warning"
fi
if have ruff "pip install ruff"; then
    # shellcheck disable=SC2046 # one word per file, none with a space
    lint ruff ruff check --quiet $(git ls-files '*.py')
fi
if have actionlint "pip install actionlint-py"; then
    # shellcheck disable=SC2046 # one word per file, none with a space
    lint actionlint actionlint $(git ls-files '.github/workflows/*.yml')
fi
if have hadolint "pip install hadolint-bin"; then
    lint hadolint hadolint packaging/docker/Dockerfile
fi
if have mandoc "apt install mandoc"; then
    lint mandoc env BMB_MAN_STRICT=1 make -s -C "$build/man" check TESTS=test_man_render.sh
fi

if [ -n "$skipped" ]; then
    echo "lint: not run:$skipped"
    if [ "${BMB_LINT_STRICT:-0}" = 1 ]; then
        echo "lint: BMB_LINT_STRICT=1: every linter must run"
        status=1
    fi
fi
[ "$status" -eq 0 ] && echo "lint: $ran linter(s) found nothing"
exit "$status"
