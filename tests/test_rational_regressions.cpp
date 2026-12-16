/**
 * @author TendTo (https://github.com/TendTo)
 * @copyright 2026 lightrat
 * @licence Apache-2.0 license
 * @file
 * Regression tests for bugs found during code review.
 * Most tests are typed, so that they run for every combination of the `Infinity` and `NaN` template parameters.
 */
#include <gmpxx.h>
#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstdint>
#include <functional>
#include <limits>
#include <string>
#include <type_traits>
#include <unordered_set>
#include <vector>

#include "lightrat/Rational.h"
#include "lightrat/errors.h"
#include "lightrat/hash.h"
#include "lightrat/lightrat.h"

using lightrat::errors::conversion_error;
using lightrat::errors::infinity_error;
using lightrat::errors::nan_error;
using lightrat::errors::string_parsing_error;

namespace {

/** Largest absolute value of the numerator and denominator of the compact representation. */
constexpr std::int64_t max_compact = (std::int64_t{1} << 30) - 1;

/**
 * Check whether a canonical GMP rational fits in the compact representation.
 * @param q canonical GMP rational
 * @return true if both numerator and denominator have absolute value at most `max_compact`
 */
bool fits_compact(const mpq_class& q) {
  const mpz_class limit{static_cast<long>(max_compact)};  // NOLINT(runtime/int)
  return abs(q.get_num()) <= limit && q.get_den() <= limit;
}

/**
 * Build a canonical GMP rational from a string.
 * @param str string representation of the rational
 * @return the canonical GMP rational
 */
mpq_class mpq(const char* str) {
  mpq_class q{str};
  q.canonicalize();
  return q;
}

/**
 * Values spanning both representations, including values just inside and just outside the compact range.
 * @return a list of canonical GMP rationals
 */
std::vector<mpq_class> sample_values() {
  return {mpq("0"),
          mpq("1"),
          mpq("-1"),
          mpq("1/2"),
          mpq("-7/3"),
          mpq("1073741823"),   // 2^30 - 1, largest compact numerator
          mpq("1073741824"),   // 2^30, smallest GMP numerator
          mpq("-1073741823"),  // smallest compact numerator
          mpq("-1073741824"),
          mpq("1/1073741823"),  // largest compact denominator
          mpq("1/1073741824"),
          mpq("1099511627776"),  // 2^40
          mpq("-1099511627776"),
          mpq("1099511627777/3"),
          mpq("3/1099511627777"),
          mpq("12345678901234567890/9876543210987654321"),
          mpq("-12345678901234567890/9876543210987654321")};
}

template <class R>
class TestRationalRegressions : public ::testing::Test {};

using RationalTypes = ::testing::Types<lightrat::Rational<true, true>, lightrat::Rational<true, false>,
                                       lightrat::Rational<false, true>, lightrat::Rational<false, false>>;

/** Readable names for the typed tests. */
class RationalTypeNames {
 public:
  template <class T>
  static std::string GetName(int) {
    if constexpr (std::is_same_v<T, lightrat::Rational<true, true>>) return "InfNaN";
    if constexpr (std::is_same_v<T, lightrat::Rational<true, false>>) return "Inf";
    if constexpr (std::is_same_v<T, lightrat::Rational<false, true>>) return "NaN";
    return "None";
  }
};

}  // namespace

TYPED_TEST_SUITE(TestRationalRegressions, RationalTypes, RationalTypeNames);

// Results of GMP arithmetic that fit in the compact representation used to stay in GMP form,
// which made equal values have different hashes.
TYPED_TEST(TestRationalRegressions, ArithmeticResultsAreCanonical) {
  using R = TypeParam;
  const auto values = sample_values();
  for (const mpq_class& a : values) {
    for (const mpq_class& b : values) {
      const R ra{a}, rb{b};
      std::vector<std::pair<R, mpq_class>> results{{ra + rb, a + b}, {ra - rb, a - b}, {ra * rb, a * b}};
      if (b != 0) results.emplace_back(ra / rb, a / b);
      for (const auto& [result, expected] : results) {
        const R canonical{expected};
        ASSERT_EQ(static_cast<mpq_class>(result), expected) << a << " op " << b;
        EXPECT_EQ(result.is_rat32(), fits_compact(expected)) << a << " op " << b << " = " << expected;
        EXPECT_EQ(result, canonical);
        EXPECT_EQ(result.hash(), canonical.hash()) << a << " op " << b << " = " << expected;
      }
    }
  }
}

