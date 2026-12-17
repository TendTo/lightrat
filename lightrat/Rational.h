/**
 * @author TendTo (https://github.com/TendTo)
 * @copyright 2026 lightrat
 * @licence Apache License 2.0
 * @file
 * Rational class.
 */
#pragma once

#include <gmpxx.h>

#include <cassert>
#include <concepts>
#include <cstdint>
#include <iosfwd>
#include <string>
#include <type_traits>
#include <utility>

#include "lightrat/concepts.h"
#include "lightrat/lightrat.h"

#ifndef LIGHTRAT_EXPLICIT_CONSTRUCTOR
#define LIGHTRAT_EXPLICIT_CONSTRUCTOR explicit
#endif
#ifndef LIGHTRAT_EXPLICIT_CAST
#define LIGHTRAT_EXPLICIT_CAST explicit
#endif

namespace lightrat {

namespace detail {
/** Integral types, other than `bool`, that fit in 64 bits. */
template <class T>
concept small_integer = std::integral<T> && !std::same_as<std::remove_cv_t<T>, bool> && (sizeof(T) <= 8);
/**
 * Check whether an integer is negative, without triggering warnings for unsigned types.
 * @param value integer to check
 * @return true if `value < 0`
 */
template <small_integer T>
constexpr bool is_negative(const T value) {
  if constexpr (std::is_signed_v<T>) {
    return value < 0;
  } else {
    return false;
  }
}
/**
 * Compute the absolute value of an integer as an unsigned 64-bit value.
 * It is well defined for the minimum value of signed types.
 * @param value integer
 * @return the absolute value of `value`
 */
template <small_integer T>
constexpr std::uint64_t magnitude(const T value) {
  if constexpr (std::is_signed_v<T>) {
    return value < 0 ? 0 - static_cast<std::uint64_t>(value) : static_cast<std::uint64_t>(value);
  } else {
    return static_cast<std::uint64_t>(value);
  }
}
/** 64-bit integer type with the same signedness as `T`. */
template <small_integer T>
using widened_t = std::conditional_t<std::is_signed_v<T>, std::int64_t, std::uint64_t>;
}  // namespace detail

/**
 * Rational number with a compact small-value representation.
 *
 * A Rational stores values in one 64-bit union. Values whose numerator and
 * denominator fit in the supported ranges (absolute values up to \f$2^{30} - 1\f$) are stored directly as a
 * signed 32-bit numerator and a positive 31-bit denominator. The denominator
 * is stored shifted left by one bit; the low bit is therefore available as a
 * representation tag. A tagged pointer is used for larger values, which are
 * stored as a canonical GMP `mpq_t` allocated from an internal object store.
 * The representation is canonical: every operation stores its result in the compact representation
 * whenever it fits, so two equal values always share the same representation and hash.
 *
 * The class owns the GMP value when the GMP representation is active. Copying
 * performs a deep copy and moving transfers ownership.
 *
 * The examples in this documentation assume `using Rational = lightrat::Rational<>;`.
 *
 * ### Special values
 *
 * Infinity, negative infinity and NaN behave like their IEEE 754 floating-point counterparts:
 * dividing a non-zero value by zero produces an infinity, `0/0`, `inf - inf` and `0 * inf` produce NaN,
 * any arithmetic involving NaN produces NaN, and any comparison involving NaN is false, except `!=`.
 * Disabling the corresponding template parameter turns each of these results into an exception,
 * which is useful when they can only be the result of a bug.
 *
 * ### Explicit conversions
 *
 * The class uses the macro `LIGHTRAT_EXPLICIT_CONSTRUCTOR` to control whether single-argument constructors
 * are marked as explicit.
 * If no value is provided, the constructors are marked as explicit to avoid accidental conversions.
 * If you want to allow implicit conversions, define `LIGHTRAT_EXPLICIT_CONSTRUCTOR` to be empty
 * before including this header.
 * The same applies to the conversion operators, which are controlled by the macro `LIGHTRAT_EXPLICIT_CAST`.
 * When building with Bazel, the flags `--@lightrat//tools:enable_explicit_constructor=False` and
 * `--@lightrat//tools:enable_explicit_cast=False` do the same.
 * @code
 * Rational r{3};                           // Always allowed
 * Rational s = 3;                          // Only allowed if LIGHTRAT_EXPLICIT_CONSTRUCTOR is empty
 * double d = static_cast<double>(r);       // Always allowed
 * double e = r;                            // Only allowed if LIGHTRAT_EXPLICIT_CAST is empty
 * @endcode
 *
 * ### Serialization
 *
 * The easiest way to serialize a Rational is to use the `str()` method,
 * which returns a string representation of the rational number.
 * Assuming the same template parameters are used, the string representation can then be used
 * to reconstruct the original Rational using the string constructor.
 * If the Rational is in the integer pair representation, it can also be serialized
 * as a pair of integers using the `num()` and `den()` methods
 * or copying the `lightrat_t` representation using the `operator*()`,
 * but this approach is less portable and more error-prone.
 *
 * @note
 * The compact representation with a GMP fallback is inspired by the
 * [OpenSMT FastRational implementation](https://verify.inf.usi.ch/opensmt),
 * originally credited there to David Monniaux and the Centre national de la recherche scientifique (CNRS),
 * and by the [Yices' GMP rational helpers](https://yices.csl.sri.com/), developed by SRI International,
 * which is also used in the GCD-aware arithmetic shortcuts.
 *
 * Basic arithmetic and comparison:
 * @code
 * #include <iostream>
 * #include <lightrat/lightrat.hpp>
 *
 * using Rational = lightrat::Rational<>;
 *
 * int main() {
 *   Rational a{1, 2};
 *   Rational b{"3/4"};
 *   Rational sum = a + b;  // 5/4
 *   sum *= 2;              // 5/2
 *   if (sum > 2) std::cout << sum << std::endl;  // 5/2
 * }
 * @endcode
 *
 * Infinity sentinels can be created and checked like any other Rational:
 * @code
 * Rational positive = Rational::infinity();
 * Rational negative = Rational::ninfinity();
 * assert(positive.is_infinity());
 * assert(negative.is_ninfinity());
 * @endcode
 *
 * Likewise, NaN sentinels can be created and checked like any other Rational:
 * @code
 * Rational nan = Rational::nan();
 * assert(nan.is_nan());
 * @endcode
 *
 * Variants without special values throw instead of producing them:
 * @code
 * using StrictRational = lightrat::Rational<false, false>;
 * try {
 *   StrictRational r = StrictRational{1} / StrictRational{0};
 * } catch (const lightrat::errors::infinity_error& e) {
 *   std::cerr << e.what() << std::endl;
 * }
 * @endcode
 * @tparam Infinity Whether to enable infinity sentinels.
 * If `false`, any operation that would produce an infinity sentinel will instead throw an `errors::infinity_error`.
 * @tparam NaN Whether to enable NaN sentinels.
 * If `false`, any operation that would produce a NaN sentinel will instead throw an `errors::nan_error`.
 * Moreover, constructing a Rational from a string which is not a valid number will throw an
 * `errors::string_parsing_error`.
 */
template <bool Infinity = true, bool NaN = true>
class Rational {
  static constexpr int IS_RAT32 = 0x0;   ///< Tag value for the compact numerator/denominator representation.
  static constexpr int IS_RATGMP = 0x1;  ///< Tag value OR-ed into a stored GMP pointer.

 public:
  /**
   * Construct an infinity sentinel value.
   * It is equivalent to
   * @code
   * Rational r;
   * r.set_infinity(); // +infinity
   * r.is_infinity(); // true
   * @endcode
   * @return The positive infinity sentinel.
   * @throw errors::infinity_error if infinity is not enabled.
   */
  static Rational infinity();
  /**
   * Construct a negative infinity sentinel value.
   * It is equivalent to
   * @code
   * Rational r;
   * r.set_ninfinity(); // -infinity
   * r.is_ninfinity(); // true
   * @endcode
   * @return The negative infinity sentinel.
   * @throw errors::infinity_error if infinity is not enabled.
   */
  static Rational ninfinity();
  /**
   * Construct a NaN sentinel value.
   * It is equivalent to
   * @code
   * Rational r;
   * r.set_nan(); // Not A Number
   * r.is_nan(); // true
   * @endcode
   * @return The NaN sentinel.
   * @throw errors::nan_error if NaN is not enabled.
   */
  static Rational nan();

