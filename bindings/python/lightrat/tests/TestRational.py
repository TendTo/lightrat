import math
import pickle
from fractions import Fraction

import pytest

from lightrat import Rational, conversion_error, infinity_error, nan_error, numerical_error, string_parsing_error


class TestRational:
    def test_constructors_and_normalization(self):
        assert Rational().str() == "0"
        assert Rational(-0.0).str() == "0"
        assert Rational(0.0).str() == "0"
        assert Rational(11.0).str() == "11"
        assert Rational(-11.0).str() == "-11"
        assert Rational(6, 8).str() == "3/4"
        assert Rational(-6, 8).str() == "-3/4"
        assert Rational(0.5).str() == "1/2"
        assert Rational(-0.5).str() == "-1/2"
        assert Rational("-12/18").str() == "-2/3"
        assert Rational(-(2 ** 31), 2).str() == "-1073741824"
        assert Rational(-(1 << 63), 2).str() == "-4611686018427387904"
        assert Rational(1 << 40).str() == str(1 << 40)
        assert Rational(1 << 40).is_ratgmp
        assert Rational(2 ** 31 - 2, 2).is_rat32
        assert Rational(float.fromhex("0x1.fffffffffffffp+1023")).str() == str(
            Rational(float.fromhex("0x1.fffffffffffffp+1023"))
        )
        assert Rational(float.fromhex("0x0.0000000000001p-1022")).str() == str(
            Rational(float.fromhex("0x0.0000000000001p-1022"))
        )

    def test_special_values(self):
        infinity = Rational.infinity()
        negative_infinity = Rational.ninfinity()
        nan = Rational.nan()

        assert infinity.str() == "inf"
        assert infinity.is_infinity
        assert not infinity.is_ninfinity
        assert not infinity.is_finite
        assert negative_infinity.str() == "-inf"
        assert negative_infinity.is_ninfinity
        assert not negative_infinity.is_infinity
        assert nan.str() == "nan"
        assert nan.is_nan
        assert not nan.is_finite

        assert Rational(1, 0).is_infinity
        assert Rational(-1, 0).is_ninfinity
        assert Rational(0, 0).is_nan
        assert Rational("not a rational").is_nan
        assert Rational("inf/2").is_nan

    def test_predicates_and_mutators(self):
        value = Rational(-6, 8)
        assert value.is_neg
        assert value.is_nonpos
        assert not value.is_pos
        assert not value.is_integer
        assert value.is_nonzero

        assert value.abs().str() == "3/4"
        assert value.negate().str() == "-3/4"
        assert value.invert().str() == "-4/3"
        assert value.set_one().is_one
        assert value.set_minus_one().is_minus_one
        value.clear()
        assert value.is_zero
        assert value.set(12, 18).str() == "2/3"
        assert value.set_infinity().is_infinity
        assert value.set_ninfinity().is_ninfinity
        assert value.set_nan().is_nan
        value.normalize()
        assert value.str() == "nan"
        assert Rational().invert().is_nan
        assert Rational.infinity().invert().is_nan

    def test_zero_predicates(self):
        zero = Rational()
        assert zero.is_zero
        assert not zero.is_nonzero
        assert not zero.is_pos
        assert zero.is_nonneg
        assert not zero.is_neg
        assert zero.is_nonpos
        assert not zero.is_one
        assert not zero.is_minus_one
        assert zero.is_integer
        assert zero.is_finite
        assert zero.num == 0
        assert zero.den == 1

    def test_arithmetic_operators_left(self):
        left = Rational(1, 3)
        right = Rational(1, 6)
        assert (left + right).str() == "1/2"
        assert (left - right).str() == "1/6"
        assert (Rational(2, 3) * Rational(-9, 4)).str() == "-3/2"
        assert (Rational(2, 3) / Rational(-4, 9)).str() == "-3/2"
        assert (Rational(2, 3) / Rational(-4, 9)).str() == "-3/2"
        assert (-left).str() == "-1/3"

        assert (Rational(1, 6) + 1).str() == "7/6"
        assert (Rational(1, 6) - 1).str() == "-5/6"
        assert (Rational(3, 2) * 4).str() == "6"
        assert (Rational(3, 2) / 4).str() == "3/8"
        assert (Rational(1, 4) + 0.25).str() == "1/2"
        assert (Rational(1, 6) + Rational(5, 6)).is_integer

        value = Rational(1, 3)
        value += right
        value -= Rational(-1, 2)
        value *= Rational(-4, 3)
        value /= Rational(2)
        assert value.str() == "-2/3"

    def test_arithmetic_operators_right(self):
        left = Rational(1, 3)
        right = Rational(1, 6)
        assert (left + right).str() == "1/2"
        assert (left - right).str() == "1/6"
        assert (Rational(2, 3) * Rational(-9, 4)).str() == "-3/2"
        assert (Rational(2, 3) / Rational(-4, 9)).str() == "-3/2"
        assert (-left).str() == "-1/3"

        assert (1 + Rational(1, 6)).str() == "7/6"
        assert (1 - Rational(1, 6)).str() == "5/6"
        assert (4 * Rational(3, 2)).str() == "6"
        assert (4 / Rational(3, 2)).str() == "8/3"
        assert (0.25 + Rational(1, 4)).str() == "1/2"
        assert (Rational(1, 6) + Rational(5, 6)).is_integer

    def test_addition(self):
        assert (Rational(1, 3) + Rational(1, 6)).str() == "1/2"
        assert (Rational(1, 3) + "1/6").str() == "1/2"
        assert (Rational(1, 3) + (1.0 / 4.0)).str() == "7/12"

        assert (Rational(1, 6) + Rational(1, 3)).str() == "1/2"
        assert ("1/6" + Rational(1, 3)).str() == "1/2"
        assert ((1.0 / 4.0) + Rational(1, 3)).str() == "7/12"

    def test_subtraction(self):
        assert (Rational(1, 3) - Rational(1, 6)).str() == "1/6"
        assert (Rational(1, 3) - "1/6").str() == "1/6"
        assert (Rational(1, 3) - (1.0 / 4.0)).str() == "1/12"

        assert (Rational(1, 6) - Rational(1, 3)).str() == "-1/6"
        assert ("1/6" - Rational(1, 3)).str() == "-1/6"
        assert ((1.0 / 4.0) - Rational(1, 3)).str() == "-1/12"

    def test_multiplication(self):
        assert (Rational(1, 3) * Rational(1, 6)).str() == "1/18"
        assert (Rational(1, 3) * "1/6").str() == "1/18"
        assert (Rational(1, 3) * (1.0 / 4.0)).str() == "1/12"

        assert (Rational(1, 6) * Rational(1, 3)).str() == "1/18"
        assert ("1/6" * Rational(1, 3)).str() == "1/18"
        assert ((1.0 / 4.0) * Rational(1, 3)).str() == "1/12"

    def test_division(self):
        assert (Rational(1, 3) / Rational(1, 6)).str() == "2"
        assert (Rational(1, 3) / "1/6").str() == "2"
        assert (Rational(1, 3) / (1.0 / 4.0)).str() == "4/3"

        assert (Rational(1, 6) / Rational(1, 3)).str() == "1/2"
        assert ("1/6" / Rational(1, 3)).str() == "1/2"
        assert ((1.0 / 4.0) / Rational(1, 3)).str() == "3/4"

    def test_eq(self):
        assert Rational(2, 3) == Rational(2, 3)
        assert Rational(1, 4) == 0.25
        assert Rational(4, 1) == 4
        assert Rational(20, 31) == "20/31"

        assert 4 == Rational(4, 1)
        assert 0.25 == Rational(1, 4)
        assert "20/31" == Rational(20, 31)

    def test_ne(self):
        assert Rational(2, 3) != Rational(3, 3)
        assert Rational(1, 5) != 0.25
        assert Rational(4, 1) != 5
        assert Rational(20, 33) != "20/31"

        assert 5 != Rational(4, 1)
        assert 0.25 != Rational(1, 5)
        assert "20/31" != Rational(20, 33)

    def test_lt(self):
        assert Rational(2, 3) < Rational(3, 3)
        assert Rational(1, 5) < 0.25
        assert Rational(4, 1) < 5
        assert Rational(20, 33) < "20/31"

        assert 4 <= Rational(5, 1)
        assert 0.25 <= Rational(1, 3)
        assert "20/31" <= Rational(20, 30)

    def test_le(self):
        assert Rational(2, 3) <= Rational(2, 3)
        assert Rational(1, 5) <= 0.25
        assert Rational(4, 1) <= 4
        assert Rational(20, 33) <= "20/31"

        assert 4 < Rational(5, 1)
        assert 0.25 < Rational(1, 3)
        assert "20/31" < Rational(20, 30)

    def test_gt(self):
        assert Rational(4, 3) > Rational(2, 3)
        assert Rational(1, 4) > 0.23
        assert Rational(4, 1) > 3
        assert Rational(20, 33) > "20/35"

        assert 4 > Rational(3, 1)
        assert 0.25 > Rational(1, 5)
        assert "20/31" > Rational(20, 33)

    def test_ge(self):
        assert Rational(4, 3) >= Rational(2, 3)
        assert Rational(1, 4) >= 0.23
        assert Rational(4, 1) >= 3
        assert Rational(20, 33) >= "20/35"

        assert 4 >= Rational(3, 1)
        assert 0.25 >= Rational(1, 5)
        assert "20/31" >= Rational(20, 33)

    def test_comparisons_and_compare(self):
        value = Rational(2, 3)
        same = Rational(4, 6)
        assert value < 1
        assert value > 0
        assert value <= same
        assert value >= same
        assert value == same
        assert value != Rational(1)
        assert value.compare(same) == 0
        assert value.compare(0.5) > 0
        assert Rational.ninfinity() < value < Rational.infinity()

    def test_infinity_and_nan_arithmetic(self):
        infinity = Rational.infinity()
        negative_infinity = Rational.ninfinity()
        nan = Rational.nan()

        assert (infinity + infinity).str() == "inf"
        assert (negative_infinity + negative_infinity).str() == "-inf"
        assert (infinity + negative_infinity).is_nan
        assert (infinity - negative_infinity).str() == "inf"
        assert (infinity * negative_infinity).str() == "-inf"
        assert (infinity / infinity).is_nan
        assert (infinity * 0).is_nan
        assert (Rational() * infinity).is_nan
        assert (nan + 1).is_nan
        assert (nan * nan).is_nan
        assert nan != Rational(1)

    def test_division_by_zero_and_boundaries(self):
        assert (Rational(1, 2) / Rational()).is_infinity
        assert (Rational(-1, 2) / Rational()).is_ninfinity

        maximum = (2 ** 31 - 1) >> 1
        value = Rational(maximum)
        value += 1
        assert value.is_ratgmp
        assert value.str() == "1073741824"
        value = Rational(-maximum)
        value -= 1
        assert value.is_ratgmp
        assert value.str() == "-1073741824"

    def test_swap_and_string_representation(self):
        left = Rational(1, 2)
        right = Rational(3, 4)
        left.swap(right)
        assert left.str() == "3/4"
        assert right.str() == "1/2"
        assert str(left) == "3/4"
        assert repr(left) == "3/4"

    def test_copy_and_assignment(self):
        original = Rational(1 << 40, 3)
        copy = Rational(original)
        assigned = Rational()
        assigned = original
        assert copy.str() == "1099511627776/3"
        assert assigned.str() == "1099511627776/3"

    def test_zero_behavior(self):
        zero = Rational()
        assert not zero.is_infinity
        assert not zero.is_ninfinity
        assert not zero.is_nan
        assert zero == 0.0
        assert float(zero) == 0.0
        assert (zero + zero).str() == "0"
        assert (zero - zero).str() == "0"
        assert (zero * zero).str() == "0"
        assert (zero / Rational(2)).str() == "0"
        assert (Rational(1) / zero).is_infinity
        assert (Rational(-1) / zero).is_ninfinity

    def test_special_value_predicates_and_arithmetic(self):
        infinity = Rational.infinity()
        negative_infinity = Rational.ninfinity()
        nan = Rational.nan()

        assert infinity.is_nonzero and infinity.is_pos and infinity.is_nonneg
        assert not infinity.is_neg and not infinity.is_nonpos
        assert not infinity.is_integer and not infinity.is_one and not infinity.is_minus_one
        assert negative_infinity.is_nonzero and negative_infinity.is_neg and negative_infinity.is_nonpos
        assert not negative_infinity.is_pos and not negative_infinity.is_nonneg
        assert not negative_infinity.is_integer
        assert (infinity + 1).str() == "inf"
        assert (negative_infinity + 1).str() == "-inf"
        assert (negative_infinity - infinity).str() == "-inf"
        assert (infinity - negative_infinity).str() == "inf"
        assert (infinity * infinity).str() == "inf"
        assert (infinity * negative_infinity).str() == "-inf"
        assert (negative_infinity * negative_infinity).str() == "inf"
        assert (infinity / 2).str() == "inf"
        assert (infinity / -2).str() == "-inf"
        assert (Rational(1) + infinity).str() == "inf"
        assert (Rational(1) - infinity).str() == "-inf"
        assert (Rational(1) / infinity).str() == "0"
        assert (Rational(0) / infinity).str() == "0"
        assert (infinity - infinity).is_nan
        assert (infinity * 0).is_nan
        assert (Rational() * infinity).is_nan
        assert nan.is_nan
        assert not nan.is_nonzero
        assert (nan + Rational(1)).is_nan
        assert (Rational(1) / nan).is_nan
        assert nan != nan
        assert nan != Rational(1)

    def test_exposed_exception_types(self):
        assert issubclass(nan_error, ArithmeticError)
        assert issubclass(infinity_error, ArithmeticError)
        assert issubclass(string_parsing_error, ValueError)

    def test_float_special_values(self):
        assert Rational(float("inf")).is_infinity
        assert Rational(float("-inf")).is_ninfinity
        assert Rational(float("nan")).is_nan
        assert math.isinf(float(Rational.infinity()))
        assert math.isnan(float(Rational.nan()))

    def test_few_hash_collisions_int_pairs(self):
        # The hash follows Python's numeric hash, which is modular and therefore not collision-free
        hashes = set()
        values = 0
        for num in range(-300, 301):
            for den in range(1, 301):
                if math.gcd(num, den) != 1:
                    continue
                values += 1
                hashes.add(hash(Rational(num, den)))
                assert hash(Rational(num, den)) == hash(Fraction(num, den))
        assert values - len(hashes) <= values // 1000

    def test_dunder_methods(self):
        assert hash(Rational(1, 2)) == hash(Rational(30, 60))
        assert abs(Rational(-3, 4)) == Rational(3, 4)
        assert math.floor(Rational(7, 3)) == 2
        assert len(Rational(1, 2)) == 8  # 32-bit integer representation of 1/2 is (32+32) bits => 8 bytes
        assert bool(Rational(1, 2)) is True
        assert bool(Rational(0)) is False
        assert int(Rational(7, 3)) == 2
        assert float(Rational(1, 2)) == 0.5
        assert str(Rational(3, 4)) == "3/4"
        assert repr(Rational(3, 4)) == str(Rational(3, 4))

    def test_pickle_small(self):
        r = Rational(1, 2)
        pickled = pickle.dumps(r)
        unpickled = pickle.loads(pickled)
        assert unpickled == r

    def test_pickle_large(self):
        r = Rational(2 ** 40, 3)
        pickled = pickle.dumps(r)
        unpickled = pickle.loads(pickled)
        assert unpickled == r

    def test_pickle_special_values(self):
        r = Rational.infinity()
        pickled = pickle.dumps(r)
        unpickled = pickle.loads(pickled)
        assert unpickled == r

        r = Rational.ninfinity()
        pickled = pickle.dumps(r)
        unpickled = pickle.loads(pickled)
        assert unpickled == r

        r = Rational.nan()
        pickled = pickle.dumps(r)
        unpickled = pickle.loads(pickled)
        assert unpickled.is_nan
        assert r.is_nan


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