TYPED_TEST(TestRationalRegressions, EqualValuesHaveEqualHashes) {
  using R = TypeParam;
  const R big{std::int64_t{1} << 40};
  R a = big;
  a -= big;
  a += R{1};
  EXPECT_TRUE(a.is_rat32());
  const std::unordered_set<R> set{R{1}};
  EXPECT_EQ(set.count(a), 1u);

  R m{1 << 20};
  m *= R{1 << 20};
  EXPECT_TRUE(m.is_ratgmp());
  m /= R{1 << 20};
  EXPECT_TRUE(m.is_rat32());
  EXPECT_EQ(m.hash(), R{1 << 20}.hash());

  R d{"12345678901234567890"};
  d /= R{"12345678901234567890"};
  EXPECT_TRUE(d.is_rat32());
  EXPECT_TRUE(d.is_one());
}

// Negative numerators used to be sign-extended before interleaving their bits, causing many collisions.
TYPED_TEST(TestRationalRegressions, NoHashCollisionsForNegativeNumerators) {
  using R = TypeParam;
  if constexpr (sizeof(std::size_t) == sizeof(std::uint64_t)) {
    EXPECT_NE(R{-65536}.hash(), R{-131072}.hash());
    EXPECT_NE((R{-1, 3}.hash()), (R{-65537, 3}.hash()));
    std::unordered_set<std::size_t> hashes;
    for (std::int32_t num = -200000; num <= 200000; num += 7) {
      for (std::int32_t den : {1, 2, 3, 65537}) {
        const R r{num, den};
        if (r.den() != static_cast<std::uint32_t>(den)) continue;  // Skip values that are not canonical
        EXPECT_TRUE(hashes.insert(r.hash()).second) << "collision for " << r;
      }
    }
  }
}

TEST(TestRationalHash, HashIntPairIsInjectiveOnSample) {
  if constexpr (sizeof(std::size_t) == sizeof(std::uint64_t)) {
    std::unordered_set<std::size_t> hashes;
    for (std::int32_t num : {std::numeric_limits<std::int32_t>::min(), -65537, -65536, -1, 0, 1, 65536,
                             std::numeric_limits<std::int32_t>::max()}) {
      for (std::uint32_t den : {0u, 1u, 2u, 65536u, std::numeric_limits<std::uint32_t>::max()}) {
        EXPECT_TRUE(hashes.insert(lightrat::hash_int_pair(num, den)).second) << num << "/" << den;
      }
    }
  }
}

// Integer conversions used to go through double, losing precision and causing undefined behaviour.
TYPED_TEST(TestRationalRegressions, IntegerConversionsAreExact) {
  using R = TypeParam;
  EXPECT_EQ(static_cast<std::int64_t>(R{"9007199254740993"}), std::int64_t{9007199254740993});
  EXPECT_EQ(static_cast<std::int64_t>(R{"-9007199254740993"}), std::int64_t{-9007199254740993});
  EXPECT_EQ(static_cast<std::uint64_t>(R{"18446744073709551615"}), std::numeric_limits<std::uint64_t>::max());
  EXPECT_EQ(static_cast<std::int64_t>(R{"9223372036854775807"}), std::numeric_limits<std::int64_t>::max());
  EXPECT_EQ(static_cast<std::int64_t>(R{"-9223372036854775808"}), std::numeric_limits<std::int64_t>::min());
  EXPECT_EQ(static_cast<std::int32_t>(R{"-2147483648"}), std::numeric_limits<std::int32_t>::min());
  EXPECT_EQ(static_cast<std::int32_t>(R{"2147483647"}), std::numeric_limits<std::int32_t>::max());
  EXPECT_EQ(static_cast<std::uint32_t>(R{"4294967295"}), std::numeric_limits<std::uint32_t>::max());

  // Truncation towards zero, in both representations
  EXPECT_EQ(static_cast<std::int64_t>(R{-7, 2}), -3);
  EXPECT_EQ(static_cast<std::int32_t>(R{7, 2}), 3);
  EXPECT_EQ(static_cast<std::uint32_t>(R{-1, 2}), 0u);
  EXPECT_EQ(static_cast<std::int64_t>(R{"-10000000000001/2"}), std::int64_t{-5000000000000});

  // Out of range
  EXPECT_THROW(static_cast<void>(static_cast<std::uint32_t>(R{-5})), conversion_error);
  EXPECT_THROW(static_cast<void>(static_cast<std::uint64_t>(R{-1})), conversion_error);
  EXPECT_THROW(static_cast<void>(static_cast<std::int32_t>(R{"2147483648"})), conversion_error);
  EXPECT_THROW(static_cast<void>(static_cast<std::int32_t>(R{"-2147483649"})), conversion_error);
  EXPECT_THROW(static_cast<void>(static_cast<std::uint32_t>(R{"4294967296"})), conversion_error);
  EXPECT_THROW(static_cast<void>(static_cast<std::int64_t>(R{"9223372036854775808"})), conversion_error);
  EXPECT_THROW(static_cast<void>(static_cast<std::uint64_t>(R{"18446744073709551616"})), conversion_error);
  EXPECT_THROW(static_cast<void>(static_cast<std::int64_t>(R{"100000000000000000000000000000"})), conversion_error);
}

