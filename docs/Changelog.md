# Changelog

All notable changes to this project will be documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.0.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [0.0.4]

### Added

- Releases include the pre-built C++ libraries for Linux, macOS and Windows
- `bazel run //lightrat:install` also installs the licences of lightrat and GMP
- Instructions to install the headers of GMP, needed to use the C++ library outside Bazel

### Changed

- Updated dependencies: rules_cc 0.2.31 and depend_on_what_you_use 1.4.0

### Removed

- Support for Bazel 7. The minimum version is now Bazel 8.5.0, required by rules_python

### Fixed

- Linux and macOS: programs linked to the installed shared library looked for `liblightrat_shared` instead of `liblightrat`
- Windows: `lightrat.dll` exports its symbols, and is installed with its import library `lightrat.dll.lib`.
  Define `LIGHTRAT_SHARED` when linking it to use `lightrat_status_string`
- Windows: the Python bindings can be built from this repository without enabling the long paths
- Windows: `bazel run //lightrat:install` no longer fails because of the symbols defined twice by GMP

## [0.0.3]

### Added

- Constructors, `set()` and assignment for every integral type up to 64 bits (e.g., `long long`),
  including negative denominators
- `errors::conversion_error`, thrown by conversions that cannot represent the value
- Python: `__ceil__` and `__trunc__`, and the `conversion_error` exception
- Regression test suites `//tests:test_rational_regressions`, `//tests:test_hash` and
  `//bindings/python/lightrat/tests:test_rational_regressions`
- Installation guide, with all the build options and the handling of big-endian platforms
- Python docstrings, and usage examples throughout the C++ and C documentation
- Python: the docstrings of the members that behave as in C++ are generated from the Doxygen documentation
  of the headers with `cxxheaderparser`, so that the two stay aligned
- Python benchmark `//benchmarks:bench_python_fraction`, comparing `Rational` with `fractions.Fraction`,
  and its results in the [benchmarks page](Benchmarks.md)
- Compile-time checks of the memory layout assumed by the library

### Changed

- Integer conversions are exact and truncate towards zero, throwing `errors::conversion_error`
  for non-finite or out-of-range values instead of going through `double`
- Converting a non-finite value to `mpq_class` throws `errors::conversion_error` instead of raising `SIGFPE`
- Parsing `"n/0"` without infinity support, or `"0/0"` without NaN support, throws `errors::infinity_error`
  or `errors::nan_error` instead of raising `SIGFPE`. A failed parse leaves the value unchanged
- The C API functions are `noexcept`
- Python: `num` and `den` return the exact numerator and denominator of any finite value,
  and raise `ValueError` for non-finite values
- Python: `int()` and `compare()` raise `ValueError`/`OverflowError` for NaN and infinity
- Python: the hash matches Python's numeric hash, so `hash(Rational(1)) == hash(1)`.
  It is computed with 64-bit arithmetic rather than GMP, and the inverses of the most recent denominators
  are cached per thread, like `fractions.Fraction` caches its hashes, which makes it several times faster
- Python: ints are converted to and from GMP without going through strings on Python 3.14 and later,
  values that fit in 64 bits skip GMP entirely, and `Rational(num, den)` no longer divides two Rationals.
  This makes the construction from large ints, `num`, `den`, `int()`, `math.floor`, `math.ceil` and `math.trunc` faster
- Python: the argument of `swap()` is named `r2`, as in C++
- The `--config=msan` build fails on undefined behaviour instead of only reporting it
- Big-endian platforms are detected automatically, so `LIGHTRAT_WORDS_BIGENDIAN` is only needed with compilers
  that do not define `__BYTE_ORDER__`. A wrong memory layout is a compile-time error
- The Python bindings are only built with `--config=py`, or with `--@lightrat//tools:enable_python_build`
  from a module that depends on lightrat
- Updated dependencies: rules_python 2.5.2, rules_cc 0.2.30, rules_pkg 1.4.0, gmp 6.3.0.bcr.5
  and depend_on_what_you_use 1.3.0

### Fixed

- Results of arithmetic in the GMP representation are converted back to the compact representation when they fit,
  so equal values always have equal hashes
- Multiplying infinity by NaN returns NaN
- Hash collisions for negative numerators in the compact representation
- Use-after-free when a `Rational` with static storage duration holding a GMP value is destroyed at exit
- Undefined behaviour when handling `INT32_MIN` and `INT64_MIN`
- Wrong memory layout on 32-bit big-endian platforms
- Python: floats used in arithmetic and comparisons were rounded to single precision
- Python: ints that do not fit in 64 bits were converted through floats
- Python: `math.floor` truncated towards zero
- Python: `float()` rounded towards zero, so it often differed from `float(Fraction)` by one unit in the last place,
  e.g., `float(Rational(1, 10)) != 0.1`. It now rounds to nearest, with ties to even
- Python: the wheels install only the `lightrat` package, without the tests and the sources of the extension
- Inaccurate docstrings and Quick Start outputs, and missing documentation for the operators

## [0.0.2]

### Added

- Examples of use with additional documentation
- CI pipeline with bazel central registry deployment
- Dependabot checks

### Changed

- Updated dependencies

### Removed

- Workspace scripts and git version in the `version.h` header

## [0.0.1]

### Added

- Initial release

[0.0.4]: https://github.com/TendTo/lightrat/compare/0.0.3...0.0.4
[0.0.3]: https://github.com/TendTo/lightrat/compare/0.0.2...0.0.3
[0.0.2]: https://github.com/TendTo/lightrat/compare/0.0.1...0.0.2
[0.0.1]: https://github.com/TendTo/lightrat/tree/0.0.1
