# Benchmarks

## Python: `Rational` against `fractions.Fraction`

The Python bindings are compared with [`fractions.Fraction`](https://docs.python.org/3/library/fractions.html),
the exact rational type of Python's standard library, by running the same operations with both types.
`Rational` is faster for every operation: about **2x** for arithmetic, **4-8x** for comparisons
and **3-10x** for the realistic workloads at the bottom of the table.

### Findings

- **Arithmetic** is about 2.5x faster on small values, stored in the compact representation,
  and still 1.5-2x faster on values that need GMP, up to 256 bits.
- **Comparisons** take an almost constant ~50 ns at any size, 4-8x less than with `Fraction`.
  This time is mostly the cost of calling into the extension, so it is close to the minimum for any operation.
  `Fraction` must instead cross-multiply its operands to order them, which gets slower as they grow.
- **Mixing with Python ints** (e.g., `r + 3`) is 3-4x faster, since `Fraction` handles such operands in Python code.
- **Construction** is 2.5-4x faster from ints, strings and floats, and 1.5x faster from large ints.
- **Conversion to float** is about 2x faster, and rounds to nearest like `float(Fraction)`.
- The **workloads**, which repeat many operations, are 3-10x faster.
  Sorting benefits from the fast comparisons, and hashing many values from the 64-bit hash computation.
- **Hashing** is 1.4-1.9x faster, and 8-10x faster on many distinct values.
  Both types must compute the inverse of the denominator modulo a large prime, which is most of the cost,
  and both avoid repeating it: `Fraction` caches its 16384 most recent hashes,
  while `Rational` caches the inverses of 256 recent denominators per thread.
  Hashing 20000 distinct values defeats both caches, which shows the cost of the computation alone.

### Results

Each row times one operation, as the best of 7 repetitions.
Times are per operation and include the interpreter overhead, such as looking up the variables.
The speed-up is the time taken by `Fraction` divided by the time taken by `Rational`,
so values above 1 favour `Rational`.
Results vary by about 10% between runs.

The operands are:

| Operands | Description |
| --- | --- |
| small | `3/7` and `-5/11`, stored in the compact representation, as are the results |
| medium | Between 2^26 and 2^30, still in the compact representation, but most results need GMP |
| 64-bit | Around 2^64, stored as GMP rationals |
| 256-bit | Around 2^256, stored as GMP rationals |
| growing | Start small and grow during the computation |

Measured with Python 3.14.10 on Linux, with an Intel Core i7-1185G7,
building the bindings with `--config=py` from the 0.0.3 development version of lightrat.

| Benchmark | Operands | Fraction | Rational | Speed-up |
| --- | --- | ---: | ---: | ---: |
| **Arithmetic and comparisons** | | | | |
| Addition | small | 349 ns | 144 ns | 2.4x |
| Subtraction | small | 340 ns | 145 ns | 2.3x |
| Multiplication | small | 380 ns | 151 ns | 2.5x |
| Division | small | 408 ns | 169 ns | 2.4x |
| Equality | small | 210 ns | 51.4 ns | 4.1x |
| Less than | small | 254 ns | 50.5 ns | 5.0x |
| Addition | medium | 450 ns | 246 ns | 1.8x |
| Subtraction | medium | 442 ns | 233 ns | 1.9x |
| Multiplication | medium | 467 ns | 253 ns | 1.8x |
| Division | medium | 524 ns | 255 ns | 2.1x |
| Equality | medium | 210 ns | 50.5 ns | 4.2x |
| Less than | medium | 284 ns | 51.4 ns | 5.5x |
| Addition | 64-bit | 555 ns | 295 ns | 1.9x |
| Subtraction | 64-bit | 545 ns | 286 ns | 1.9x |
| Multiplication | 64-bit | 684 ns | 402 ns | 1.7x |
| Division | 64-bit | 726 ns | 398 ns | 1.8x |
| Equality | 64-bit | 225 ns | 54.6 ns | 4.1x |
| Less than | 64-bit | 352 ns | 54.9 ns | 6.4x |
| Addition | 256-bit | 1.85 µs | 974 ns | 1.9x |
| Subtraction | 256-bit | 1.79 µs | 1.02 µs | 1.8x |
| Multiplication | 256-bit | 2.58 µs | 1.71 µs | 1.5x |
| Division | 256-bit | 2.83 µs | 1.76 µs | 1.6x |
| Equality | 256-bit | 224 ns | 53.3 ns | 4.2x |
| Less than | 256-bit | 475 ns | 54.8 ns | 8.7x |
| **Unary operations** | | | | |
| Negation | small | 231 ns | 95.6 ns | 2.4x |
| Absolute value | small | 236 ns | 117 ns | 2.0x |
| Hash | small | 114 ns | 75.4 ns | 1.5x |
| Conversion to string | small | 174 ns | 76.7 ns | 2.3x |
| Negation | medium | 230 ns | 101 ns | 2.3x |
| Absolute value | medium | 252 ns | 124 ns | 2.0x |
| Hash | medium | 136 ns | 71.2 ns | 1.9x |
| Conversion to string | medium | 204 ns | 108 ns | 1.9x |
| Negation | 64-bit | 250 ns | 115 ns | 2.2x |
| Absolute value | 64-bit | 238 ns | 158 ns | 1.5x |
| Hash | 64-bit | 146 ns | 93.9 ns | 1.6x |
| Conversion to string | 64-bit | 232 ns | 193 ns | 1.2x |
| Negation | 256-bit | 232 ns | 117 ns | 2.0x |
| Absolute value | 256-bit | 232 ns | 149 ns | 1.6x |
| Hash | 256-bit | 157 ns | 110 ns | 1.4x |
| Conversion to string | 256-bit | 439 ns | 359 ns | 1.2x |
| **Mixed with int** | | | | |
| Addition of an int | small | 719 ns | 188 ns | 3.8x |
| Multiplication by an int | small | 751 ns | 183 ns | 4.1x |
| Comparison with an int | small | 260 ns | 85.3 ns | 3.1x |
| **Construction** | | | | |
| From an int | small | 220 ns | 83.7 ns | 2.6x |
| From numerator and denominator | small | 304 ns | 104 ns | 2.9x |
| From numerator and denominator | 64-bit | 455 ns | 301 ns | 1.5x |
| From a string | small | 1.21 µs | 298 ns | 4.1x |
| From a float | small | 453 ns | 130 ns | 3.5x |
| Conversion to float | small | 102 ns | 50.8 ns | 2.0x |
| **Workloads** | | | | |
| Sum of 1000 values | small | 623 µs | 166 µs | 3.8x |
| Harmonic number H(200) | growing | 205 µs | 57.3 µs | 3.6x |
| Sorting 1000 values | small | 2.44 ms | 462 µs | 5.3x |
| Hashing 20000 values | small | 25.2 ms | 3.17 ms | 7.9x |
| Determinant of a 10x10 matrix | growing | 362 µs | 110 µs | 3.3x |

The workloads are:

- **Sum of 1000 values**: adds up 1000 fractions whose denominators divide 840, so the partial sums stay small.
- **Harmonic number H(200)**: computes 1/1 + 1/2 + ... + 1/200, whose denominator has 89 digits.
- **Sorting 1000 values**: sorts 1000 fractions with numerators and denominators up to 1000.
- **Hashing 20000 values**: hashes 20000 distinct fractions with numerators and denominators up to 10^6,
  more than `Fraction` can cache.
- **Determinant of a 10x10 matrix**: Gaussian elimination on a matrix of integers between -9 and 9.

### Running the benchmarks

```bash
bazel run --config=py //benchmarks:bench_python_fraction
```

The script prints the table above in Markdown.
It accepts `--repeat` and `--min-time` to tune the accuracy, and `--filter` to run only some benchmarks,
e.g., `--filter workloads`.
Before timing each operation, it checks that `Rational` and `Fraction` produce the same result.

## C++

The C++ benchmarks in the `benchmarks` folder use [Google Benchmark](https://github.com/google/benchmark)
to measure the arithmetic operations, the hash and the internal store of GMP values,
and to compare alternative implementations of some of them. Run them with the `bench` configuration, e.g.,

```bash
bazel run --config=bench //benchmarks:bench_binary_op_32
```
