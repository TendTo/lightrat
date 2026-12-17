/**
 * @author TendTo (https://github.com/TendTo)
 * @copyright 2026 lightrat
 * @licence Apache License 2.0
 * @file
 */
#ifndef LIGHTRAT_PYTHON
#error LIGHTRAT_PYTHON is not defined. Ensure you are building with the option '--config=py'
#endif

#include <gmpxx.h>
#include <nanobind/nanobind.h>
#include <nanobind/operators.h>
#include <nanobind/stl/string.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cfloat>
#include <cmath>
#include <cstdint>
#include <functional>
#include <limits>
#include <string>
#include <utility>

#include "bindings/python/lightrat/doxygen_docstrings.h"
#include "lightrat/Rational.h"
#include "lightrat/errors.h"
#include "lightrat/version.h"

// Comparisons and arithmetic with Python floats and strings.
// Note: floats must be bound as `double`, since a C++ `float` would silently round them to single precision.
#define COMPARE_OVERLOADS(r) \
  def(nb::self == r)         \
      .def(nb::self != r)    \
      .def(nb::self < r)     \
      .def(nb::self <= r)    \
      .def(nb::self > r)     \
      .def(nb::self >= r)    \
      .def(r == nb::self)    \
      .def(r != nb::self)    \
      .def(r < nb::self)     \
      .def(r <= nb::self)    \
      .def(r > nb::self)     \
      .def(r >= nb::self)

#define ARITHMETIC_OVERLOADS(r) \
  def(nb::self + r)             \
      .def(nb::self - r)        \
      .def(nb::self* r)         \
      .def(nb::self / r)        \
      .def(r + nb::self)        \
      .def(r - nb::self)        \
      .def(r* nb::self)         \
      .def(r / nb::self)

#define INPLACE_OVERLOADS(r)                   \
  def(nb::self += r, nb::rv_policy::none)      \
      .def(nb::self -= r, nb::rv_policy::none) \
      .def(nb::self *= r, nb::rv_policy::none) \
      .def(nb::self /= r, nb::rv_policy::none)

namespace nb = nanobind;
using namespace nb::literals;

using Rational = lightrat::Rational<>;