TEST(TestRationalRegressions, NonFiniteConversionsThrow) {
  using R = lightrat::Rational<>;
  for (const R& r : {R::nan(), R::infinity(), R::ninfinity()}) {
    EXPECT_THROW(static_cast<void>(static_cast<std::int32_t>(r)), conversion_error) << r;
    EXPECT_THROW(static_cast<void>(static_cast<std::uint32_t>(r)), conversion_error) << r;
    EXPECT_THROW(static_cast<void>(static_cast<std::int64_t>(r)), conversion_error) << r;
    EXPECT_THROW(static_cast<void>(static_cast<std::uint64_t>(r)), conversion_error) << r;
    EXPECT_THROW(static_cast<void>(static_cast<mpq_class>(r)), conversion_error) << r;
  }
  // long double used to assert in debug builds for non-finite values
  EXPECT_TRUE(std::isnan(static_cast<long double>(R::nan())));
  EXPECT_EQ(static_cast<long double>(R::infinity()), std::numeric_limits<long double>::infinity());
  EXPECT_EQ(static_cast<long double>(R::ninfinity()), -std::numeric_limits<long double>::infinity());
}

TYPED_TEST(TestRationalRegressions, LongDoubleConversion) {
  using R = TypeParam;
  EXPECT_EQ(static_cast<long double>(R{1, 3}), 1.0L / 3.0L);
  EXPECT_EQ(static_cast<long double>(R{-5}), -5.0L);
  EXPECT_EQ(static_cast<long double>(R{"1099511627776"}), 1099511627776.0L);
}

// A failed parse used to leave a half-parsed value, and some inputs used to raise SIGFPE.
TYPED_TEST(TestRationalRegressions, StringAssignmentIsExceptionSafe) {
  using R = TypeParam;
  constexpr bool has_inf = std::is_same_v<R, lightrat::Rational<true, true>> ||
                           std::is_same_v<R, lightrat::Rational<true, false>>;
  constexpr bool has_nan = std::is_same_v<R, lightrat::Rational<true, true>> ||
                           std::is_same_v<R, lightrat::Rational<false, true>>;
  for (const R& original : {R{5}, R{"12345678901234567890/7"}}) {
    R r{original};
    if constexpr (!has_nan) {
      EXPECT_THROW(r = "12/abc", string_parsing_error);
      EXPECT_EQ(r, original);
      EXPECT_EQ(r.is_rat32(), original.is_rat32());
      EXPECT_THROW(r = "0/0", nan_error);
      EXPECT_EQ(r, original);
    } else {
      r = "12/abc";
      EXPECT_TRUE(r.is_nan());
      EXPECT_TRUE(R{"0/0"}.is_nan());
    }
    r = original;
    if constexpr (!has_inf) {
      EXPECT_THROW(r = "1/0", infinity_error);
      EXPECT_EQ(r, original);
      EXPECT_THROW(r = "-1/0", infinity_error);
      EXPECT_EQ(r, original);
    } else {
      EXPECT_TRUE(R{"1/0"}.is_infinity());
      EXPECT_TRUE(R{"-1/0"}.is_ninfinity());
    }
  }
}

TYPED_TEST(TestRationalRegressions, StringParsingIsCanonical) {
  using R = TypeParam;
  EXPECT_EQ(R{"4/-6"}.str(), "-2/3");
  EXPECT_EQ(R{"-4/-6"}.str(), "2/3");
  // 2^41 / 2^11 = 2^30, just outside the compact range
  EXPECT_TRUE(R{"2199023255552/2048"}.is_ratgmp());
  EXPECT_EQ(R{"2199023255552/2048"}.str(), "1073741824");
  // 2^41 / 2^12 = 2^29, inside the compact range
  EXPECT_TRUE(R{"2199023255552/4096"}.is_rat32());
  EXPECT_EQ(R{"2199023255552/4096"}.hash(), R{536870912}.hash());
}