  /**
   * Construct the rational number 0.
   * @code
   * Rational r; // 0/1
   * @endcode
   */
  Rational();
  /**
   * Construct a Rational from a C representation.
   * @code
   * lightrat_t rat;
   * lightrat_init(rat); // 0/1
   * Rational r{rat}; // 0/1
   * lightrat_clear(rat);
   * @endcode
   * The value is copied: `rat` still needs to be cleared with `lightrat_clear()`.
   * @pre `rat` must be initialized.
   * @param rat A C representation of a rational number.
   */
  LIGHTRAT_EXPLICIT_CONSTRUCTOR Rational(const lightrat_t rat);
  /**
   * Construct a Rational from a numerator and denominator.
   * If `den` is zero, the result is +infinity, -infinity or NaN depending on the sign of `num`.
   * @code
   * Rational r{std::int32_t{3}, std::uint32_t{4}}; // 3/4
   * @endcode
   * @param num The numerator.
   * @param den The denominator.
   * @throw errors::infinity_error if `den == 0`, `num != 0` and infinity is not enabled.
   * @throw errors::nan_error if `den == 0`, `num == 0` and NaN is not enabled.
   */
  Rational(std::int32_t num, std::uint32_t den);
  /**
   * Construct a Rational from a numerator and denominator.
   * If `den` is zero, the result is +infinity, -infinity or NaN depending on the sign of `num`.
   * @code
   * Rational r{std::int64_t{3}, std::uint64_t{4}}; // 3/4
   * @endcode
   * @param num The numerator.
   * @param den The denominator.
   * @throw errors::infinity_error if `den == 0`, `num != 0` and infinity is not enabled.
   * @throw errors::nan_error if `den == 0`, `num == 0` and NaN is not enabled.
   */
  Rational(std::int64_t num, std::uint64_t den);
  /**
   * Construct a Rational from a numerator and denominator of any integral type up to 64 bits.
   * Unlike the overloads taking an unsigned denominator, negative denominators are supported.
   * If `den` is zero, the result is +infinity, -infinity or NaN depending on the sign of `num`.
   * @code
   * Rational r{3, 4};    // 3/4
   * Rational s{3, -4};   // -3/4
   * Rational t{1LL, 2U}; // 1/2
   * @endcode
   * @param num The numerator.
   * @param den The denominator.
   * @throw errors::infinity_error if `den == 0`, `num != 0` and infinity is not enabled.
   * @throw errors::nan_error if `den == 0`, `num == 0` and NaN is not enabled.
   */
  template <detail::small_integer N, detail::small_integer D>
  Rational(const N num, const D den) : Rational{} {
    set(num, den);
  }
  /**
   * Construct a Rational from a string representation.
   * Depending on the template parameters `Infinity` and `NaN`, the string parsing will behave differently.
   *
   * ### `Infinity`
   *
   * If `Infinity` is enabled, the strings "inf", "-inf" will be accepted
   * as positive and negative infinity sentinels, respectively, and values of the form "num/0" will produce
   * either a positive or negative infinity sentinel, depending on the sign of `num`.
   * If `Infinity` is disabled, the strings "inf", "-inf" will not be considered valid.
   * Thus, they will return a NaN sentinel if `NaN` is enabled, or will throw an `errors::string_parsing_error`
   * otherwise. Values of the form "num/0", with `num != 0`, will throw an `errors::infinity_error`.
   *
   * ### `NaN`
   *
   * If `NaN` is enabled, any string that is not a valid rational number and "0/0" will return a NaN sentinel.
   * If `NaN` is disabled, any string that is not a valid rational number will throw an `errors::string_parsing_error`,
   * while "0/0" will throw an `errors::nan_error`.
   *
   * The accepted syntax is the one of GMP's `mpq_set_str` in base 10: an optional leading `-`,
   * followed by digits and optionally by `/` and the digits of the denominator.
   * Decimal points, exponents and a leading `+` are not accepted.
   * A negative denominator is accepted, and the result is canonicalized.
   * @code
   * Rational a{"3/4"};                                       // 3/4
   * Rational b{"6/-8"};                                      // -3/4
   * Rational c{"-42"};                                       // -42
   * Rational d{"12345678901234567891/9876543210987654321"};  // stored with GMP
   * Rational e{"-inf"};                                      // -infinity (if `Infinity` is enabled)
   * Rational f{"1/0"};                                       // +infinity (if `Infinity` is enabled)
   * Rational g{"0.5"};                                       // NaN (if `NaN` is enabled): decimals are not accepted
   * @endcode
   * @param str A string representation of a rational number.
   * @throw errors::string_parsing_error if `str` is not a valid rational number and NaN is not enabled.
   * @throw errors::infinity_error if `str` represents an infinity and infinity is not enabled.
   * @throw errors::nan_error if `str` is "0/0" and NaN is not enabled.
   */
  LIGHTRAT_EXPLICIT_CONSTRUCTOR Rational(const std::string& str);
  /** @copydoc Rational(const std::string&) */
  LIGHTRAT_EXPLICIT_CONSTRUCTOR Rational(const char* str);
  /**
   * Construct a Rational from an integer value.
   * @code
   * Rational a{42};   // 42
   * Rational b{-42};  // -42
   * @endcode
   * @param num An integer value.
   */
  LIGHTRAT_EXPLICIT_CONSTRUCTOR Rational(std::int32_t num);
  /**
   * Construct a Rational from a 64-bit integer value.
   * Values outside the compact range are stored with GMP.
   * @code
   * Rational r{std::int64_t{1} << 40};  // 1099511627776
   * @endcode
   * @param num An integer value.
   */
  LIGHTRAT_EXPLICIT_CONSTRUCTOR Rational(std::int64_t num);
  /**
   * Construct a Rational from an unsigned integer value.
   * @code
   * Rational r{42U};  // 42
   * @endcode
   * @param num An unsigned integer value.
   */
  LIGHTRAT_EXPLICIT_CONSTRUCTOR Rational(std::uint32_t num);
  /**
   * Construct a Rational from an unsigned 64-bit integer value.
   * @code
   * Rational r{std::numeric_limits<std::uint64_t>::max()};  // 18446744073709551615
   * @endcode
   * @param num An unsigned integer value.
   */
  LIGHTRAT_EXPLICIT_CONSTRUCTOR Rational(std::uint64_t num);
  /**
   * Construct a Rational from any other integral type up to 64 bits, such as `long long`, `short` or `char`.
   * @code
   * Rational r{42LL};   // 42
   * Rational s{-42LL};  // -42
   * @endcode
   * @param num An integer value.
   */
  template <detail::small_integer T>
    requires(!concepts::is_any_of<T, std::int32_t, std::int64_t, std::uint32_t, std::uint64_t>)
  LIGHTRAT_EXPLICIT_CONSTRUCTOR Rational(const T num) : Rational{static_cast<detail::widened_t<T>>(num)} {}
  /**
   * Construct a Rational from a double.
   * The conversion is exact, using GMP's [`mpq_set_d`](https://gmplib.org/manual/Rational-Conversions).
   * Infinite and NaN doubles produce the corresponding sentinels.
   * @code
   * Rational a{0.75};   // 3/4
   * Rational b{-42.0};  // -42
   * Rational c{0.1};    // 3602879701896397/36028797018963968, the exact value of the double closest to 0.1
   * @endcode
   * @note Since the conversion is exact, a double that only approximates a rational number,
   * such as `0.1`, produces a Rational with a large denominator. Use the string or integer constructors instead
   * when the intended value is known.
   * @param d A double value.
   * @throw errors::infinity_error if `d` is infinite and infinity is not enabled.
   * @throw errors::nan_error if `d` is NaN and NaN is not enabled.
   */
  LIGHTRAT_EXPLICIT_CONSTRUCTOR Rational(double d);
  /**
   * Construct a Rational from a GMP rational value.
   * @code
   * mpq_t q;
   * mpq_init(q);
   * mpq_set_str(q, "6/8", 10);
   * mpq_canonicalize(q); // Rational assumes the GMP rational is canonicalized!
   * Rational r{q}; // 3/4
   * mpq_clear(q);
   * @endcode
   * @note The value is copied: the Rational does NOT take ownership of the GMP rational.
   * @pre `q` must be initialized and canonicalized.
   * @param q A GMP rational value.
   */
  LIGHTRAT_EXPLICIT_CONSTRUCTOR Rational(const mpq_t q);
  /**
   * Construct a Rational from a GMP integer value.
   * @code
   * mpz_t z;
   * mpz_init(z);
   * mpz_set_str(z, "42", 10);
   * Rational r{z}; // 42/1
   * mpz_clear(z);
   * @endcode
   * @note The value is copied: the Rational does NOT take ownership of the GMP integer.
   * @pre `z` must be initialized.
   * @param z A GMP integer value.
   */
  LIGHTRAT_EXPLICIT_CONSTRUCTOR Rational(const mpz_t z);
  /**
   * Construct a Rational from GMP numerator and denominator values.
   * The result is canonicalized, and the denominator may be negative.
   * If `den` is zero, the result is +infinity, -infinity or NaN depending on the sign of `num`.
   * @code
   * mpz_t num, den;
   * mpz_init(num);
   * mpz_init(den);
   * mpz_set_str(num, "3", 10);
   * mpz_set_str(den, "4", 10);
   * Rational r{num, den}; // 3/4
   * mpz_clear(num);
   * mpz_clear(den);
   * @endcode
   * @note The values are copied: the Rational does NOT take ownership of the GMP values.
   * @pre `num` and `den` must be initialized.
   * @param num A GMP integer numerator value.
   * @param den A GMP integer denominator value.
   * @throw errors::infinity_error if `den == 0`, `num != 0` and infinity is not enabled.
   * @throw errors::nan_error if `den == 0`, `num == 0` and NaN is not enabled.
   */
  Rational(const mpz_t num, const mpz_t den);
  /**
   * Construct a Rational from a GMP rational value.
   * @code
   * mpq_class q{3, 4};
   * Rational r{q}; // 3/4
   * @endcode
   * @pre `q` must be canonicalized.
   * @param q A GMP rational value.
   */
  LIGHTRAT_EXPLICIT_CONSTRUCTOR Rational(const mpq_class& q);
  /**
   * Construct a Rational from a GMP integer value.
   * @code
   * mpz_class z{42};
   * Rational r{z}; // 42/1
   * @endcode
   * @param z A GMP integer value.
   */
  LIGHTRAT_EXPLICIT_CONSTRUCTOR Rational(const mpz_class& z);
  /**
   * Construct a Rational from GMP numerator and denominator values.
   * The result is canonicalized, and the denominator may be negative.
   * If `den` is zero, the result is +infinity, -infinity or NaN depending on the sign of `num`.
   * @code
   * mpz_class num{6};
   * mpz_class den{-8};
   * Rational r{num, den}; // -3/4
   * @endcode
   * @param num A GMP integer numerator value.
   * @param den A GMP integer denominator value.
   * @throw errors::infinity_error if `den == 0`, `num != 0` and infinity is not enabled.
   * @throw errors::nan_error if `den == 0`, `num == 0` and NaN is not enabled.
   */
  Rational(const mpz_class& num, const mpz_class& den);
  /**
   * Copy-construct a Rational from another Rational.
   * @code
   * Rational r1{3, 4};
   * Rational r2{r1}; // 3/4
   * @endcode
   * @param r2 Another Rational value.
   */
  Rational(const Rational& r2);
  /**
   * Move-construct a Rational from another Rational.
   * The moved-from Rational is left with the value 0/1.
   * @code
   * Rational r1{3, 4};
   * Rational r2{std::move(r1)}; // 3/4, r1 is now 0/1
   * @endcode
   * @param r2 Another Rational value.
   */
  Rational(Rational&& r2) noexcept;