namespace {

std::uint64_t py_hash_modulus = 0;  ///< sys.hash_info.modulus
Py_hash_t py_hash_inf = 0;          ///< sys.hash_info.inf
/**
 * Whether the hash of compact values can be computed with 64-bit arithmetic.
 * True for the moduli used by CPython, 2^61 - 1 and 2^31 - 1, which are primes larger than any compact denominator.
 */
bool py_hash_fast = false;
/** Whether the hash of GMP values can be computed with 64-bit arithmetic, which needs the modulus to fit in a long. */
bool py_hash_fast_gmp = false;

/**
 * Convert a Python int to a GMP integer, exactly.
 * Before Python 3.14, it goes through base 16,
 * which is not subject to the limit Python imposes on the number of digits of int-to-str conversions.
 * @param value Python int
 * @return the GMP integer with the same value
 */
mpz_class mpz_from_int(const nb::handle value) {
#if PY_VERSION_HEX >= 0x030E0000
  // Python 3.14 can export the digits of an int, which GMP imports directly (PEP 757)
  PyLongExport exported;
  if (PyLong_Export(value.ptr(), &exported) != 0) throw nb::python_error();
  mpz_class z;
  if (exported.digits == nullptr) {
    // The value fits in 64 bits. Import its magnitude, since `long` has only 32 bits on Windows.
    // Negating it as unsigned also works for the minimum value
    auto magnitude = static_cast<std::uint64_t>(exported.value);
    if (exported.value < 0) magnitude = 0 - magnitude;
    mpz_import(z.get_mpz_t(), 1, -1, sizeof(magnitude), 0, 0, &magnitude);
    if (exported.value < 0) mpz_neg(z.get_mpz_t(), z.get_mpz_t());
    return z;
  }
  static const PyLongLayout* const layout = PyLong_GetNativeLayout();
  mpz_import(z.get_mpz_t(), static_cast<std::size_t>(exported.ndigits), layout->digits_order, layout->digit_size,
             layout->digit_endianness, layout->digit_size * 8 - layout->bits_per_digit, exported.digits);
  if (exported.negative) mpz_neg(z.get_mpz_t(), z.get_mpz_t());
  PyLong_FreeExport(&exported);
  return z;
#else
  const nb::str hex = nb::steal<nb::str>(PyNumber_ToBase(value.ptr(), 16));
  if (!hex.is_valid()) throw nb::python_error();
  mpz_class z;
  // PyNumber_ToBase produces strings like "0x1f" or "-0x1f", which GMP understands with base 0
  if (z.set_str(hex.c_str(), 0) != 0) throw nb::value_error("cannot convert the integer to a Rational");
  return z;
#endif
}

/**
 * Convert a 64-bit integer to a Python int.
 * @param value integer
 * @return the Python int with the same value
 */
nb::int_ int_from_int64(const std::int64_t value) {
  PyObject* const obj = PyLong_FromLongLong(value);
  if (obj == nullptr) throw nb::python_error();
  return nb::steal<nb::int_>(obj);
}

/**
 * Convert a GMP integer to a Python int, exactly.
 * Before Python 3.14, values that do not fit in 64 bits go through base 16.
 * @param z GMP integer
 * @return the Python int with the same value
 */
nb::int_ int_from_mpz(mpz_srcptr z) {
  const std::size_t bits = mpz_sizeinbase(z, 2);
  if (bits < 64) {
    // The magnitude fits in 63 bits, so the value fits in a signed 64-bit integer.
    // Export it as unsigned, since `long` has only 32 bits on Windows
    std::uint64_t magnitude = 0;
    mpz_export(&magnitude, nullptr, -1, sizeof(magnitude), 0, 0, z);
    const auto value = static_cast<std::int64_t>(magnitude);
    return int_from_int64(mpz_sgn(z) < 0 ? -value : value);
  }
#if PY_VERSION_HEX >= 0x030E0000
  // Python 3.14 can build an int from its digits, which GMP exports directly (PEP 757)
  static const PyLongLayout* const layout = PyLong_GetNativeLayout();
  const auto ndigits = static_cast<Py_ssize_t>((bits + layout->bits_per_digit - 1) / layout->bits_per_digit);
  void* digits = nullptr;
  PyLongWriter* const writer = PyLongWriter_Create(mpz_sgn(z) < 0, ndigits, &digits);
  if (writer == nullptr) throw nb::python_error();
  // GMP writes exactly ndigits digits, filling the nail bits of each with zeros
  mpz_export(digits, nullptr, layout->digits_order, layout->digit_size, layout->digit_endianness,
             layout->digit_size * 8 - layout->bits_per_digit, z);
  PyObject* const obj = PyLongWriter_Finish(writer);
#else
  // Room for the digits, the sign and the terminator
  std::string hex(mpz_sizeinbase(z, 16) + 2, '\0');
  mpz_get_str(hex.data(), 16, z);
  PyObject* const obj = PyLong_FromString(hex.c_str(), nullptr, 16);
#endif
  if (obj == nullptr) throw nb::python_error();
  return nb::steal<nb::int_>(obj);
}

/**
 * Convert a Python int to a Rational, exactly.
 * @param value Python int
 * @return the Rational with the same value
 */
Rational rational_from_int(const nb::int_& value) {
  int overflow = 0;
  const long long v = PyLong_AsLongLongAndOverflow(value.ptr(), &overflow);  // NOLINT(runtime/int)
  if (overflow == 0) {
    if (v == -1 && PyErr_Occurred()) throw nb::python_error();
    return Rational{static_cast<std::int64_t>(v)};
  }
  return Rational{mpz_from_int(value)};
}

/**
 * Build the Rational `num / den` from two Python ints, exactly.
 * Negative denominators are supported, and a zero denominator produces infinity or NaN.
 * @param num numerator
 * @param den denominator
 * @return the Rational `num / den`
 */
Rational rational_from_ints(const nb::int_& num, const nb::int_& den) {
  int overflow = 0;
  const long long n = PyLong_AsLongLongAndOverflow(num.ptr(), &overflow);  // NOLINT(runtime/int)
  if (n == -1 && overflow == 0 && PyErr_Occurred()) throw nb::python_error();
  if (overflow == 0) {
    const long long d = PyLong_AsLongLongAndOverflow(den.ptr(), &overflow);  // NOLINT(runtime/int)
    if (d == -1 && overflow == 0 && PyErr_Occurred()) throw nb::python_error();
    if (overflow == 0) return Rational{static_cast<std::int64_t>(n), static_cast<std::int64_t>(d)};
  }
  return Rational{mpz_from_int(num), mpz_from_int(den)};
}

/**
 * Raise a Python OverflowError with the given message.
 * @param msg error message
 */
[[noreturn]] void raise_overflow_error(const char* msg) {
  PyErr_SetString(PyExc_OverflowError, msg);
  throw nb::python_error();
}

/**
 * Numerator of a finite Rational, as a GMP integer.
 * @param r finite Rational
 * @return the numerator
 */
mpz_class numerator(const Rational& r) {
  if (r.is_rat32()) return mpz_class{r.num()};
  return mpz_class{r.gmp_num()};
}
/**
 * Denominator of a finite Rational, as a GMP integer.
 * @param r finite Rational
 * @return the denominator
 */
mpz_class denominator(const Rational& r) {
  if (r.is_rat32()) return mpz_class{r.den()};
  return mpz_class{r.gmp_den()};
}

/** Rounding modes for the integer conversions. */
enum class Rounding { Floor, Ceil, Trunc };

/**
 * Round a Rational to a Python int, raising the same errors as `float` does for NaN and infinity.
 * @param r Rational to round
 * @param rounding rounding mode
 * @return the rounded value
 */
nb::int_ round_to_int(const Rational& r, const Rounding rounding) {
  if (r.is_nan()) throw nb::value_error("cannot convert NaN to integer");
  if (!r.is_finite()) raise_overflow_error("cannot convert infinity to integer");
  if (r.is_rat32()) {
    // Compact values fit in 64 bits, where the division truncates and the denominator is positive
    const std::int64_t num = r.num(), den = r.den();
    std::int64_t q = num / den;
    const std::int64_t rem = num % den;
    if (rounding == Rounding::Floor && rem < 0) --q;
    if (rounding == Rounding::Ceil && rem > 0) ++q;
    return int_from_int64(q);
  }
  mpz_class q;
  switch (rounding) {
    case Rounding::Floor:
      mpz_fdiv_q(q.get_mpz_t(), r.gmp_num(), r.gmp_den());
      break;
    case Rounding::Ceil:
      mpz_cdiv_q(q.get_mpz_t(), r.gmp_num(), r.gmp_den());
      break;
    case Rounding::Trunc:
      mpz_tdiv_q(q.get_mpz_t(), r.gmp_num(), r.gmp_den());
      break;
  }
  return int_from_mpz(q.get_mpz_t());
}

/**
 * Compute `(a * b) mod m` without overflowing 64 bits.
 * @pre `a < m`, `b < m` and `m < 2^63`
 * @param a first factor
 * @param b second factor
 * @param m modulus
 * @return `(a * b) mod m`
 */
std::uint64_t mul_mod(std::uint64_t a, std::uint64_t b, const std::uint64_t m) {
#ifdef __SIZEOF_INT128__
  __extension__ typedef unsigned __int128 uint128;  // __extension__ silences -Wpedantic
  return static_cast<std::uint64_t>(static_cast<uint128>(a) * b % m);
#else
  // Double and add, without branching on the bits of a, which are unpredictable
  std::uint64_t result = 0;
  for (; a != 0; a >>= 1) {
    result += b & (0 - (a & 1));
    result -= m & (0 - static_cast<std::uint64_t>(result >= m));
    b <<= 1;
    b -= m & (0 - static_cast<std::uint64_t>(b >= m));
  }
  return result;
#endif
}

/**
 * Compute the inverse of `a` modulo `m` with the extended Euclidean algorithm.
 * @pre `0 < a < m < 2^63` and `m` is prime
 * @param a value to invert
 * @param m modulus
 * @return `x` such that `(a * x) mod m == 1`
 */
std::uint64_t inv_mod(const std::uint64_t a, const std::uint64_t m) {
  // The Bezout coefficients are bounded by m, so they fit in 64 bits
  std::int64_t t = 0, new_t = 1;
  std::uint64_t r = m, new_r = a;
  while (new_r != 0) {
    const std::uint64_t q = r / new_r;
    t = std::exchange(new_t, t - static_cast<std::int64_t>(q) * new_t);
    r = std::exchange(new_r, r - q * new_r);
  }
  return t < 0 ? static_cast<std::uint64_t>(t + static_cast<std::int64_t>(m)) : static_cast<std::uint64_t>(t);
}

/**
 * Compute the inverse of `den` modulo the hash modulus, remembering the most recent ones.
 * The inverse is almost all the cost of the hash, and the same denominators are often hashed again.
 * Similarly, `fractions.Fraction` caches its hashes.
 * The cache is per thread, so it needs no locking, even with free-threaded Python.
 * @pre `0 < den < py_hash_modulus`
 * @param den denominator, reduced modulo the hash modulus
 * @return the inverse of `den` modulo the hash modulus
 */
std::uint64_t hash_inverse(const std::uint64_t den) {
  struct Entry {
    std::uint64_t den = 0;  // 0 is never a valid denominator, so it marks the empty entries
    std::uint64_t inv = 0;
  };
  static thread_local std::array<Entry, 256> cache{};
  // Fibonacci hashing: the top 8 bits of the product spread the denominators over the entries
  Entry& entry = cache[(den * 0x9E3779B97F4A7C15u) >> 56];
  if (entry.den != den) entry = {.den = den, .inv = inv_mod(den, py_hash_modulus)};
  return entry.inv;
}

/**
 * Divide two GMP integers, rounding the quotient to the nearest double, with ties to even.
 * It is the algorithm of Python's int / int, so the result matches `float(fractions.Fraction(num, den))`,
 * while `mpq_get_d` and `static_cast<double>(Rational)` round towards zero.
 * Quotients too large for a double produce an infinity.
 * @pre `den > 0`
 * @param num numerator
 * @param den denominator
 * @return the double nearest to `num / den`
 */
double divide_to_double(mpz_srcptr num, mpz_srcptr den) {
  if (mpz_sgn(num) == 0) return 0.0;
  const bool negative = mpz_sgn(num) < 0;
  const auto num_bits = static_cast<long>(mpz_sizeinbase(num, 2));  // NOLINT(runtime/int)
  const auto den_bits = static_cast<long>(mpz_sizeinbase(den, 2));  // NOLINT(runtime/int)
  // 2^(diff - 1) < |num| / den < 2^(diff + 1)
  const long diff = num_bits - den_bits;  // NOLINT(runtime/int)
  constexpr double infinity = std::numeric_limits<double>::infinity();
  if (diff > DBL_MAX_EXP) return negative ? -infinity : infinity;
  if (diff < DBL_MIN_EXP - DBL_MANT_DIG - 1) return negative ? -0.0 : 0.0;

  // Compute q = floor(|num| / den / 2^shift), which has DBL_MANT_DIG + 2 or 3 bits, or fewer if subnormal
  const long shift = std::max(diff, long{DBL_MIN_EXP}) - DBL_MANT_DIG - 2;  // NOLINT(runtime/int)
  mpz_class q, r, a;
  mpz_abs(a.get_mpz_t(), num);
  if (shift <= 0) {
    mpz_mul_2exp(a.get_mpz_t(), a.get_mpz_t(), static_cast<mp_bitcnt_t>(-shift));
    mpz_tdiv_qr(q.get_mpz_t(), r.get_mpz_t(), a.get_mpz_t(), den);
  } else {
    mpz_class b;
    mpz_mul_2exp(b.get_mpz_t(), den, static_cast<mp_bitcnt_t>(shift));
    mpz_tdiv_qr(q.get_mpz_t(), r.get_mpz_t(), a.get_mpz_t(), b.get_mpz_t());
  }
  std::uint64_t mantissa = 0;
  mpz_export(&mantissa, nullptr, -1, sizeof(mantissa), 0, 0, q.get_mpz_t());
  if (mpz_sgn(r.get_mpz_t()) != 0) mantissa |= 1;  // Sticky bit, so that inexact quotients are never ties

  // Round away the extra bits, at least 2, which the double cannot hold
  const long mantissa_bits = static_cast<long>(std::bit_width(mantissa));                // NOLINT(runtime/int)
  const long extra = std::max(mantissa_bits, long{DBL_MIN_EXP} - shift) - DBL_MANT_DIG;  // NOLINT(runtime/int)
  const std::uint64_t half = std::uint64_t{1} << (extra - 1);
  const std::uint64_t low = mantissa & ((half << 1) - 1);
  mantissa -= low;
  if (low > half || (low == half && (mantissa & (half << 1)) != 0)) mantissa += half << 1;

  // The conversion of the mantissa is exact, while ldexp produces an infinity on overflow
  const double result = std::ldexp(static_cast<double>(mantissa), static_cast<int>(shift));
  return negative ? -result : result;
}

/**
 * Convert a Rational to the nearest double, with ties to even, like `float(fractions.Fraction)`.
 * @param r Rational to convert
 * @return the double nearest to the value
 */
double to_float(const Rational& r) {
  if (!r.is_finite()) return static_cast<double>(r);
#if FLT_EVAL_METHOD == 0
  // Compact numerators and denominators are exact as doubles, and IEEE division rounds to nearest
  if (r.is_rat32()) return static_cast<double>(r.num()) / static_cast<double>(r.den());
#endif
  if (r.is_ratgmp()) return divide_to_double(r.gmp_num(), r.gmp_den());
  return divide_to_double(numerator(r).get_mpz_t(), denominator(r).get_mpz_t());
}

/**
 * Hash a Rational consistently with Python's numeric hash,
 * so that `hash(Rational(x)) == hash(x)` for any int, float or fractions.Fraction `x` with the same value.
 * @see https://docs.python.org/3/library/stdtypes.html#hashing-of-numeric-types
 * @param r Rational to hash
 * @return the hash value
 */
Py_hash_t py_hash(const Rational& r) {
  if (r.is_nan()) return 0;  // NaN is never equal to anything, so any value is consistent
  if (r.is_infinity()) return py_hash_inf;
  if (r.is_ninfinity()) return -py_hash_inf;

  Py_hash_t result;
  if (r.is_rat32() && r.den() == 1) {
    result = r.num();  // |num| < 2^30 < modulus
  } else if (r.is_rat32() ? py_hash_fast : py_hash_fast_gmp) {
    // Reduce |num| and den modulo the modulus, which is a prime. Compact values are already smaller than it
    std::uint64_t num_mod, den_mod;
    bool negative;
    if (r.is_rat32()) {
      negative = r.num() < 0;
      num_mod = static_cast<std::uint64_t>(negative ? -std::int64_t{r.num()} : std::int64_t{r.num()});
      den_mod = r.den();
    } else {
      negative = mpz_sgn(r.gmp_num()) < 0;
      const auto modulus = static_cast<unsigned long>(py_hash_modulus);  // NOLINT(runtime/int)
      num_mod = mpz_tdiv_ui(r.gmp_num(), modulus);                       // Remainder of |num|
      den_mod = mpz_tdiv_ui(r.gmp_den(), modulus);
    }
    const Py_hash_t h = den_mod == 0  // The denominator is a multiple of the modulus
                            ? py_hash_inf
                            : static_cast<Py_hash_t>(mul_mod(num_mod, hash_inverse(den_mod), py_hash_modulus));
    result = negative ? -h : h;
  } else {
    mpz_class modulus;
    mpz_import(modulus.get_mpz_t(), 1, -1, sizeof(py_hash_modulus), 0, 0, &py_hash_modulus);
    const mpz_class num = numerator(r);
    const mpz_class num_abs = abs(num);
    mpz_class den_inv;
    Py_hash_t h;
    if (mpz_invert(den_inv.get_mpz_t(), denominator(r).get_mpz_t(), modulus.get_mpz_t()) == 0) {
      h = py_hash_inf;  // The denominator is a multiple of the modulus
    } else {
      const mpz_class value = (num_abs % modulus) * den_inv % modulus;
      std::uint64_t v = 0;
      mpz_export(&v, nullptr, -1, sizeof(v), 0, 0, value.get_mpz_t());
      h = static_cast<Py_hash_t>(v);
    }
    result = num < 0 ? -h : h;
  }
  return result == -1 ? -2 : result;
}

/**
 * Compare two Rationals, raising a ValueError if any of them is NaN.
 * @param a first Rational
 * @param b second Rational
 * @return the result of `a.compare(b)`
 */
int checked_compare(const Rational& a, const Rational& b) {
  if (a.is_nan() || b.is_nan()) throw nb::value_error("cannot compare NaN");
  return a.compare(b);
}

/**
 * Adapt a binary operation on Rationals to take a Python int as its right operand, converted exactly.
 * Used for operators such as `__add__` and `__lt__`.
 * @param op binary operation, e.g., `std::plus<>{}`
 * @return a function computing `op(self, other)`
 */
template <class Op>
auto int_right(Op op) {
  return [op](const Rational& self, const nb::int_& other) { return op(self, rational_from_int(other)); };
}
/**
 * Adapt a binary operation on Rationals to take a Python int as its left operand, converted exactly.
 * Used for reflected operators such as `__radd__`.
 * @param op binary operation, e.g., `std::plus<>{}`
 * @return a function computing `op(other, self)`
 */
template <class Op>
auto int_left(Op op) {
  return [op](const Rational& self, const nb::int_& other) { return op(rational_from_int(other), self); };
}
/**
 * Adapt an in-place operation on Rationals to take a Python int as its right operand, converted exactly.
 * Used for operators such as `__iadd__`.
 * @param op in-place operation, e.g., `plus_assign`
 * @return a function computing `op(self, other)` and returning `self`
 */
template <class Op>
auto int_inplace(Op op) {
  return [op](Rational& self, const nb::int_& other) -> Rational& { return op(self, rational_from_int(other)); };
}

/**
 * The overload of `Rational::operator=` taking `Arg`.
 * `nb::overload_cast` cannot select it: it deduces the return type and class from the overload set,
 * which is impossible when the set contains a function template, such as the one for any integral type.
 * @tparam Arg type of the argument
 */
template <class Arg>
constexpr auto assign = static_cast<Rational& (Rational::*)(Arg)>(&Rational::operator=);

// In-place counterparts of std::plus, std::minus, std::multiplies and std::divides
constexpr auto plus_assign = [](Rational& a, const Rational& b) -> Rational& { return a += b; };
constexpr auto minus_assign = [](Rational& a, const Rational& b) -> Rational& { return a -= b; };
constexpr auto multiplies_assign = [](Rational& a, const Rational& b) -> Rational& { return a *= b; };
constexpr auto divides_assign = [](Rational& a, const Rational& b) -> Rational& { return a /= b; };

}  // namespace