// Negating INT32_MIN and INT64_MIN used to be undefined behaviour (caught with --config=msan).
TYPED_TEST(TestRationalRegressions, MinimumIntegers) {
  using R = TypeParam;
  constexpr auto min32 = std::numeric_limits<std::int32_t>::min();
  constexpr auto min64 = std::numeric_limits<std::int64_t>::min();
  EXPECT_EQ((R{min32, 1u}).str(), "-2147483648");
  EXPECT_EQ((R{min32, 2u}).str(), "-1073741824");
  EXPECT_EQ((R{min32, 3u}).str(), "-2147483648/3");
  EXPECT_EQ((R{min64, std::uint64_t{1}}).str(), "-9223372036854775808");
  EXPECT_EQ((R{min64, std::uint64_t{3}}).str(), "-9223372036854775808/3");
  EXPECT_EQ((R{min64, std::uint64_t{1} << 62}).str(), "-2");
  EXPECT_EQ(R{min64}.str(), "-9223372036854775808");
  EXPECT_EQ((R{min64, std::int64_t{-1}}).str(), "9223372036854775808");
  EXPECT_EQ((R{min64, min64}).str(), "1");
}

// Integral types other than the exact fixed-width ones used to make overload resolution ambiguous.
TYPED_TEST(TestRationalRegressions, AnyIntegralType) {
  using R = TypeParam;
  static_assert(std::is_constructible_v<R, long long>);           // NOLINT(runtime/int)
  static_assert(std::is_constructible_v<R, unsigned long long>);  // NOLINT(runtime/int)
  static_assert(std::is_constructible_v<R, long>);                // NOLINT(runtime/int)
  static_assert(std::is_constructible_v<R, unsigned long>);       // NOLINT(runtime/int)
  static_assert(std::is_constructible_v<R, short>);               // NOLINT(runtime/int)
  static_assert(std::is_constructible_v<R, long long, long long>);  // NOLINT(runtime/int)
  EXPECT_EQ(R{42LL}, R{42});
  EXPECT_EQ(R{-42LL}, R{-42});
  EXPECT_EQ(R{42ULL}, R{42});
  EXPECT_EQ(R{static_cast<short>(-3)}, R{-3});  // NOLINT(runtime/int)
  EXPECT_EQ(R{'a'}, R{97});
  EXPECT_EQ(R{true}, R{1});
  EXPECT_EQ(R{std::numeric_limits<unsigned long long>::max()}.str(), "18446744073709551615");  // NOLINT
  EXPECT_EQ(R{std::numeric_limits<long long>::min()}.str(), "-9223372036854775808");          // NOLINT
  EXPECT_EQ(R{1} + 1LL, R{2});
  EXPECT_EQ(R{1} * 3ULL, R{3});
  EXPECT_TRUE(R{1} == 1ULL);
  EXPECT_TRUE(1LL < R{2});
  R r;
  r = 7LL;
  EXPECT_EQ(r, R{7});
  r = std::numeric_limits<unsigned long long>::max();  // NOLINT(runtime/int)
  EXPECT_EQ(r.str(), "18446744073709551615");
}

// Negative denominators used to be silently converted to huge unsigned values.
TYPED_TEST(TestRationalRegressions, SignedDenominators) {
  using R = TypeParam;
  EXPECT_EQ(R(3, -4).str(), "-3/4");
  EXPECT_EQ((R{3, -4}).str(), "-3/4");
  EXPECT_EQ((R{-3, -4}).str(), "3/4");
  EXPECT_EQ((R{0, -4}).str(), "0");
  EXPECT_EQ((R{6LL, -8LL}).str(), "-3/4");
  EXPECT_EQ((R{std::numeric_limits<unsigned long long>::max(), std::numeric_limits<unsigned long long>::max()})
                .str(),  // NOLINT(runtime/int)
            "1");
  EXPECT_EQ((R{std::numeric_limits<unsigned long long>::max() - 1, 2ULL}).str(),  // NOLINT(runtime/int)
            "9223372036854775807");
  EXPECT_TRUE((R{std::numeric_limits<unsigned long long>::max() - 1, 2ULL}).is_ratgmp());  // NOLINT(runtime/int)
  EXPECT_EQ((R{std::numeric_limits<unsigned long long>::max() - 1, -2LL}).str(),  // NOLINT(runtime/int)
            "-9223372036854775807");
  EXPECT_EQ((R{std::uint64_t{1} << 63, std::uint64_t{1} << 62}).str(), "2");
  EXPECT_TRUE((R{std::uint64_t{1} << 63, std::uint64_t{1} << 62}).is_rat32());
  R r;
  EXPECT_EQ(r.set(3, -6).str(), "-1/2");
  EXPECT_EQ(r.set(-3LL, 6ULL).str(), "-1/2");
}