  /**
   * Assign the value of a C representation, copying it.
   * @pre `rat` must be initialized.
   * @param rat A C representation of a rational number.
   * @return A reference to the updated Rational.
   */
  Rational& operator=(const lightrat_t rat);
  /**
   * Assign the value represented by a string.
   * It follows the same rules as the string constructor, see Rational(const std::string&).
   * If an exception is thrown, the value of the Rational is left unchanged.
   * @code
   * Rational r;
   * r = "-6/8";  // -3/4
   * @endcode
   * @param str A string representation of a rational number.
   * @return A reference to the updated Rational.
   * @throw errors::string_parsing_error if `str` is not a valid rational number and NaN is not enabled.
   * @throw errors::infinity_error if `str` represents an infinity and infinity is not enabled.
   * @throw errors::nan_error if `str` is "0/0" and NaN is not enabled.
   */
  Rational& operator=(const std::string& str);
  /** @copydoc operator=(const std::string&) */
  Rational& operator=(const char* str);
  /**
   * Assign an integer value.
   * @code
   * Rational r;
   * r = 42;  // 42
   * @endcode
   * @param num An integer value.
   * @return A reference to the updated Rational.
   */
  Rational& operator=(std::int32_t num);
  /** @copydoc operator=(std::int32_t) */
  Rational& operator=(std::int64_t num);
  /** @copydoc operator=(std::int32_t) */
  Rational& operator=(std::uint32_t num);
  /** @copydoc operator=(std::int32_t) */
  Rational& operator=(std::uint64_t num);
  /**
   * Assign a value of any other integral type up to 64 bits, such as `long long`, `short` or `char`.
   * @code
   * Rational r;
   * r = 42LL;  // 42
   * @endcode
   * @param num An integer value.
   * @return A reference to the updated Rational.
   */
  template <detail::small_integer T>
    requires(!concepts::is_any_of<T, std::int32_t, std::int64_t, std::uint32_t, std::uint64_t>)
  Rational& operator=(const T num) {
    return *this = static_cast<detail::widened_t<T>>(num);
  }
  /**
   * Assign the exact value of a double.
   * It follows the same rules as the double constructor, see Rational(double).
   * @code
   * Rational r;
   * r = 0.25;  // 1/4
   * @endcode
   * @param d A double value.
   * @return A reference to the updated Rational.
   * @throw errors::infinity_error if `d` is infinite and infinity is not enabled.
   * @throw errors::nan_error if `d` is NaN and NaN is not enabled.
   */
  Rational& operator=(double d);
  /**
   * Assign the value of a GMP rational, copying it.
   * @pre `q` must be initialized and canonicalized.
   * @param q A GMP rational value.
   * @return A reference to the updated Rational.
   */
  Rational& operator=(const mpq_t q);
  /**
   * Assign the value of a GMP integer, copying it.
   * @pre `z` must be initialized.
   * @param z A GMP integer value.
   * @return A reference to the updated Rational.
   */
  Rational& operator=(const mpz_t z);
  /**
   * Assign the value of a GMP integer.
   * @code
   * Rational r;
   * r = mpz_class{"12345678901234567890"};  // stored with GMP
   * @endcode
   * @param z A GMP integer value.
   * @return A reference to the updated Rational.
   */
  Rational& operator=(const mpz_class& z);
  /**
   * Assign the value of a GMP rational.
   * @code
   * Rational r;
   * r = mpq_class{3, 4};  // 3/4
   * @endcode
   * @pre `q` must be canonicalized.
   * @param q A GMP rational value.
   * @return A reference to the updated Rational.
   */
  Rational& operator=(const mpq_class& q);
  /**
   * Copy-assign the value of another Rational.
   * If both values use the GMP representation, the existing GMP value is reused.
   * @param r2 Another Rational value.
   * @return A reference to the updated Rational.
   */
  Rational& operator=(const Rational& r2);
  /**
   * Move-assign a Rational from another Rational.
   * The two values are swapped, so the moved-from Rational is given the old value of the moved-to Rational.
   * @code
   * Rational a{1}, b{2};
   * a = std::move(b);  // a is 2, b is 1
   * @endcode
   * @param r2 Another Rational value.
   * @return A reference to the updated Rational.
   */
  Rational& operator=(Rational&& r2) noexcept;

