ACLOCAL_AMFLAGS = -I m4

SUBDIRS = src man

# The ReFrame tests, installed beside the benchmarks they run: a site's
# test suite takes them from <prefix>/share/blas-microbenchmark/reframe.
reframedir = $(pkgdatadir)/reframe
dist_reframe_DATA = packaging/reframe/blas_microbenchmark.py packaging/reframe/README.md

# The skills (#263): how an agent measures, compares and reads results, in
# $(pkgdatadir)/skills/<name>/SKILL.md, where clients that read skills
# look for them.
skillsbenchmarkdir = $(pkgdatadir)/skills/blas-benchmark
dist_skillsbenchmark_DATA = skills/blas-benchmark/SKILL.md
skillscomparedir = $(pkgdatadir)/skills/blas-compare
dist_skillscompare_DATA = skills/blas-compare/SKILL.md
skillsresultsdir = $(pkgdatadir)/skills/blas-results
dist_skillsresults_DATA = skills/blas-results/SKILL.md

EXTRA_DIST = README.md AGENTS.md LICENSE autogen.sh \
	CHANGELOG.md CONTRIBUTING.md \
	.github/CODE_OF_CONDUCT.md .github/SECURITY.md .github/REVIEWS.md \
	CITATION.cff .editorconfig ruff.toml \
	doc/dev/benchmarks.md doc/dev/backends.md doc/dev/report.md \
	doc/dev/documentation.md doc/dev/ci.md doc/dev/release.md doc/dev/packaging.md \
	doc/dev/known-bugs.md doc/dev/milestone.md $(TESTS)

TESTS = tests/test_release_files.sh tests/test_editorconfig.sh \
	tests/test_doc_links.sh tests/test_actions_pinned.sh tests/test_configure_paths.sh \
	tests/test_coverage_exclusions.sh tests/test_routines.sh tests/test_known_bugs.sh \
	tests/test_spack_repo_index.sh tests/test_plugin.sh
AM_TESTS_ENVIRONMENT = PACKAGE_VERSION='$(PACKAGE_VERSION)'; export PACKAGE_VERSION;

# make lint (#374): the linters CI runs, run here before a push. From a
# git checkout only: the files linted are git's, and the tarball has no
# .github. A linter not installed is skipped with how to get it;
# BMB_LINT_STRICT=1 makes that fail, as in CI.
lint:
	@if test -e '$(top_srcdir)/.git' && test -f '$(top_srcdir)/.github/scripts/lint.sh'; then \
	  cd '$(top_srcdir)' && $(SHELL) .github/scripts/lint.sh '$(abs_top_builddir)'; \
	else \
	  echo 'make lint: run it from a git checkout of the sources'; exit 1; \
	fi
.PHONY: lint
