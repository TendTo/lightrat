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

#include <cstdint>
#include <functional>
#include <string>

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
 * Convert a Python int to a GMP integer, exactly.
 * Uses base 16, which is not subject to the limit Python imposes on the number of digits of int-to-str conversions.
 * @param value Python int
 * @return the GMP integer with the same value
 */
mpz_class mpz_from_int(const nb::handle value) {
  const nb::str hex = nb::steal<nb::str>(PyNumber_ToBase(value.ptr(), 16));
  if (!hex.is_valid()) throw nb::python_error();
  mpz_class z;
  // PyNumber_ToBase produces strings like "0x1f" or "-0x1f", which GMP understands with base 0
  if (z.set_str(hex.c_str(), 0) != 0) throw nb::value_error("cannot convert the integer to a Rational");
  return z;
}

/**
 * Convert a GMP integer to a Python int, exactly.
 * @param z GMP integer
 * @return the Python int with the same value
 */
nb::int_ int_from_mpz(const mpz_class& z) {
  PyObject* const obj = PyLong_FromString(z.get_str(16).c_str(), nullptr, 16);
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
  return rational_from_int(num) / rational_from_int(den);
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
  const mpz_class num = numerator(r), den = denominator(r);
  mpz_class q;
  switch (rounding) {
    case Rounding::Floor:
      mpz_fdiv_q(q.get_mpz_t(), num.get_mpz_t(), den.get_mpz_t());
      break;
    case Rounding::Ceil:
      mpz_cdiv_q(q.get_mpz_t(), num.get_mpz_t(), den.get_mpz_t());
      break;
    case Rounding::Trunc:
      mpz_tdiv_q(q.get_mpz_t(), num.get_mpz_t(), den.get_mpz_t());
      break;
  }
  return int_from_mpz(q);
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

  const nb::object hash_info = nb::module_::import_("sys").attr("hash_info");
  py_hash_modulus = nb::cast<std::uint64_t>(hash_info.attr("modulus"));
  py_hash_inf = nb::cast<Py_hash_t>(hash_info.attr("inf"));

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

  RationalClass.def_static("infinity", &Rational::infinity, "Return the positive infinity sentinel.")
      .def_static("ninfinity", &Rational::ninfinity, "Return the negative infinity sentinel.")
      .def_static("nan", &Rational::nan, "Return the NaN sentinel.")
      .def(nb::init<>(), "Construct the rational number 0.")
      // Python ints are converted exactly, whatever their size. Registered before the float overload
      .def(
          "__init__", [](Rational* self, const nb::int_& num) { new (self) Rational{rational_from_int(num)}; },
          "num"_a, "Construct a Rational from an int of any size.")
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
      .def_prop_ro("is_zero", &Rational::is_zero, "Whether the value is zero. NaN is neither zero nor non-zero.")
      .def_prop_ro("is_nonzero", &Rational::is_nonzero,
                   "Whether the value is non-zero. Infinities are non-zero, while NaN is neither zero nor non-zero.")
      .def_prop_ro("is_pos", &Rational::is_pos, "Whether the value is positive, including positive infinity.")
      .def_prop_ro("is_nonneg", &Rational::is_nonneg, "Whether the value is zero or positive.")
      .def_prop_ro("is_neg", &Rational::is_neg, "Whether the value is negative, including negative infinity.")
      .def_prop_ro("is_nonpos", &Rational::is_nonpos, "Whether the value is zero or negative.")
      .def_prop_ro("is_one", &Rational::is_one, "Whether the value is 1.")
      .def_prop_ro("is_minus_one", &Rational::is_minus_one, "Whether the value is -1.")
      .def_prop_ro("is_integer", &Rational::is_integer, "Whether the value is finite and its denominator is 1.")
      .def_prop_ro("is_infinity", &Rational::is_infinity, "Whether the value is positive infinity.")
      .def_prop_ro("is_ninfinity", &Rational::is_ninfinity, "Whether the value is negative infinity.")
      .def_prop_ro("is_nan", &Rational::is_nan, "Whether the value is NaN.")
      .def_prop_ro("is_finite", &Rational::is_finite, "Whether the value is neither an infinity nor NaN.")
      .def_prop_ro("is_rat32", &Rational::is_rat32, "Whether the value is stored in the compact representation.")
      .def_prop_ro("is_ratgmp", &Rational::is_ratgmp,
                   "Whether the value is stored as a GMP rational, because it does not fit in the compact "
                   "representation.")
      .def_prop_ro(
          "num",
          [](const Rational& self) {
            if (!self.is_finite()) throw nb::value_error("a non-finite Rational has no numerator");
            return int_from_mpz(numerator(self));
          },
          "Numerator of the canonical form of the value. Available for any finite value.")
      .def_prop_ro(
          "den",
          [](const Rational& self) {
            if (!self.is_finite()) throw nb::value_error("a non-finite Rational has no denominator");
            return int_from_mpz(denominator(self));
          },
          "Denominator of the canonical form of the value, always positive. Available for any finite value.")
      .def_prop_ro("size", &Rational::size,
                   "Memory used by the value in bytes, including the GMP rational and its digits, if any.")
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
      .def("set_infinity", &Rational::set_infinity, nb::rv_policy::none,
           "Set the value to positive infinity, in place.")
      .def("set_ninfinity", &Rational::set_ninfinity, nb::rv_policy::none,
           "Set the value to negative infinity, in place.")
      .def("set_nan", &Rational::set_nan, nb::rv_policy::none, "Set the value to NaN, in place.")
      .def("clear", &Rational::clear, "Set the value to 0, releasing any GMP rational.")
      .def("normalize", &Rational::normalize,
           "Move the value to the compact representation if it fits. It is never needed in Python.")
      .def("set_one", &Rational::set_one, nb::rv_policy::none, "Set the value to 1, in place.")
      .def("set_minus_one", &Rational::set_minus_one, nb::rv_policy::none, "Set the value to -1, in place.")
      .def("str", &Rational::str,
           "Return the canonical string representation, such as ``\"-3/4\"``, ``\"2\"`` or ``\"inf\"``.")
      .def("compare", &checked_compare, "other"_a,
           R"doc(Compare the value with another Rational, int or float.

Return a negative number if the value is smaller, zero if they are equal and a positive number if it is larger.
Raise ValueError if either value is NaN.

>>> Rational(1, 2).compare(0.75) < 0
True)doc")
      .def("compare", int_right(checked_compare), "other"_a)
      .def(
          "compare", [](const Rational& self, const double o) { return checked_compare(self, Rational{o}); },
          "other"_a)
      .def("swap", &Rational::swap, "other"_a, "Swap the values of two Rationals.")
      .def("invert", &Rational::invert, nb::rv_policy::none,
           "Replace the value with its reciprocal, in place. Unlike ``1 / x``, inverting 0, an infinity or NaN "
           "produces NaN.")
      .def("negate", &Rational::negate, nb::rv_policy::none, "Replace the value with its opposite, in place.")
      .def("abs", &Rational::abs, nb::rv_policy::none, "Replace the value with its absolute value, in place.")
      .def("inverted", &Rational::inverted,
           "Return the reciprocal of the value. Unlike ``1 / x``, inverting 0, an infinity or NaN produces NaN.")
      .def("negated", &Rational::negated, "Return the opposite of the value.")
      .def("absed", &Rational::absed, "Return the absolute value.")
      .def("__hash__", &py_hash)
      .def("__abs__", &Rational::absed)
      .def("__floor__", [](const Rational& self) { return round_to_int(self, Rounding::Floor); })
      .def("__ceil__", [](const Rational& self) { return round_to_int(self, Rounding::Ceil); })
      .def("__trunc__", [](const Rational& self) { return round_to_int(self, Rounding::Trunc); })
      .def("__int__", [](const Rational& self) { return round_to_int(self, Rounding::Trunc); })
      .def("__len__", &Rational::size)
      .def("__bool__", [](const Rational& self) { return static_cast<bool>(self); })
      .def("__float__", [](const Rational& self) { return static_cast<double>(self); })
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
