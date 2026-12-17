"""Compare the performance of lightrat.Rational with Python's fractions.Fraction.

Each benchmark runs the same operation with both types, after checking that they produce the same result.
Times are per operation, as the best of several repetitions, and include the overhead of the interpreter.

Run it with

    bazel run --config=py //benchmarks:bench_python_fraction -- [--repeat N] [--min-time SECONDS] [--filter TEXT]
"""

import argparse
import platform
import random
import sys
import timeit
from dataclasses import dataclass
from fractions import Fraction
from typing import Callable

from lightrat import Rational

# Operands of increasing size, as (numerator, denominator) pairs
OPERANDS = {
    # Small values, stored in the compact representation, and so are the results
    "small": ((3, 7), (-5, 11)),
    # Values close to the limit of the compact representation (2^30 - 1), whose results usually exceed it
    "medium": ((123456789, 234567891), (-987654321, 345678901)),
    # Values around 2^64, stored as GMP rationals
    "64-bit": ((18446744073709551557, 18446744073709551533), (-18446744073709551521, 18446744073709551437)),
    # Values around 2^256, stored as GMP rationals
    "256-bit": ((3**161 + 2, 7**91 + 6), (-(5**110) - 4, 11**74 + 10)),
}

BINARY_OPERATIONS = {
    "a + b": "Addition",
    "a - b": "Subtraction",
    "a * b": "Multiplication",
    "a / b": "Division",
    "a == b": "Equality",
    "a < b": "Less than",
}

UNARY_OPERATIONS = {
    "-a": "Negation",
    "abs(a)": "Absolute value",
    "hash(a)": "Hash",
    "str(a)": "Conversion to string",
}


@dataclass
class Case:
    """A benchmark, run with each type."""

    group: str
    name: str
    operands: str
    # Statement to time, and the variables it uses, given the type to benchmark
    stmt: str
    setup: Callable[[type], dict]


def binary_cases() -> "list[Case]":
    cases = []
    for size, (x, y) in OPERANDS.items():
        for stmt, name in BINARY_OPERATIONS.items():
            setup = lambda T, x=x, y=y: {"a": T(*x), "b": T(*y)}  # noqa: E731
            cases.append(Case("Arithmetic and comparisons", name, size, stmt, setup))
    return cases


def unary_cases() -> "list[Case]":
    cases = []
    for size, (x, _) in OPERANDS.items():
        for stmt, name in UNARY_OPERATIONS.items():
            cases.append(Case("Unary operations", name, size, stmt, lambda T, x=x: {"a": T(*x)}))
    return cases


def mixed_cases() -> "list[Case]":
    small = OPERANDS["small"][0]
    return [
        Case("Mixed with int", "Addition of an int", "small", "a + 3", lambda T: {"a": T(*small)}),
        Case("Mixed with int", "Multiplication by an int", "small", "a * 3", lambda T: {"a": T(*small)}),
        Case("Mixed with int", "Comparison with an int", "small", "a < 1", lambda T: {"a": T(*small)}),
    ]


def construction_cases() -> "list[Case]":
    num, den = OPERANDS["64-bit"][0]
    return [
        Case("Construction", "From an int", "small", "T(42)", lambda T: {"T": T}),
        Case("Construction", "From numerator and denominator", "small", "T(6, 8)", lambda T: {"T": T}),
        Case(
            "Construction",
            "From numerator and denominator",
            "64-bit",
            "T(n, d)",
            lambda T: {"T": T, "n": num, "d": den},
        ),
        Case("Construction", "From a string", "small", 'T("6/8")', lambda T: {"T": T}),
        Case("Construction", "From a float", "small", "T(0.375)", lambda T: {"T": T}),
        Case("Construction", "Conversion to float", "small", "float(a)", lambda T: {"a": T(3, 8)}),
    ]


def harmonic(T: type, n: int):
    """Sum 1/1 + 1/2 + ... + 1/n, whose denominator grows quickly."""
    total = T(0)
    for k in range(1, n + 1):
        total += T(1, k)
    return total


def accumulate(values: list, zero):
    """Sum the values, starting from zero."""
    total = zero
    for v in values:
        total += v
    return total


def determinant(matrix: list):
    """Determinant of a square matrix, with Gaussian elimination."""
    m = [row[:] for row in matrix]
    n, det = len(m), m[0][0] * 0 + 1
    for col in range(n):
        pivot = next((r for r in range(col, n) if m[r][col] != 0), None)
        if pivot is None:
            return det * 0
        if pivot != col:
            m[col], m[pivot] = m[pivot], m[col]
            det = -det
        det *= m[col][col]
        for r in range(col + 1, n):
            factor = m[r][col] / m[col][col]
            for c in range(col, n):
                m[r][c] -= factor * m[col][c]
    return det