  /**
   * Add `r2` to the value.
   * Adding opposite infinities produces NaN, and any operation involving NaN produces NaN.
   * @code
   * Rational r{1, 2};
   * r += Rational{1, 3};  // 5/6
   * @endcode
   * @param r2 Another Rational value.
   * @return A reference to the updated Rational.
   * @throw errors::nan_error if the result is NaN and NaN is not enabled.
   */
  Rational& operator+=(const Rational& r2);
  /**
   * Subtract `r2` from the value.
   * Subtracting an infinity from itself produces NaN, and any operation involving NaN produces NaN.
   * @code
   * Rational r{1, 2};
   * r -= Rational{1, 3};  // 1/6
   * @endcode
   * @param r2 Another Rational value.
   * @return A reference to the updated Rational.
   * @throw errors::nan_error if the result is NaN and NaN is not enabled.
   */
  Rational& operator-=(const Rational& r2);
  /**
   * Multiply the value by `r2`.
   * Multiplying zero by an infinity produces NaN, and any operation involving NaN produces NaN.
   * @code
   * Rational r{1, 2};
   * r *= Rational{2, 3};  // 1/3
   * @endcode
   * @param r2 Another Rational value.
   * @return A reference to the updated Rational.
   * @throw errors::nan_error if the result is NaN and NaN is not enabled.
   */
  Rational& operator*=(const Rational& r2);
  /**
   * Divide the value by `r2`.
   * Dividing a non-zero value by zero produces an infinity with the sign of the value,
   * dividing a finite value by an infinity produces zero,
   * while `0/0`, dividing an infinity by an infinity and any operation involving NaN produce NaN.
   * @code
   * Rational r{1, 2};
   * r /= Rational{2, 3};  // 3/4
   * r /= Rational{0};     // +infinity
   * @endcode
   * @param r2 Another Rational value.
   * @return A reference to the updated Rational.
   * @throw errors::infinity_error if the result is an infinity and infinity is not enabled.
   * @throw errors::nan_error if the result is NaN and NaN is not enabled.
   */
  Rational& operator/=(const Rational& r2);
  /**
   * Add a value convertible to Rational, such as an integer, a double, a string or a GMP value.
   * @code
   * Rational r{1, 2};
   * r += 1;  // 3/2
   * @endcode
   * @param r2 A value convertible to Rational.
   * @return A reference to the updated Rational.
   * @see operator+=(const Rational&)
   */
  template <concepts::is_not<Rational> V>
  Rational& operator+=(V&& r2) {
    return *this += Rational{std::forward<V>(r2)};
  }
  /**
   * Subtract a value convertible to Rational, such as an integer, a double, a string or a GMP value.
   * @code
   * Rational r{1, 2};
   * r -= 1;  // -1/2
   * @endcode
   * @param r2 A value convertible to Rational.
   * @return A reference to the updated Rational.
   * @see operator-=(const Rational&)
   */
  template <concepts::is_not<Rational> V>
  Rational& operator-=(V&& r2) {
    return *this -= Rational{std::forward<V>(r2)};
  }
  /**
   * Multiply by a value convertible to Rational, such as an integer, a double, a string or a GMP value.
   * @code
   * Rational r{1, 2};
   * r *= 4;  // 2
   * @endcode
   * @param r2 A value convertible to Rational.
   * @return A reference to the updated Rational.
   * @see operator*=(const Rational&)
   */
  template <concepts::is_not<Rational> V>
  Rational& operator*=(V&& r2) {
    return *this *= Rational{std::forward<V>(r2)};
  }
  /**
   * Divide by a value convertible to Rational, such as an integer, a double, a string or a GMP value.
   * @code
   * Rational r{1, 2};
   * r /= 4;  // 1/8
   * @endcode
   * @param r2 A value convertible to Rational.
   * @return A reference to the updated Rational.
   * @see operator/=(const Rational&)
   */
  template <concepts::is_not<Rational> V>
  Rational& operator/=(V&& r2) {
    return *this /= Rational{std::forward<V>(r2)};
  }

  /**
   * Compute the sum of the value and `r2`.
   * Special values follow the same rules as operator+=(const Rational&).
   * @code
   * Rational r = Rational{1, 2} + Rational{1, 3};  // 5/6
   * @endcode
   * @param r2 Another Rational value.
   * @return The sum.
   */
  Rational operator+(const Rational& r2) const { return Rational(*this) += r2; }
  /**
   * Compute the difference of the value and `r2`.
   * Special values follow the same rules as operator-=(const Rational&).
   * @code
   * Rational r = Rational{1, 2} - Rational{1, 3};  // 1/6
   * @endcode
   * @param r2 Another Rational value.
   * @return The difference.
   */
  Rational operator-(const Rational& r2) const { return Rational(*this) -= r2; }
  /**
   * Compute the product of the value and `r2`.
   * Special values follow the same rules as operator*=(const Rational&).
   * @code
   * Rational r = Rational{1, 2} * Rational{2, 3};  // 1/3
   * @endcode
   * @param r2 Another Rational value.
   * @return The product.
   */
  Rational operator*(const Rational& r2) const { return Rational(*this) *= r2; }
  /**
   * Compute the quotient of the value and `r2`.
   * Special values follow the same rules as operator/=(const Rational&).
   * @code
   * Rational r = Rational{1, 2} / Rational{2, 3};  // 3/4
   * @endcode
   * @param r2 Another Rational value.
   * @return The quotient.
   */
  Rational operator/(const Rational& r2) const { return Rational(*this) /= r2; }
  /**
   * Compute the sum of the value and a value convertible to Rational.
   * @code
   * Rational r = Rational{1, 2} + 1;  // 3/2
   * @endcode
   * @param r2 A value convertible to Rational, such as an integer, a double, a string or a GMP value.
   * @return The sum.
   */
  template <concepts::is_not<Rational> V>
  Rational operator+(V&& r2) const {
    return *this + Rational{std::forward<V>(r2)};
  }
  /**
   * Compute the difference of the value and a value convertible to Rational.
   * @code
   * Rational r = Rational{1, 2} - 1;  // -1/2
   * @endcode
   * @param r2 A value convertible to Rational, such as an integer, a double, a string or a GMP value.
   * @return The difference.
   */
  template <concepts::is_not<Rational> V>
  Rational operator-(V&& r2) const {
    return *this - Rational{std::forward<V>(r2)};
  }
  /**
   * Compute the product of the value and a value convertible to Rational.
   * @code
   * Rational r = Rational{1, 2} * 4;  // 2
   * @endcode
   * @param r2 A value convertible to Rational, such as an integer, a double, a string or a GMP value.
   * @return The product.
   */
  template <concepts::is_not<Rational> V>
  Rational operator*(V&& r2) const {
    return *this * Rational{std::forward<V>(r2)};
  }
  /**
   * Compute the quotient of the value and a value convertible to Rational.
   * @code
   * Rational r = Rational{1, 2} / 4;  // 1/8
   * @endcode
   * @param r2 A value convertible to Rational, such as an integer, a double, a string or a GMP value.
   * @return The quotient.
   */
  template <concepts::is_not<Rational> V>
  Rational operator/(V&& r2) const {
    return *this / Rational{std::forward<V>(r2)};
  }