NB_MODULE(_lightrat, m) {
  nb::exception<lightrat::errors::numerical_error> numerical_error(m, "numerical_error", PyExc_ArithmeticError);
  nb::exception<lightrat::errors::nan_error> nan_error(m, "nan_error", numerical_error);
  nb::exception<lightrat::errors::infinity_error> infinity_error(m, "infinity_error", numerical_error);
  nb::exception<lightrat::errors::conversion_error> conversion_error(m, "conversion_error", numerical_error);
  nb::exception<lightrat::errors::string_parsing_error> string_parsing_error(m, "string_parsing_error",
                                                                             PyExc_ValueError);
  numerical_error.attr("__doc__") = docstrings::numerical_error;
  nan_error.attr("__doc__") = docstrings::nan_error;
  infinity_error.attr("__doc__") = docstrings::infinity_error;
  conversion_error.attr("__doc__") = docstrings::conversion_error;
  string_parsing_error.attr("__doc__") = docstrings::string_parsing_error;

  const nb::object hash_info = nb::module_::import_("sys").attr("hash_info");
  py_hash_modulus = nb::cast<std::uint64_t>(hash_info.attr("modulus"));
  py_hash_inf = nb::cast<Py_hash_t>(hash_info.attr("inf"));
  py_hash_fast = py_hash_modulus == (std::uint64_t{1} << 61) - 1 || py_hash_modulus == (std::uint64_t{1} << 31) - 1;
  py_hash_fast_gmp = py_hash_fast && py_hash_modulus <= std::numeric_limits<unsigned long>::max();  // NOLINT

  auto RationalClass = nb::class_<Rational>(m, "Rational", R"doc(Exact rational number.

Small values are stored in a compact form, while larger ones fall back to GMP rationals.
Values are always kept in canonical form, and they support the special values infinity,
negative infinity and NaN, which behave like their floating-point counterparts.

Rationals can be mixed with ints, floats and strings in arithmetic and comparisons.
Ints and floats are converted exactly, so ``Rational(1, 3) != 1 / 3``.
The hash is consistent with Python's numeric types, so ``hash(Rational(1, 2)) == hash(0.5)``.

>>> Rational(1, 3) + Rational("3/4")
13/12
>>> Rational(1, 2) * 3
3/2
)doc");

  // Members that behave as in C++ share its documentation, while those specific to Python have their own
  RationalClass.def_static("infinity", &Rational::infinity, docstrings::Rational_infinity)
      .def_static("ninfinity", &Rational::ninfinity, docstrings::Rational_ninfinity)
      .def_static("nan", &Rational::nan, docstrings::Rational_nan)
      .def(nb::init<>(), "Construct the rational number 0.")
      // Python ints are converted exactly, whatever their size. Registered before the float overload
      .def(
          "__init__", [](Rational* self, const nb::int_& num) { new (self) Rational{rational_from_int(num)}; }, "num"_a,
          "Construct a Rational from an int of any size.")
      .def(
          "__init__",
          [](Rational* self, const nb::int_& num, const nb::int_& den) {
            new (self) Rational{rational_from_ints(num, den)};
          },
          "num"_a, "den"_a,
          R"doc(Construct the canonical form of ``num / den``.

The denominator may be negative. A zero denominator produces infinity, negative infinity or NaN,
depending on the sign of the numerator.

>>> Rational(6, -8)
-3/4)doc")
      .def(nb::init<double>(), "val"_a,
           R"doc(Construct a Rational from the exact value of a float.

>>> Rational(0.25)
1/4)doc")
      .def(nb::init<const Rational&>(), "rat"_a, "Construct a copy of another Rational.")
      .def(nb::init<const std::string&>(), "s"_a,
           R"doc(Construct a Rational from a string such as ``"3/4"``, ``"-42"``, ``"inf"`` or ``"-inf"``.

Decimal points, exponents and a leading ``+`` are not accepted: invalid strings produce NaN.

>>> Rational("6/8")
3/4)doc")
      // Arithmetic with Rationals
      .def(nb::self += nb::self, nb::rv_policy::none)
      .def(nb::self -= nb::self, nb::rv_policy::none)
      .def(nb::self *= nb::self, nb::rv_policy::none)
      .def(nb::self /= nb::self, nb::rv_policy::none)
      .def(nb::self + nb::self)
      .def(nb::self - nb::self)
      .def(nb::self * nb::self)
      .def(nb::self / nb::self)
      // Arithmetic with Python ints, converted exactly. Registered before the float overloads
      .def("__iadd__", int_inplace(plus_assign), nb::is_operator(), nb::rv_policy::none)
      .def("__isub__", int_inplace(minus_assign), nb::is_operator(), nb::rv_policy::none)
      .def("__imul__", int_inplace(multiplies_assign), nb::is_operator(), nb::rv_policy::none)
      .def("__itruediv__", int_inplace(divides_assign), nb::is_operator(), nb::rv_policy::none)
      .def("__add__", int_right(std::plus<>{}), nb::is_operator())
      .def("__sub__", int_right(std::minus<>{}), nb::is_operator())
      .def("__mul__", int_right(std::multiplies<>{}), nb::is_operator())
      .def("__truediv__", int_right(std::divides<>{}), nb::is_operator())
      .def("__radd__", int_left(std::plus<>{}), nb::is_operator())
      .def("__rsub__", int_left(std::minus<>{}), nb::is_operator())
      .def("__rmul__", int_left(std::multiplies<>{}), nb::is_operator())
      .def("__rtruediv__", int_left(std::divides<>{}), nb::is_operator())
      // Arithmetic with Python floats and strings
      .INPLACE_OVERLOADS(double())
      .INPLACE_OVERLOADS(std::string())
      .ARITHMETIC_OVERLOADS(double())
      .ARITHMETIC_OVERLOADS(std::string())
      // Comparisons with Rationals
      .def(nb::self == nb::self)
      .def(nb::self != nb::self)
      .def(nb::self <= nb::self)
      .def(nb::self < nb::self)
      .def(nb::self > nb::self)
      .def(nb::self >= nb::self)
      // Comparisons with Python ints, converted exactly. Python reflects them when the int is on the left
      .def("__eq__", int_right(std::equal_to<>{}), nb::is_operator())
      .def("__ne__", int_right(std::not_equal_to<>{}), nb::is_operator())
      .def("__lt__", int_right(std::less<>{}), nb::is_operator())
      .def("__le__", int_right(std::less_equal<>{}), nb::is_operator())
      .def("__gt__", int_right(std::greater<>{}), nb::is_operator())
      .def("__ge__", int_right(std::greater_equal<>{}), nb::is_operator())
      // Comparisons with Python floats and strings
      .COMPARE_OVERLOADS(double())
      .COMPARE_OVERLOADS(std::string())
      .def(-nb::self)
      .def(+nb::self)
      .def_prop_ro("is_zero", &Rational::is_zero, docstrings::Rational_is_zero)
      .def_prop_ro("is_nonzero", &Rational::is_nonzero, docstrings::Rational_is_nonzero)
      .def_prop_ro("is_pos", &Rational::is_pos, docstrings::Rational_is_pos)
      .def_prop_ro("is_nonneg", &Rational::is_nonneg, docstrings::Rational_is_nonneg)
      .def_prop_ro("is_neg", &Rational::is_neg, docstrings::Rational_is_neg)
      .def_prop_ro("is_nonpos", &Rational::is_nonpos, docstrings::Rational_is_nonpos)
      .def_prop_ro("is_one", &Rational::is_one, docstrings::Rational_is_one)
      .def_prop_ro("is_minus_one", &Rational::is_minus_one, docstrings::Rational_is_minus_one)
      .def_prop_ro("is_integer", &Rational::is_integer, docstrings::Rational_is_integer)
      .def_prop_ro("is_infinity", &Rational::is_infinity, docstrings::Rational_is_infinity)
      .def_prop_ro("is_ninfinity", &Rational::is_ninfinity, docstrings::Rational_is_ninfinity)
      .def_prop_ro("is_nan", &Rational::is_nan, docstrings::Rational_is_nan)
      .def_prop_ro("is_finite", &Rational::is_finite, docstrings::Rational_is_finite)
      .def_prop_ro("is_rat32", &Rational::is_rat32, docstrings::Rational_is_rat32)
      .def_prop_ro("is_ratgmp", &Rational::is_ratgmp, docstrings::Rational_is_ratgmp)
      .def_prop_ro(
          "num",
          [](const Rational& self) {
            if (!self.is_finite()) throw nb::value_error("a non-finite Rational has no numerator");
            return self.is_rat32() ? int_from_int64(self.num()) : int_from_mpz(self.gmp_num());
          },
          "Numerator of the canonical form of the value. Available for any finite value.")
      .def_prop_ro(
          "den",
          [](const Rational& self) {
            if (!self.is_finite()) throw nb::value_error("a non-finite Rational has no denominator");
            return self.is_rat32() ? int_from_int64(self.den()) : int_from_mpz(self.gmp_den());
          },
          "Denominator of the canonical form of the value, always positive. Available for any finite value.")
      .def_prop_ro("size", &Rational::size, docstrings::Rational_size)
      .def(
          "set",
          [](Rational& self, const nb::int_& num, const nb::int_& den) -> Rational& {
            return self = rational_from_ints(num, den);
          },
          "num"_a, "den"_a, nb::rv_policy::none,
          R"doc(Set the value in place and return the Rational itself.

It accepts the same arguments as the constructor.

>>> Rational().set(3, 4)
3/4)doc")
      .def(
          "set", [](Rational& self, const nb::int_& num) -> Rational& { return self = rational_from_int(num); },
          "num"_a, nb::rv_policy::none)
      .def("set", assign<double>, "val"_a, nb::rv_policy::none)
      .def("set", assign<const std::string&>, "s"_a, nb::rv_policy::none)
      .def("set", assign<const Rational&>, "rat"_a, nb::rv_policy::none)
      .def("set_infinity", &Rational::set_infinity, nb::rv_policy::none, docstrings::Rational_set_infinity)
      .def("set_ninfinity", &Rational::set_ninfinity, nb::rv_policy::none, docstrings::Rational_set_ninfinity)
      .def("set_nan", &Rational::set_nan, nb::rv_policy::none, docstrings::Rational_set_nan)
      .def("clear", &Rational::clear, docstrings::Rational_clear)
      .def("normalize", &Rational::normalize, docstrings::Rational_normalize)
      .def("set_one", &Rational::set_one, nb::rv_policy::none, docstrings::Rational_set_one)
      .def("set_minus_one", &Rational::set_minus_one, nb::rv_policy::none, docstrings::Rational_set_minus_one)
      .def("str", &Rational::str, docstrings::Rational_str)
      .def("compare", &checked_compare, "other"_a,
           R"doc(Compare the value with another Rational, int or float.

Return a negative number if the value is smaller, zero if they are equal and a positive number if it is larger.
Raise ValueError if either value is NaN.

>>> Rational(1, 2).compare(0.75) < 0
True)doc")
      .def("compare", int_right(checked_compare), "other"_a)
      .def(
          "compare", [](const Rational& self, const double o) { return checked_compare(self, Rational{o}); }, "other"_a)
      .def("swap", &Rational::swap, "r2"_a, docstrings::Rational_swap)
      .def("invert", &Rational::invert, nb::rv_policy::none, docstrings::Rational_invert)
      .def("negate", &Rational::negate, nb::rv_policy::none, docstrings::Rational_negate)
      .def("abs", &Rational::abs, nb::rv_policy::none, docstrings::Rational_abs)
      .def("inverted", &Rational::inverted, docstrings::Rational_inverted)
      .def("negated", &Rational::negated, docstrings::Rational_negated)
      .def("absed", &Rational::absed, docstrings::Rational_absed)
      .def("__hash__", &py_hash)
      .def("__abs__", &Rational::absed)
      .def("__floor__", [](const Rational& self) { return round_to_int(self, Rounding::Floor); })
      .def("__ceil__", [](const Rational& self) { return round_to_int(self, Rounding::Ceil); })
      .def("__trunc__", [](const Rational& self) { return round_to_int(self, Rounding::Trunc); })
      .def("__int__", [](const Rational& self) { return round_to_int(self, Rounding::Trunc); })
      .def("__len__", &Rational::size)
      .def("__bool__", [](const Rational& self) { return static_cast<bool>(self); })
      .def("__float__", &to_float)
      .def("__str__", &Rational::str)
      .def("__repr__", &Rational::str)
      .def("__getstate__", &Rational::str)
      .def("__setstate__", [](Rational& pet, const std::string& state) { new (&pet) Rational{state}; });

  m.doc() = LIGHTRAT_DESCRIPTION;
#ifdef LIGHTRAT_VERSION_STRING
  m.attr("__version__") = LIGHTRAT_VERSION_STRING;
  m.attr("__status_string__") = lightrat_status_string;
#else
#error "LIGHTRAT_VERSION_STRING is not defined"
#endif
}