TEST(TestRationalRegressions, SignedDenominatorZero) {
  using R = lightrat::Rational<>;
  EXPECT_TRUE((R{1, 0}).is_infinity());
  EXPECT_TRUE((R{-1, 0}).is_ninfinity());
  EXPECT_TRUE((R{0, 0}).is_nan());
  EXPECT_TRUE((R{5LL, 0LL}).is_infinity());
  EXPECT_THROW((lightrat::Rational<false, false>{1, 0}), infinity_error);
  EXPECT_THROW((lightrat::Rational<false, false>{0, 0}), nan_error);
}

// Multiplying infinity by NaN used to return an infinity.
TEST(TestRationalRegressions, InfinityTimesNaNIsNaN) {
  using R = lightrat::Rational<>;
  EXPECT_TRUE((R::infinity() * R::nan()).is_nan());
  EXPECT_TRUE((R::ninfinity() * R::nan()).is_nan());
  EXPECT_TRUE((R::nan() * R::infinity()).is_nan());
  EXPECT_TRUE((R::nan() * R::ninfinity()).is_nan());
  EXPECT_TRUE((R{0} * R::nan()).is_nan());
  EXPECT_TRUE((R{-3} * R::nan()).is_nan());
  EXPECT_TRUE((R{"12345678901234567890"} * R::nan()).is_nan());
}

// All arithmetic and comparisons involving special values must classify like IEEE doubles.
TEST(TestRationalRegressions, SpecialValuesMatchDouble) {
  using R = lightrat::Rational<>;
  const std::array values{R::nan(),     R::infinity(), R::ninfinity(), R{0}, R{1}, R{-1}, R{1, 2}, R{-7, 3},
                          R{"12345678901234567890"}, R{"-12345678901234567890/7"}};
  const auto classify = [](const double d) {
    if (std::isnan(d)) return std::string{"nan"};
    if (std::isinf(d)) return std::string{d > 0 ? "inf" : "-inf"};
    return std::string{"finite"};
  };
  const auto classify_r = [](const R& r) {
    if (r.is_nan()) return std::string{"nan"};
    if (r.is_infinity()) return std::string{"inf"};
    if (r.is_ninfinity()) return std::string{"-inf"};
    return std::string{"finite"};
  };
  for (const R& a : values) {
    for (const R& b : values) {
      const double da = static_cast<double>(a), db = static_cast<double>(b);
      EXPECT_EQ(classify_r(a + b), classify(da + db)) << a << " + " << b;
      EXPECT_EQ(classify_r(a - b), classify(da - db)) << a << " - " << b;
      EXPECT_EQ(classify_r(a * b), classify(da * db)) << a << " * " << b;
      EXPECT_EQ(classify_r(a / b), classify(da / db)) << a << " / " << b;
      EXPECT_EQ(a == b, da == db) << a << " == " << b;
      EXPECT_EQ(a != b, da != db) << a << " != " << b;
      EXPECT_EQ(a < b, da < db) << a << " < " << b;
      EXPECT_EQ(a <= b, da <= db) << a << " <= " << b;
      EXPECT_EQ(a > b, da > db) << a << " > " << b;
      EXPECT_EQ(a >= b, da >= db) << a << " >= " << b;
    }
  }
}

TEST(TestRationalRegressions, ConceptsIgnoreCvQualifiers) {
  using R = lightrat::Rational<>;
  static_assert(!lightrat::concepts::is_not<const R&, R>);
  static_assert(!lightrat::concepts::is_not<const R, R>);
  static_assert(!lightrat::concepts::is_not<R&&, R>);
  static_assert(lightrat::concepts::is_any_of<const int&, long, int>);  // NOLINT(runtime/int)
  const R a{1, 2};
  const R b{1, 3};
  EXPECT_EQ(a + b, (R{5, 6}));
  EXPECT_TRUE(a > b);
}

TEST(TestRationalRegressions, CApiDoesNotThrow) {
  lightrat_t rat, other;
  static_assert(noexcept(lightrat_add(rat, other)));
  static_assert(noexcept(lightrat_div(rat, other)));
  static_assert(noexcept(lightrat_set_si(rat, 1, 0)));
  static_assert(noexcept(lightrat_set_infinity(rat)));
  static_assert(noexcept(lightrat_invert(rat)));
}

// Rationals with static storage duration used to return their GMP values to an already destroyed store at exit.
// Under --config=msan, AddressSanitizer reports a heap-use-after-free if the regression comes back.
lightrat::Rational<> static_rational;  // NOLINT(runtime/global)

TEST(TestRationalRegressions, StaticRationalHoldingGmpValue) {
  static_rational = lightrat::Rational<>{"123456789012345678901234567890"};
  EXPECT_TRUE(static_rational.is_ratgmp());
}