  /**
   * Check whether the value is equal to `r2`.
   * As with floating-point numbers, NaN is not equal to any value, including itself.
   * The operator `!=` is derived from this one, so `nan != nan` is true.
   * @code
   * bool equal = Rational{2, 4} == Rational{1, 2};  // true
   * @endcode
   * @param r2 Another Rational value.
   * @return true if the two values are equal.
   * @return false if they differ or either of them is NaN.
   */
  bool operator==(const Rational& r2) const;
  /**
   * Check whether the value is less than `r2`.
   * As with floating-point numbers, any comparison involving NaN is false.
   * @code
   * bool less = Rational{1, 3} < Rational{1, 2};  // true
   * @endcode
   * @param r2 Another Rational value.
   * @return true if the value is less than `r2`.
   * @return false otherwise, or if either of them is NaN.
   */
  bool operator<(const Rational& r2) const;
  /**
   * Check whether the value is greater than `r2`.
   * As with floating-point numbers, any comparison involving NaN is false.
   * @code
   * bool result = Rational{1, 2} > Rational{1, 3};  // true
   * @endcode
   * @param r2 Another Rational value.
   * @return true if the value is greater than `r2`.
   * @return false otherwise, or if either of them is NaN.
   */
  bool operator>(const Rational& r2) const;
  /**
   * Check whether the value is less than or equal to `r2`.
   * As with floating-point numbers, any comparison involving NaN is false.
   * @code
   * bool result = Rational{1, 2} <= Rational{2, 4};  // true
   * @endcode
   * @param r2 Another Rational value.
   * @return true if the value is less than or equal to `r2`.
   * @return false otherwise, or if either of them is NaN.
   */
  bool operator<=(const Rational& r2) const;
  /**
   * Check whether the value is greater than or equal to `r2`.
   * As with floating-point numbers, any comparison involving NaN is false.
   * @code
   * bool result = Rational::infinity() >= Rational{1, 2};  // true
   * @endcode
   * @param r2 Another Rational value.
   * @return true if the value is greater than or equal to `r2`.
   * @return false otherwise, or if either of them is NaN.
   */
  bool operator>=(const Rational& r2) const;
  /**
   * Compare the value with a GMP rational.
   * Comparisons involving NaN are false, except `!=`.
   * @pre `r2` must be initialized and canonicalized.
   * @param r2 A GMP rational value.
   * @return The result of the comparison.
   */
  bool operator==(const mpq_t r2) const;
  /** @copydoc operator==(const mpq_t) const */
  bool operator<(const mpq_t r2) const;
  /** @copydoc operator==(const mpq_t) const */
  bool operator>(const mpq_t r2) const;
  /** @copydoc operator==(const mpq_t) const */
  bool operator<=(const mpq_t r2) const;
  /** @copydoc operator==(const mpq_t) const */
  bool operator>=(const mpq_t r2) const;
  /**
   * Compare the value with a GMP rational.
   * Comparisons involving NaN are false, except `!=`.
   * @code
   * bool equal = Rational{3, 4} == mpq_class{3, 4};  // true
   * @endcode
   * @pre `r2` must be canonicalized.
   * @param r2 A GMP rational value.
   * @return The result of the comparison.
   */
  bool operator==(const mpq_class& r2) const { return *this == r2.get_mpq_t(); }
  /** @copydoc operator==(const mpq_class&) const */
  bool operator<(const mpq_class& r2) const { return *this < r2.get_mpq_t(); }
  /** @copydoc operator==(const mpq_class&) const */
  bool operator>(const mpq_class& r2) const { return *this > r2.get_mpq_t(); }
  /** @copydoc operator==(const mpq_class&) const */
  bool operator<=(const mpq_class& r2) const { return *this <= r2.get_mpq_t(); }
  /** @copydoc operator==(const mpq_class&) const */
  bool operator>=(const mpq_class& r2) const { return *this >= r2.get_mpq_t(); }
  /**
   * Compare the value with a value convertible to Rational, such as an integer, a double or a string.
   * The other value is converted exactly before comparing.
   * Comparisons involving NaN are false, except `!=`.
   * @code
   * bool equal = Rational{1, 4} == 0.25;  // true
   * bool less = Rational{1, 3} < 1;       // true
   * @endcode
   * @param r2 A value convertible to Rational.
   * @return The result of the comparison.
   */
  template <concepts::is_not<Rational> V>
  bool operator==(V&& r2) const {
    return *this == Rational{std::forward<V>(r2)};
  }
  /** @copydoc operator==(V&&) const */
  template <concepts::is_not<Rational> V>
  bool operator<(V&& r2) const {
    return *this < Rational{std::forward<V>(r2)};
  }
  /** @copydoc operator==(V&&) const */
  template <concepts::is_not<Rational> V>
  bool operator>(V&& r2) const {
    return *this > Rational{std::forward<V>(r2)};
  }
  /** @copydoc operator==(V&&) const */
  template <concepts::is_not<Rational> V>
  bool operator<=(V&& r2) const {
    return *this <= Rational{std::forward<V>(r2)};
  }
  /** @copydoc operator==(V&&) const */
  template <concepts::is_not<Rational> V>
  bool operator>=(V&& r2) const {
    return *this >= Rational{std::forward<V>(r2)};
  }

  /** @checker{zero, value, NaN is neither zero nor non-zero.
   * @code bool zero = Rational{0}.is_zero(); // true @endcode} */
  [[nodiscard]] bool is_zero() const {
    return is_ratgmp() ? mpq_sgn(get_gmp()) == 0 : u.s.num == 0 && (!NaN || u.s.den != 0);
  }
  /** @checker{non-zero, value, Infinities are non-zero\, while NaN is neither zero nor non-zero.
   * @code bool nonzero = Rational{1}.is_nonzero(); // true @endcode} */
  [[nodiscard]] bool is_nonzero() const { return is_ratgmp() ? mpq_sgn(get_gmp()) != 0 : u.s.num != 0; }
  /** @checker{positive, value, Positive infinity is positive\, while NaN is neither positive nor negative.
   * @code bool positive = Rational{1}.is_pos(); // true @endcode} */
  [[nodiscard]] bool is_pos() const { return is_ratgmp() ? mpq_sgn(get_gmp()) > 0 : u.s.num > 0; }
  /** @checker{non-negative, value, NaN is not non-negative.
   * @code bool nonnegative = Rational{0}.is_nonneg(); // true @endcode} */
  [[nodiscard]] bool is_nonneg() const {
    return is_ratgmp() ? mpq_sgn(get_gmp()) >= 0 : NaN ? u.s.num > 0 || (u.s.num >= 0 && u.s.den != 0) : u.s.num >= 0;
  }
  /** @checker{negative, value, Negative infinity is negative\, while NaN is neither positive nor negative.
   * @code bool negative = Rational{-1}.is_neg(); // true @endcode} */
  [[nodiscard]] bool is_neg() const { return is_ratgmp() ? mpq_sgn(get_gmp()) < 0 : u.s.num < 0; }
  /** @checker{non-positive, value, NaN is not non-positive.
   * @code bool nonpositive = Rational{0}.is_nonpos(); // true @endcode} */
  [[nodiscard]] bool is_nonpos() const {
    return is_ratgmp() ? mpq_sgn(get_gmp()) <= 0 : NaN ? u.s.num < 0 || (u.s.num <= 0 && u.s.den != 0) : u.s.num <= 0;
  }
  /** @checker{1, value, @code bool one = Rational{1}.is_one(); // true @endcode} */
  [[nodiscard]] bool is_one() const;
  /** @checker{-1, value, @code bool minus_one = Rational{-1}.is_minus_one(); // true @endcode} */
  [[nodiscard]] bool is_minus_one() const;
  /** @checker{an integer, value, This corresponds to checking that the value is finite and its denominator is 1.
   * @code bool integer = Rational{4\, 2}.is_integer(); // true @endcode} */
  [[nodiscard]] bool is_integer() const;
  /** @checker{positive infinity, value, Internally\, the sentinel is stored as the compact pair `1/0`.
   * @code bool infinity = Rational::infinity().is_infinity(); // true @endcode} */
  [[nodiscard]] bool is_infinity() const;
  /** @checker{negative infinity, value, Internally\, the sentinel is stored as the compact pair `-1/0`.
   * @code bool ninfinity = Rational::ninfinity().is_ninfinity(); // true @endcode} */
  [[nodiscard]] bool is_ninfinity() const;
  /** @checker{NaN, value, Internally\, the sentinel is stored as the compact pair `0/0`.
   * @code bool nan = Rational::nan().is_nan(); // true @endcode} */
  [[nodiscard]] bool is_nan() const;
  /** @checker{finite, value, A value is finite if it is neither an infinity nor NaN.
   * @code bool finite = Rational{1}.is_finite(); // true @endcode} */
  [[nodiscard]] bool is_finite() const { return !is_infinity() && !is_ninfinity() && !is_nan(); }
  /**
   * @getter{total size in bytes, rational value,
   * If the Rational is stored in the cheap integer pair representation\,
   * this returns the size of the Rational object itself.
   * If the rational is stored in the GMP representation\,
   * this returns the size of the Rational object plus the size of the GMP rational\,
   * computed as the size of the `mpq_t` struct plus the size of the limbs currently in use
   * by the numerator and denominator.
   * Memory reserved by GMP but not in use and the bookkeeping of the internal object store are not included.
   * @code
   * Rational r{3\, 4};
   * std::size_t size = r.size(); // size of the Rational object itself
   * Rational r2{"12345678901234567891/9876543210987654321"};
   * std::size_t size2 = r2.size(); // size of the Rational object plus the size of the GMP rational and its limbs
   * @endcode}
   */
  [[nodiscard]] std::size_t size() const;
  /**
   * Return the additive inverse of the value.
   * @code
   * Rational opposite = -Rational{3, 4}; // -3/4
   * @endcode
   * @return A new Rational with the additive inverse of the value.
   */
  Rational operator-() const;
  /**
   * Return a copy of the value.
   * @code
   * Rational opposite = +Rational{3, 4}; // 3/4
   * @endcode
   * @return A new Rational with the same value.
   */
  Rational operator+() const;

  /**
   * Releases any GMP payload and resets the value to zero.
   * @code
   * {
   *   Rational r{"12345678901234567890/1"};
   * } // r is destroyed here and the GMP struct is released.
   * @endcode
   */
  ~Rational();

  /**
   * Swap the value with another Rational.
   * @code
   * Rational a{1, 2}, b{3, 4};
   * a.swap(b); // a is 3/4, b is 1/2
   * @endcode
   * @param r2 Another Rational value.
   */
  void swap(Rational& r2) noexcept { std::swap(u, r2.u); }