def workload_cases() -> "list[Case]":
    rng = random.Random(42)
    # Denominators dividing 840, so that the partial sums stay small
    small_values = [(rng.randint(-100, 100), rng.choice([1, 2, 3, 4, 5, 6, 7, 8, 10, 12, 14, 15])) for _ in range(1000)]
    sort_values = [(rng.randint(-1000, 1000), rng.randint(1, 1000)) for _ in range(1000)]
    # More than the 16384 hashes that Fraction caches, so that each one is computed
    hash_values = [(rng.randint(-(10**6), 10**6), rng.randint(1, 10**6)) for _ in range(20000)]
    matrix = [[rng.randint(-9, 9) for _ in range(10)] for _ in range(10)]
    return [
        Case(
            "Workloads",
            "Sum of 1000 values",
            "small",
            "accumulate(values, zero)",
            lambda T: {"accumulate": accumulate, "values": [T(*v) for v in small_values], "zero": T(0)},
        ),
        Case(
            "Workloads",
            "Harmonic number H(200)",
            "growing",
            "harmonic(T, 200)",
            lambda T: {"harmonic": harmonic, "T": T},
        ),
        Case(
            "Workloads",
            "Sorting 1000 values",
            "small",
            "sorted(values)",
            lambda T: {"values": [T(*v) for v in sort_values]},
        ),
        Case(
            "Workloads",
            "Hashing 20000 values",
            "small",
            "list(map(hash, values))",
            lambda T: {"values": [T(*v) for v in hash_values]},
        ),
        Case(
            "Workloads",
            "Determinant of a 10x10 matrix",
            "growing",
            "determinant(matrix)",
            lambda T: {"determinant": determinant, "matrix": [[T(v) for v in row] for row in matrix]},
        ),
    ]


def normalize(result) -> str:
    """Turn a result into a string that can be compared between the two types."""
    if isinstance(result, list):
        return "[" + ", ".join(normalize(r) for r in result) + "]"
    if isinstance(result, (Fraction, Rational)):
        return str(result)
    return repr(result)


def measure(case: Case, T: type, repeat: int, min_time: float) -> float:
    """Return the best time per operation, in seconds."""
    timer = timeit.Timer(case.stmt, globals=case.setup(T))
    number = 1
    while timer.timeit(number) < min_time:
        number *= 2
    return min(timer.repeat(repeat=repeat, number=number)) / number


def format_time(seconds: float) -> str:
    for unit, scale in (("ns", 1e9), ("µs", 1e6), ("ms", 1e3)):
        if seconds * scale < 1000:
            return f"{seconds * scale:.3g} {unit}"
    return f"{seconds:.3g} s"


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--repeat", type=int, default=7, help="repetitions of each measurement, keeping the best")
    parser.add_argument("--min-time", type=float, default=0.05, help="minimum duration of each repetition (s)")
    parser.add_argument("--filter", default="", help="only run the benchmarks whose name contains this text")
    args = parser.parse_args()

    cases = binary_cases() + unary_cases() + mixed_cases() + construction_cases() + workload_cases()
    cases = [c for c in cases if args.filter.lower() in f"{c.group} {c.name} {c.operands}".lower()]

    print(f"Python {platform.python_version()} ({platform.python_implementation()}) on {platform.machine()}")
    print()
    print("| Benchmark | Operands | Fraction | Rational | Speed-up |")
    print("| --- | --- | ---: | ---: | ---: |")
    group = None
    for case in cases:
        fraction_result = eval(case.stmt, case.setup(Fraction))  # pylint: disable=eval-used
        rational_result = eval(case.stmt, case.setup(Rational))  # pylint: disable=eval-used
        # The hashes match too, since the hash of Rational is consistent with Python's numeric hash
        if normalize(fraction_result) != normalize(rational_result):
            sys.exit(f"{case.name} ({case.operands}): {normalize(fraction_result)} != {normalize(rational_result)}")
        fraction_time = measure(case, Fraction, args.repeat, args.min_time)
        rational_time = measure(case, Rational, args.repeat, args.min_time)
        if case.group != group:
            group = case.group
            print(f"| **{group}** | | | | |")
        print(
            f"| {case.name} | {case.operands} | {format_time(fraction_time)} | {format_time(rational_time)} "
            f"| {fraction_time / rational_time:.1f}x |",
            flush=True,
        )


if __name__ == "__main__":
    main()
