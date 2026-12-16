# Changelog

All notable changes to this project will be documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.0.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [NEXT.VERSION]

### Added

- Constructors, `set()` and assignment for every integral type up to 64 bits (e.g., `long long`),
  including negative denominators
- `errors::conversion_error`, thrown by conversions that cannot represent the value
- Python: `__ceil__` and `__trunc__`, and the `conversion_error` exception
- Regression test suite `//tests:test_rational_regressions`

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
- Python: the hash matches Python's numeric hash, so `hash(Rational(1)) == hash(1)`
- The `--config=msan` build fails on undefined behaviour instead of only reporting it
- Big-endian platforms are detected automatically, so `LIGHTRAT_WORDS_BIGENDIAN` is only needed with compilers
  that do not define `__BYTE_ORDER__`. A wrong memory layout is a compile-time error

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
- Inaccurate docstrings and Quick Start outputs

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

[0.0.2]: https://github.com/TendTo/lightrat/compare/0.0.1...0.0.2
[0.0.1]: https://github.com/TendTo/lightrat/tree/0.0.1
[NEXT.VERSION]: https://github.com/TendTo/lightrat/compare/0.0.2...HEAD