  /**
   * Set the value to the rational number represented by the numerator and denominator.
   * @code
   * Rational r;
   * r.set(std::int32_t{6}, std::uint32_t{8}); // 3/4
   * @endcode
   * If `den` is zero, the value is set to +infinity, -infinity or NaN depending on the sign of `num`.
   * @param num The numerator.
   * @param den The denominator.
   * @return A reference to the updated Rational.
   * @throw errors::infinity_error if `den == 0`, `num != 0` and infinity is not enabled.
   * @throw errors::nan_error if `den == 0`, `num == 0` and NaN is not enabled.
   */
  Rational& set(std::int32_t num, std::uint32_t den);
  /**
   * Set the value to the rational number represented by the numerator and denominator.
   * @code
   * Rational r;
   * r.set(std::int64_t{3}, std::uint64_t{4}); // 3/4
   * @endcode
   * If `den` is zero, the value is set to +infinity, -infinity or NaN depending on the sign of `num`.
   * @param num The numerator.
   * @param den The denominator.
   * @return A reference to the updated Rational.
   * @throw errors::infinity_error if `den == 0`, `num != 0` and infinity is not enabled.
   * @throw errors::nan_error if `den == 0`, `num == 0` and NaN is not enabled.
   */
  Rational& set(std::int64_t num, std::uint64_t den);
  /**
   * Set the value to the rational number represented by the numerator and denominator.
   * @code
   * mpz_class num{3}, den{4};
   * Rational r;
   * r.set(num.get_mpz_t(), den.get_mpz_t()); // 3/4
   * @endcode
   * If `den` is zero, the value is set to +infinity, -infinity or NaN depending on the sign of `num`.
   * @param num The numerator.
   * @param den The denominator.
   * @return A reference to the updated Rational.
   * @throw errors::infinity_error if `den == 0`, `num != 0` and infinity is not enabled.
   * @throw errors::nan_error if `den == 0`, `num == 0` and NaN is not enabled.
   */
  Rational& set(const mpz_t num, const mpz_t den);
  /**
   * Set the value to the rational number represented by the numerator and denominator.
   * @code
   * mpz_class num{3}, den{4};
   * Rational r;
   * r.set(num, den); // 3/4
   * @endcode
   * If `den` is zero, the value is set to +infinity, -infinity or NaN depending on the sign of `num`.
   * @param num The numerator.
   * @param den The denominator.
   * @return A reference to the updated Rational.
   * @throw errors::infinity_error if `den == 0`, `num != 0` and infinity is not enabled.
   * @throw errors::nan_error if `den == 0`, `num == 0` and NaN is not enabled.
   */
  Rational& set(const mpz_class& num, const mpz_class& den);
  /**
   * Set the value to the rational number represented by the numerator and denominator,
   * both of any integral type up to 64 bits.
   * Unlike the overloads taking an unsigned denominator, negative denominators are supported.
   * @code
   * Rational r;
   * r.set(3, -4); // -3/4
   * @endcode
   * If `den` is zero, the value is set to +infinity, -infinity or NaN depending on the sign of `num`.
   * @param num The numerator.
   * @param den The denominator.
   * @return A reference to the updated Rational.
   * @throw errors::infinity_error if `den == 0`, `num != 0` and infinity is not enabled.
   * @throw errors::nan_error if `den == 0`, `num == 0` and NaN is not enabled.
   */
  template <detail::small_integer N, detail::small_integer D>
  Rational& set(const N num, const D den) {
    return set_magnitude(detail::is_negative(num), detail::magnitude(num), detail::is_negative(den),
                         detail::magnitude(den));
  }
  /**
   * Set the value of the Rational to the infinity sentinel.
   * @code
   * Rational r;
   * r.set_infinity(); // +infinity
   * @endcode
   * @return A reference to the updated Rational.
   * @throw errors::infinity_error if infinity support is disabled.
   */
  Rational& set_infinity();
  /**
   * Set the value of the Rational to the negative infinity sentinel.
   * @code
   * Rational r;
   * r.set_ninfinity(); // -infinity
   * @endcode
   * @return A reference to the updated Rational.
   * @throw errors::infinity_error if infinity support is disabled.
   */
  Rational& set_ninfinity();
  /**
   * Set the value of the Rational to the NaN sentinel.
   * @code
   * Rational r;
   * r.set_nan(); // Not A Number
   * @endcode
   * @return A reference to the updated Rational.
   * @throw errors::nan_error if NaN support is disabled.
   */
  Rational& set_nan();

  /**
   * Release any GMP payload and reset the value to zero.
   * @code
   * Rational r{3, 4};
   * r.clear(); // 0/1
   * @endcode
   */
  void clear();
  /**
   * Convert a GMP value to the compact integer pair representation when it fits.
   * There is usually no need to call this function explicitly,
   * as the Rational class will automatically use the compact representation when possible.
   * It is only needed after the GMP value has been modified directly through `get_gmp()`.
   * @code
   * Rational r{"12345678901234567890"};
   * mpq_set_si(r.get_gmp(), 3, 4);  // the value is 3/4, but it is still stored with GMP
   * r.normalize();                  // 3/4, stored in the compact representation
   * @endcode
   */
  void normalize();

  /**
   * Set the value to 1/1.
   * @code
   * Rational r;
   * r.set_one(); // 1/1
   * @endcode
   * @return A reference to the updated Rational.
   */
  Rational& set_one() {
    clear();
    unchecked_set(1, 1);
    return *this;
  }
  /**
   * Set the value to -1/1.
   * @code
   * Rational r;
   * r.set_minus_one(); // -1/1
   * @endcode
   * @return A reference to the updated Rational.
   */
  Rational& set_minus_one() {
    clear();
    unchecked_set(-1, 1);
    return *this;
  }

  /**
   * @checker{stored in the compact integer pair representation, value,
   * Special values are always stored in the compact representation.
   * @code bool compact = Rational{"1/2"}.is_rat32(); // true @endcode}
   */
  [[nodiscard]] bool is_rat32() const { return (u.p.gmp & IS_RATGMP) != IS_RATGMP; }
  /**
   * @checker{stored in the GMP representation, value,
   * This happens when the numerator or the denominator has absolute value greater than \f$2^{30} - 1\f$.
   * @code bool using_gmp = Rational{"12345678901234567890/1"}.is_ratgmp(); // true @endcode}
   */
  [[nodiscard]] bool is_ratgmp() const { return (u.p.gmp & IS_RATGMP) == IS_RATGMP; }
  /**
   * @getter{mpq GMP representation, rational value,
   * It is possible\, but discouraged\, to alter the value of the GMP representation
   * by operating on the return value of this function.
   * If you do\, the value must stay finite and canonical\, and you must call `normalize()` afterwards\,
   * so that the value goes back to the compact representation if it fits.
   * The pointer is owned by the Rational\, and it is invalidated when the value is changed or destroyed.
   * @code
   * Rational r{"12345678901234567890/1"};
   * mpq_ptr q = r.get_gmp();
   * @endcode
   * @pre `is_ratgmp()`}
   */
  [[nodiscard]] mpq_ptr get_gmp() const {
    assert(is_ratgmp());
    return reinterpret_cast<mpq_ptr>(u.p.gmp ^ IS_RATGMP);
  }
  /**
   * @getter{mpz GMP representation of the numerator, rational value,
   * @code
   * Rational r{"12345678901234567890/1"};
   * mpz_srcptr n = r.gmp_num(); // 12345678901234567890
   * @endcode
   * @pre `is_ratgmp()`}
   */
  [[nodiscard]] mpz_srcptr gmp_num() const {
    assert(is_ratgmp());
    return mpq_numref(get_gmp());
  }
  /**
   * @getter{mpz GMP representation of the denominator, rational value,
   * @code
   * Rational r{"1/9876543210987654321"};
   * mpz_srcptr d = r.gmp_den(); // 9876543210987654321
   * @endcode
   * @pre `is_ratgmp()`}
   */
  [[nodiscard]] mpz_srcptr gmp_den() const {
    assert(is_ratgmp());
    return mpq_denref(get_gmp());
  }
  /**
   * @getter{integer representation of the numerator, rational value,
   * @code
   * std::int32_t n = Rational{3\, 4}.num(); // 3
   * @endcode
   * @pre `is_rat32() && is_finite()`}
   */
  [[nodiscard]] std::int32_t num() const {
    assert(is_rat32() && is_finite());
    return u.s.num;
  }
  /**
   * @getter{integer representation of the denominator, rational value,
   * @code
   * std::uint32_t d = Rational{3\, 4}.den(); // 4
   * @endcode
   * @pre `is_rat32() && is_finite()`}
   */
  [[nodiscard]] std::uint32_t den() const {
    assert(is_rat32() && is_finite());
    return u.s.den >> 1;
  }
  /**
   * @getter{pointer to the internal representation, rational value,
   * @code
   * Rational r{3\, 4};
   * const lightrat_u* data = r.data();
   * @endcode}
   */
  [[nodiscard]] const lightrat_u* data() const { return &u; }
  /**
   * @getter{reference to the internal representation, rational value,
   * @code
   * Rational r{3\, 4};
   * const lightrat_u& data = *r;
   * @endcode}
   */
  [[nodiscard]] const lightrat_u& operator*() const { return u; }

