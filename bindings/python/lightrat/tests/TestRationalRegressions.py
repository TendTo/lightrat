"""Regression tests for bugs found during code review."""

import concurrent.futures
import math
import random
import sys
from fractions import Fraction

import pytest

from lightrat import Rational, conversion_error, numerical_error


def rat(f: Fraction) -> Rational:
    """Convert a Fraction to a Rational, exactly."""
    return Rational(f.numerator, f.denominator)


class TestRationalRegressions:
    """Regression tests for bugs found during code review."""

    # Python floats used to be converted to a C++ float, losing precision.
    def test_float_operands_are_exact(self):
        assert Rational(0.1) == 0.1
        assert 0.1 == Rational(0.1)
        assert Rational(0.1).compare(0.1) == 0
        assert Rational(0) + 0.1 == Rational(0.1)
        assert 0.1 + Rational(0) == Rational(0.1)
        assert Rational(1) - 0.1 == Rational(1) - Rational(0.1)
        assert Rational(3) * 0.1 == Rational(3) * Rational(0.1)
        assert Rational(1) / 0.1 == Rational(1) / Rational(0.1)
        value = Rational(0)
        value += 0.1
        assert value == Rational(0.1)
        assert Rational(1, 3) > 1 / 3
        assert Rational(1, 3) != 1 / 3
        assert Rational(1, 3) - 1 / 3 == rat(Fraction(1, 3) - Fraction(1 / 3))

    # Python ints that do not fit in 32 or 64 bits used to be converted through floats.
    @pytest.mark.parametrize(
        "value", [2**31, 2**53 + 1, 2**60 + 1, 2**63, 2**64 + 1, 10**30, -(10**30) - 7, 2**200 + 3]
    )
    def test_int_operands_are_exact(self, value):
        assert Rational(value).str() == str(value)
        assert Rational(value) == value
        assert value == Rational(value)
        assert Rational(value) != value + 1
        assert Rational(value) < value + 1
        assert value - 1 < Rational(value)
        assert Rational(value).compare(value) == 0
        assert Rational(value).compare(value - 1) > 0
        assert (Rational(0) + value).str() == str(value)
        assert (value + Rational(0)).str() == str(value)
        assert (Rational(1) - value).str() == str(1 - value)
        assert (value - Rational(1)).str() == str(value - 1)
        assert (Rational(3) * value).str() == str(3 * value)
        assert (value * Rational(3)).str() == str(3 * value)
        assert Rational(1) / value == rat(Fraction(1, value))
        assert value / Rational(3) == rat(Fraction(value, 3))
        r = Rational(0)
        r += value
        r *= 2
        r -= value
        r /= value
        assert r == 1
        assert Rational(1).set(value) == value
        assert int(Rational(value)) == value
        assert Rational(value).num == value
        assert Rational(value).den == 1

    def test_huge_int_beyond_str_digit_limit(self):
        # Larger than the default limit of 4300 digits for int-to-str conversions
        value = 10**5000 + 1
        r = Rational(value)
        assert r == value
        assert r != value - 1
        assert int(r) == value
        assert r.num == value
        assert hash(r) == hash(value)
        assert r - value == 0

    def test_big_fractions(self):
        assert Rational(2**100, 2**98) == 4
        assert Rational(2**100, 2**98).is_rat32
        assert Rational(3 * 10**40, 10**40).str() == "3"
        assert Rational(1, 10**30) == rat(Fraction(1, 10**30))
        assert Rational(1, 10**30).den == 10**30
        assert Rational(-(2**70), 3).num == -(2**70)
        assert Rational(-(2**70), 3).den == 3
        assert Rational(1).set(2**70, 2**69) == 2

    def test_signed_denominators(self):
        assert Rational(1, -2) == Rational(-1, 2)
        assert Rational(-1, -2) == Rational(1, 2)
        assert Rational(3, -(2**70)) == rat(Fraction(-3, 2**70))
        assert Rational(1).set(3, -6) == rat(Fraction(-1, 2))
        assert Rational(1, 0).is_infinity
        assert Rational(-1, 0).is_ninfinity
        assert Rational(0, 0).is_nan
        assert Rational(2**70, 0).is_infinity

    # The hash used to differ from Python's numeric hash, breaking dict and set lookups with ints and floats.
    @pytest.mark.parametrize(
        "num,den",
        [(0, 1), (1, 1), (-1, 1), (-2, 1), (1, 2), (-7, 3), (2**40, 1), (-(2**40), 3), (10**30, 7), (1, 10**30),
         (2**61 - 1, 1), (2**61, 1), (1, 2**61 - 1), (2**70 + 1, 2**65)],
    )
    def test_hash_matches_python_numbers(self, num, den):
        r = Rational(num, den)
        assert hash(r) == hash(Fraction(num, den))
        if den == 1:
            assert hash(r) == hash(num)
            assert r in {num}
            assert {num: "value"}[r] == "value"
        if Fraction(num, den) == float(Fraction(num, den)):
            assert hash(r) == hash(float(Fraction(num, den)))

    def test_hash_special_values(self):
        assert hash(Rational.infinity()) == hash(float("inf"))
        assert hash(Rational.ninfinity()) == hash(float("-inf"))
        assert hash(Rational(0.5)) == hash(0.5)
        assert hash(Rational(-1)) == hash(-1) == -2
        hash(Rational.nan())

    # Results of GMP arithmetic that fit in the compact representation used to stay in GMP form,
    # giving equal values different hashes.
    def test_results_are_canonical(self):
        big = Rational(2**40)
        value = big - big + 1
        assert value.is_rat32
        assert value == 1
        assert hash(value) == hash(Rational(1))
        assert value in {Rational(1)}
        assert (Rational(2**20) * 2**20 / 2**20).is_rat32

    # floor used to truncate towards zero, and int() went through a double.
    @pytest.mark.parametrize("num,den", [(7, 3), (-7, 3), (-1, 2), (1, 2), (6, 3), (-6, 3), (-(10**30) - 1, 2)])
    def test_rounding(self, num, den):
        r = Rational(num, den)
        f = Fraction(num, den)
        assert math.floor(r) == math.floor(f)
        assert math.ceil(r) == math.ceil(f)
        assert math.trunc(r) == math.trunc(f)
        assert int(r) == int(f)

    def test_rounding_special_values(self):
        for func in (int, math.floor, math.ceil, math.trunc):
            with pytest.raises(ValueError):
                func(Rational.nan())
            with pytest.raises(OverflowError):
                func(Rational.infinity())
            with pytest.raises(OverflowError):
                func(Rational.ninfinity())

    # num and den used to return parts of the pointer for GMP-backed values.
    def test_num_den(self):
        assert Rational(10**12, 7).num == 10**12
        assert Rational(10**12, 7).den == 7
        assert Rational(-6, 8).num == -3
        assert Rational(-6, 8).den == 4
        for special in (Rational.nan(), Rational.infinity(), Rational.ninfinity()):
            with pytest.raises(ValueError):
                special.num
            with pytest.raises(ValueError):
                special.den

    # Multiplying infinity by NaN used to return an infinity.
    def test_infinity_times_nan(self):
        assert (Rational.infinity() * Rational.nan()).is_nan
        assert (Rational.ninfinity() * Rational.nan()).is_nan
        assert (Rational.nan() * Rational.infinity()).is_nan

    def test_compare_nan_raises(self):
        with pytest.raises(ValueError):
            Rational.nan().compare(Rational(1))
        with pytest.raises(ValueError):
            Rational(1).compare(Rational.nan())
        with pytest.raises(ValueError):
            Rational(1).compare(float("nan"))

    def test_conversion_error_type(self):
        assert issubclass(conversion_error, numerical_error)
        assert issubclass(conversion_error, ArithmeticError)

    # float() used to round towards zero, so it often differed from float(Fraction) by one unit in the last place.
    @pytest.mark.parametrize(
        "num,den",
        [
            (1, 10),
            (1, 3),
            (-2, 3),
            (123456789, 234567891),
            (2**53 + 1, 1),  # Tie, rounded to even
            (2**53 + 3, 1),  # Tie, rounded to even
            (-(2**54) - 6, 1),
            (10**30 + 1, 3),
            (1, 10**30 + 7),
            (2**1024 - 2**971, 1),  # Largest double
            (1, 2**1074),  # Smallest subnormal
            (3, 2**1075),  # Subnormal, rounded up
            (1, 2**1075),  # Tie between 0 and the smallest subnormal, rounded to even
            (1, 2**1076),  # Rounded to 0
            (2**1000 + 1, 2**2000 - 1),  # Subnormal, from GMP values
        ],
    )
    def test_float_rounds_to_nearest(self, num, den):
        assert float(Rational(num, den)) == float(Fraction(num, den))

    def test_float_rounds_to_nearest_random(self):
        rng = random.Random(0)
        for bits in (8, 29, 30, 31, 53, 64, 200):
            for _ in range(2000):
                num, den = rng.randint(-(2**bits), 2**bits), rng.randint(1, 2**bits)
                assert float(Rational(num, den)) == float(Fraction(num, den)), (num, den)

    def test_float_special_values(self):
        assert float(Rational(0)) == 0.0
        assert float(Rational(2**1024)) == math.inf
        assert float(Rational(-(2**1024))) == -math.inf
        assert float(Rational.infinity()) == math.inf
        assert float(Rational.ninfinity()) == -math.inf
        assert math.isnan(float(Rational.nan()))

    def test_hash_matches_python_numbers_random(self):
        rng = random.Random(1)
        for bits in (4, 16, 30, 31, 61, 62, 64, 200):
            for _ in range(2000):
                num, den = rng.randint(-(2**bits), 2**bits), rng.randint(1, 2**bits)
                assert hash(Rational(num, den)) == hash(Fraction(num, den)), (num, den)
        # Denominators that are multiples of the modulus have the hash of infinity
        modulus = sys.hash_info.modulus
        for num, den in ((1, modulus), (-3, 2 * modulus), (2**100 + 1, modulus * 2**70), (modulus, modulus * 3)):
            assert hash(Rational(num, den)) == hash(Fraction(num, den)), (num, den)

    # The inverses of the denominators are cached per thread: the cached ones must give the same hashes
    def test_hash_cache(self):
        rng = random.Random(3)
        dens = [rng.randint(2, 2**bits) for bits in (8, 30, 64, 200) for _ in range(300)]
        values = [(rng.randint(-(2**40), 2**40), den) for den in dens]
        expected = [hash(Fraction(num, den)) for num, den in values]
        for _ in range(3):  # The first pass fills the cache, the others mostly hit it or replace its entries
            assert [hash(Rational(num, den)) for num, den in values] == expected
            rng.shuffle(values)
            expected = [hash(Fraction(num, den)) for num, den in values]

    def test_hash_cache_threads(self):
        rng = random.Random(4)
        values = [(rng.randint(-(2**70), 2**70), rng.randint(1, 2**rng.choice((10, 30, 70)))) for _ in range(2000)]
        rationals = [Rational(num, den) for num, den in values]
        expected = [hash(Fraction(num, den)) for num, den in values]

        def check(offset: int) -> bool:
            order = list(range(len(values)))
            random.Random(offset).shuffle(order)
            return all(hash(rationals[i]) == expected[i] for _ in range(5) for i in order)

        with concurrent.futures.ThreadPoolExecutor(max_workers=8) as pool:
            assert all(pool.map(check, range(8)))

    @pytest.mark.parametrize(
        "num,den",
        [
            (-(2**63), 1),
            (2**63 - 1, -(2**63)),
            (2**63, 2**64 - 1),
            (-(2**64), 2**63),
            (18446744073709551557, 18446744073709551533),
            (-(10**40), -(10**20)),
            (6, -(2**70)),
        ],
    )
    def test_construction_from_ints(self, num, den):
        assert Rational(num, den) == rat(Fraction(num, den))
        assert Rational(num, den).num == Fraction(num, den).numerator
        assert Rational(num, den).den == Fraction(num, den).denominator

    def test_construction_from_ints_random(self):
        rng = random.Random(2)
        for bits in (30, 62, 63, 64, 65, 300):
            for _ in range(500):
                num, den = rng.randint(-(2**bits), 2**bits), rng.choice([-1, 1]) * rng.randint(1, 2**bits)
                f = Fraction(num, den)
                r = Rational(num, den)
                assert (r.num, r.den) == (f.numerator, f.denominator), (num, den)