  /**
   * Convert the value to a double, rounding towards zero if it is not exactly representable.
   * NaN and infinity sentinels are converted to the corresponding double values.
   * @code
   * double d = static_cast<double>(Rational{1, 4});  // 0.25
   * @endcode
   */
  LIGHTRAT_EXPLICIT_CAST operator double() const;
  /**
   * Convert the value to a GMP rational.
   * @code
   * mpq_class q = static_cast<mpq_class>(Rational{3, 4});  // 3/4
   * @endcode
   * @throw errors::conversion_error if the value is not finite.
   */
  LIGHTRAT_EXPLICIT_CAST operator mpq_class() const;
  /**
   * Convert the value to a long double.
   * Values in the compact representation are converted with long double precision,
   * while values in the GMP representation are converted with double precision.
   * NaN and infinity sentinels are converted to the corresponding long double values.
   * @code
   * long double d = static_cast<long double>(Rational{1, 3});  // 0.333...
   * @endcode
   */
  LIGHTRAT_EXPLICIT_CAST operator long double() const;
  /**
   * Convert the value to an integer, truncating towards zero.
   * The conversion is exact, even for values stored with GMP.
   * @code
   * auto i = static_cast<std::int32_t>(Rational{-7, 2});  // -3
   * auto u = static_cast<std::uint32_t>(Rational{-1});    // throws errors::conversion_error
   * @endcode
   * @throw errors::conversion_error if the value is not finite or the truncated value does not fit in the type.
   */
  LIGHTRAT_EXPLICIT_CAST operator std::int32_t() const;
  /**
   * Convert the value to `std::uint32_t`, truncating towards zero, like the `std::int32_t` conversion.
   * @throw errors::conversion_error if the value is not finite or the truncated value does not fit in the type.
   */
  LIGHTRAT_EXPLICIT_CAST operator std::uint32_t() const;
  /**
   * Convert the value to `std::int64_t`, truncating towards zero, like the `std::int32_t` conversion.
   * @throw errors::conversion_error if the value is not finite or the truncated value does not fit in the type.
   */
  LIGHTRAT_EXPLICIT_CAST operator std::int64_t() const;
  /**
   * Convert the value to `std::uint64_t`, truncating towards zero, like the `std::int32_t` conversion.
   * @throw errors::conversion_error if the value is not finite or the truncated value does not fit in the type.
   */
  LIGHTRAT_EXPLICIT_CAST operator std::uint64_t() const;
  /**
   * Check whether the value is non-zero.
   * @code
   * if (Rational{1, 2}) std::cout << "non-zero" << std::endl;
   * @endcode
   * @note Unlike floating-point numbers, a NaN Rational converts to `false`.
   */
  LIGHTRAT_EXPLICIT_CAST operator bool() const { return is_nonzero(); }

  /**
   * @getter{string representation, rational value,
   * The representation is canonical\, and it can be parsed back by the string constructor.
   * Integers are printed without denominator\, while the special values are printed as `inf`\, `-inf` and `nan`.
   * @code
   * std::string a = Rational{3\, 4}.str();     // "3/4"
   * std::string b = Rational{4\, 2}.str();     // "2"
   * std::string c = Rational::nan().str();    // "nan"
   * @endcode}
   */
  [[nodiscard]] std::string str() const;

  /**
   * Compare with another Rational.
   * It will return a negative value if `*this < r2`, zero if `*this == r2`, and a positive value if `*this > r2`.
   * @code
   * int result = Rational{1, 2}.compare(Rational{3, 4}); // negative
   * @endcode
   * @pre Neither `*this` nor `r2` is NaN. Use the comparison operators to compare values that may be NaN.
   * @param r2 Another Rational value.
   * @return 0 if the two values are equal.
   * @return < 0 if `*this < r2`.
   * @return > 0 if `*this > r2`.
   */
  [[nodiscard]] int compare(const Rational& r2) const;
  /**
   * Compare with a GMP rational value.
   * It will return a negative value if `*this < q`, zero if `*this == q`, and a positive value if `*this > q`.
   * @code
   * mpq_class q{3, 4};
   * int result = Rational{1, 2}.compare(q.get_mpq_t()); // negative
   * @endcode
   * @pre `*this` is not NaN.
   * @pre `q` must be initialized and canonicalized.
   * @param q A GMP rational value.
   * @return 0 if the two values are equal.
   * @return < 0 if `*this < q`.
   * @return > 0 if `*this > q`.
   */
  [[nodiscard]] int compare(const mpq_t q) const;
  /**
   * Compare with a GMP rational value.
   * It will return a negative value if `*this < q`, zero if `*this == q`, and a positive value if `*this > q`.
   * @code
   * mpq_class q{3, 4};
   * int result = Rational{1, 2}.compare(q); // negative
   * @endcode
   * @pre `*this` is not NaN.
   * @pre `q` must be canonicalized.
   * @param q A GMP rational value.
   * @return 0 if the two values are equal.
   * @return < 0 if `*this < q`.
   * @return > 0 if `*this > q`.
   */
  [[nodiscard]] int compare(const mpq_class& q) const { return compare(q.get_mpq_t()); }
  /**
   * Compare with a value convertible to Rational, such as an integer, a double or a string.
   * @code
   * int result = Rational{1, 2}.compare(0.75); // negative
   * @endcode
   * @pre Neither `*this` nor `r2` is NaN.
   * @param r2 A value convertible to Rational.
   * @return 0 if the two values are equal.
   * @return < 0 if `*this < r2`.
   * @return > 0 if `*this > r2`.
   */
  template <concepts::is_not<Rational> V>
  [[nodiscard]] int compare(V&& r2) const {
    return compare(Rational{std::forward<V>(r2)});
  }

  /**
   * Compute the hash of this Rational.
   * The hash is computed based on whether the Rational is in the integer pair representation or the GMP representation.
   * - In the integer pair representation, the hash is computed by interweaving the numerator and denominator
   * (32-bits each) into a single 64-bit value, alternating bits from both numbers
   * to avoid giving too much weight to either.
   * If `std::size_t` is 64 bits wide, all hashes computed this way uniquely identify the Rational.
   * Since the representation is canonical, equal values always have the same hash.
   * - In the GMP representation, the hash is computed by hashing the numerator and denominator separately
   * and combining the two hashes using a simple mixing function.
   *
   * The `std::hash` specialization uses this method, so Rationals can be used in unordered containers.
   * @code
   * std::size_t h = Rational{3, 4}.hash();
   * std::unordered_set<Rational> set{Rational{1, 2}, Rational{2, 4}};  // contains one element
   * @endcode
   * @see https://stackoverflow.com/a/39490836
   * @see https://chromium.googlesource.com/chromium/src/base/+/e0998c057ffcbb6a47f867fe7e760856a8a88bc3/hash.h
   * @see
   * https://github.com/usi-verification-and-security/opensmt/blob/15b42c6f339679a4547d3cc9955547e7ca03505c/src/common/numbers/FastRational.h#L271
   * @return A hash value for this Rational.
   */
  [[nodiscard]] std::size_t hash() const noexcept;

  /**
   * Update the value with its reciprocal.
   * @code
   * Rational r{3, 4};
   * r.invert(); // 4/3
   * @endcode
   * @note Unlike `1 / r`, which produces infinity for zero and zero for infinity,
   * inverting zero, infinity or NaN produces NaN.
   * @return A reference to the updated Rational.
   * @throw errors::nan_error if the value is zero or not finite and NaN is not enabled.
   */
  Rational& invert();
  /**
   * Update the value with its additive inverse.
   * Infinities change sign, while NaN stays NaN.
   * @code
   * Rational r{3, 4};
   * r.negate(); // -3/4
   * @endcode
   * @return A reference to the updated Rational.
   */
  Rational& negate();
  /**
   * Update the value with its absolute value.
   * If the value is already non-negative, nothing is done.
   * @code
   * Rational r{-3, 4};
   * r.abs(); // 3/4
   * @endcode
   * @return A reference to the updated Rational.
   */
  Rational& abs();

  /**
   * Return the reciprocal of the value, leaving the value unchanged.
   * @code
   * Rational r{3, 4};
   * Rational inverse = r.inverted(); // 4/3, r is still 3/4
   * @endcode
   * @note Unlike `1 / r`, which produces infinity for zero and zero for infinity,
   * inverting zero, infinity or NaN produces NaN.
   * @return A new Rational with the reciprocal of the current value.
   * @throw errors::nan_error if the value is zero or not finite and NaN is not enabled.
   */
  [[nodiscard]] Rational inverted() const { return Rational(*this).invert(); }
  /**
   * Return the additive inverse of the value, leaving the value unchanged.
   * @code
   * Rational r{3, 4};
   * Rational opposite = r.negated(); // -3/4, r is still 3/4
   * @endcode
   * @return A new Rational with the additive inverse of the current value.
   */
  [[nodiscard]] Rational negated() const { return Rational(*this).negate(); }
  /**
   * Return the absolute value of the value, leaving the value unchanged.
   * @code
   * Rational r{-3, 4};
   * Rational absolute = r.absed(); // 3/4, r is still -3/4
   * @endcode
   * @return A new Rational with the absolute value of the current value.
   */
  [[nodiscard]] Rational absed() const { return Rational(*this).abs(); }

 private:
  /**
   * Set the value to a numerator and denominator without checking for zero denominators or normalizing.
   * @pre `den != 0`.
   * @post `is_rat32() && is_finite()`.
   * @param num The numerator.
   * @param den The denominator.
   */
  void unchecked_set(std::int32_t num, std::uint32_t den);
  /**
   * Store the pointer to a GMP value allocated from the object store, taking ownership of it.
   * No value is copied: the Rational will return `q` to the store when it no longer needs it.
   * @pre `is_rat32()`, so that no GMP value is leaked.
   * @pre `q` must have been returned by `MpqStore::alloc()`.
   * @post `is_ratgmp()`.
   * @param q A GMP rational value.
   */
  void unchecked_set(mpq_ptr q);
  /**
   * Set the value to the rational number with the given signs and magnitudes of numerator and denominator.
   * Used by the templated `set()` to support integers of any type and sign.
   * @param num_negative whether the numerator is negative
   * @param num_abs absolute value of the numerator
   * @param den_negative whether the denominator is negative
   * @param den_abs absolute value of the denominator
   * @return A reference to the updated Rational.
   */
  Rational& set_magnitude(bool num_negative, std::uint64_t num_abs, bool den_negative, std::uint64_t den_abs);
  /**
   * Convert the value to the integral type `T`, truncating towards zero.
   * @tparam T integral type to convert to
   * @return the truncated value
   * @throw errors::conversion_error if the value is not finite or the truncated value does not fit in `T`.
   */
  template <class T>
  T to_integer() const;
  /**
   * Ensure that the current value is in the GMP representation, allocating a new GMP value if necessary.
   * @note The new GMP value is initialized and thus ready for use, but it is not set to any specific value.
   * @post `is_ratgmp()`.
   * @return A pointer to the GMP value.
   */
  mpq_ptr ensure_gmp();
  /**
   * Convert the current value to a mpq_t GMP representation if it is not already in that representation.
   * After this call, `is_ratgmp()` will be true.
   * @pre `is_finite() && is_rat32()`.
   * @post `is_ratgmp()`.
   */
  void convert_to_gmp();
  /**
   * Sanity check to ensure that there are no NaN values in the operation.
   * This includes both the current Rational and `r2`.
   * @param r2 Another Rational value.
   * @return true if either `*this` or `r2` is NaN
   * @return false if both `*this` and `r2` are not NaN
   */
  bool nan_in_op(const Rational& r2) const;

  /**
   * Internal 64-bit representation.
   * When the low tag bit is zero, `u.s` contains a signed 32-bit numerator
   * and a positive 31-bit denominator stored as `den << 1`.
   * When the low tag bit is one, `u.p.gmp` contains an object-store pointer OR-ed with `IS_RATGMP`,
   * and the pointed-to object is a GMP `mpq_t`.
   * The pointer is aligned, so its low bit is available for this tag.
   */
  lightrat_u u;
};

/**
 * Add a Rational to a value convertible to Rational, such as an integer, a double or a string.
 * @code
 * Rational r = 1 + Rational{1, 2};  // 3/2
 * @endcode
 * @param o A value convertible to Rational.
 * @param r A Rational value.
 * @return The sum `o + r`.
 */
template <bool Infinity, bool NaN, concepts::is_not<Rational<Infinity, NaN>> V>
Rational<Infinity, NaN> operator+(V&& o, const Rational<Infinity, NaN>& r) {
  return r + std::forward<V>(o);
}
/**
 * Subtract a Rational from a value convertible to Rational, such as an integer, a double or a string.
 * @code
 * Rational r = 1 - Rational{1, 2};  // 1/2
 * @endcode
 * @param o A value convertible to Rational.
 * @param r A Rational value.
 * @return The difference `o - r`.
 */
template <bool Infinity, bool NaN, concepts::is_not<Rational<Infinity, NaN>> V>
Rational<Infinity, NaN> operator-(V&& o, const Rational<Infinity, NaN>& r) {
  return -(r - std::forward<V>(o));
}
/**
 * Multiply a value convertible to Rational, such as an integer, a double or a string, by a Rational.
 * @code
 * Rational r = 4 * Rational{1, 2};  // 2
 * @endcode
 * @param o A value convertible to Rational.
 * @param r A Rational value.
 * @return The product `o * r`.
 */
template <bool Infinity, bool NaN, concepts::is_not<Rational<Infinity, NaN>> V>
Rational<Infinity, NaN> operator*(V&& o, const Rational<Infinity, NaN>& r) {
  return r * std::forward<V>(o);
}
/**
 * Divide a value convertible to Rational, such as an integer, a double or a string, by a Rational.
 * @code
 * Rational r = 1 / Rational{2, 3};  // 3/2
 * @endcode
 * @param o A value convertible to Rational.
 * @param r A Rational value.
 * @return The quotient `o / r`.
 */
template <bool Infinity, bool NaN, concepts::is_not<Rational<Infinity, NaN>> V>
Rational<Infinity, NaN> operator/(V&& o, const Rational<Infinity, NaN>& r) {
  return Rational<Infinity, NaN>{std::forward<V>(o)} / r;
}

/**
 * Compare a value convertible to Rational, such as an integer, a double or a string, with a Rational.
 * Comparisons involving NaN are false.
 * @code
 * bool less = 0 < Rational{1, 2};  // true
 * @endcode
 * @param o A value convertible to Rational.
 * @param r A Rational value.
 * @return The result of the comparison.
 */
template <bool Infinity, bool NaN, concepts::is_not<Rational<Infinity, NaN>> V>
bool operator<(V&& o, const Rational<Infinity, NaN>& r) {
  return r > std::forward<V>(o);
}
/** @copydoc operator<(V&&, const Rational<Infinity, NaN>&) */
template <bool Infinity, bool NaN, concepts::is_not<Rational<Infinity, NaN>> V>
bool operator<=(V&& o, const Rational<Infinity, NaN>& r) {
  return r >= std::forward<V>(o);
}
/** @copydoc operator<(V&&, const Rational<Infinity, NaN>&) */
template <bool Infinity, bool NaN, concepts::is_not<Rational<Infinity, NaN>> V>
bool operator>(V&& o, const Rational<Infinity, NaN>& r) {
  return r < std::forward<V>(o);
}
/** @copydoc operator<(V&&, const Rational<Infinity, NaN>&) */
template <bool Infinity, bool NaN, concepts::is_not<Rational<Infinity, NaN>> V>
bool operator>=(V&& o, const Rational<Infinity, NaN>& r) {
  return r <= std::forward<V>(o);
}

/**
 * Print the string representation of a Rational, as returned by Rational::str().
 * @code
 * std::cout << Rational{3, 4} << std::endl;  // 3/4
 * @endcode
 * @param os output stream
 * @param r Rational to print
 * @return the output stream
 */
template <bool Infinity, bool NaN>
std::ostream& operator<<(std::ostream& os, const Rational<Infinity, NaN>& r);
}  // namespace lightrat

/**
 * Hash specialization for lightrat::Rational, which uses lightrat::Rational::hash().
 * @code
 * std::unordered_map<lightrat::Rational<>, std::string> names{{lightrat::Rational<>{1, 2}, "half"}};
 * @endcode
 * @tparam Infinity Whether the Rational supports infinity values.
 * @tparam NaN Whether the Rational supports NaN values.
 */
template <bool Infinity, bool NaN>
struct std::hash<lightrat::Rational<Infinity, NaN>> {
  std::size_t operator()(const lightrat::Rational<Infinity, NaN>& rat) const noexcept { return rat.hash(); }
};
