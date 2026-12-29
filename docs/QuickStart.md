# Quick start

lightrat is a small, exact rational-number library built for fast arithmetic on small values and reliable fallback handling for larger values. The same API is available in C++ and Python, and it supports normalization, comparisons, and special values such as infinity and NaN.

## Core ideas

- Rational values are always kept in canonical form.
- Small rationals are stored compactly.
- Larger values automatically fall back to [GMP](https://gmplib.org/)-backed arithmetic.
- Special values are supported by default: `inf`, `-inf`, and `nan`.

### Python

Install the Python bindings via pip or similar package managers:

```bash
pip install lightrat
# or
uv add lightrat
```

To verify that the installation was successful, run

```shell
# Linux / macOS
python3 -m lightrat
# Windows
py -m lightrat
```

Then, create a script like the following

```python
# script.py file

from lightrat import Rational

# Construct values from pair of integers, strings or floats.
a = Rational(1, 3)
b = Rational("3/4")
c = Rational(0.25)    # Floats are converted exactly

print(a)              # 1/3
print(a + b)          # 13/12
print(a - b)          # -5/12
print(a * c)          # 1/12
print(a / b)          # 4/9
print(a < b)          # True
print(6.4 <= c)       # False
print(a == "2/6")     # True

# Useful predicates.
print(Rational(4, 2).is_integer)   # True
print(Rational(0, 0).is_nan)       # True
print(Rational.infinity().str())   # inf
print(Rational.ninfinity().str())  # -inf
```

Run the script via python:

```bash
# Linux / macOS
python3 script.py
# Windows
py script.py
```

### C++

Install the C++ library from source:

```bash
git clone https://github.com/TendTo/lightrat.git
cd lightrat

# Linux / macOS
bazel run //lightrat:install -- --destdir=$(pwd)/build
# Windows (PowerShell)
bazel run //lightrat:install -- --destdir="$PWD\build"
```

Then, create a source file like the following

```cpp
// main.cpp

#include <iostream>
#include <lightrat/lightrat.hpp>

int main() {
  lightrat::Rational<> a{1, 3};
  lightrat::Rational<> b{"3/4"};

  auto sum = a + b;
  auto product = a * b;

  std::cout << a.str() << "\n";                    // 1/3
  std::cout << sum.str() << "\n";                  // 13/12
  std::cout << product.str() << "\n";              // 1/4
  std::cout << std::boolalpha << (a < b) << "\n";  // true

  auto inf = lightrat::Rational<>::infinity();
  std::cout << inf.str() << "\n";  // inf
}
```

Compile and run the resulting binary.
The [GMP development headers must be installed](Installation.md#gmp-headers), but GMP itself is already contained in the library.

```bash
# Replace g++ with clang++ to use Clang
g++ -std=c++20 -Ibuild/include main.cpp build/lib/liblightrat.a -o example
./example
```

See the [installation guide](Installation.md) for linking the shared library, Bazel projects and the available build options.

## Working with special values and predicates

Both APIs expose predicates for common checks:

```python
from lightrat import Rational

value = Rational(-6, 8)
print(value.str())      # -3/4
print(value.is_neg)     # True
print(value.is_nonzero) # True
print(value.is_integer) # False
print(value.abs().str()) # 3/4

print(Rational(1, 0).is_infinity) # True
print(Rational(0, 0).is_nan)      # True
```

```cpp
lightrat::Rational<> value{-6, 8};
assert(value.str() == "-3/4");
assert(value.is_neg());
assert(value.is_nonzero());
assert(!value.is_integer());
assert(value.absed().str() == "3/4");

assert(lightrat::Rational<>::infinity().is_infinity());
assert(lightrat::Rational<>::nan().is_nan());
```

## Exact conversions

Values are never rounded behind your back.
Python ints of any size and floats are converted exactly, so a float that only approximates a fraction stays distinct from it:

```python
import math
from fractions import Fraction
from lightrat import Rational

print(Rational(2**100) + 1)          # 1267650600228229401496703205377
print(Rational(0.1))                 # 3602879701896397/36028797018963968
print(Rational(1, 3) == 1 / 3)       # False
print(Rational("1/10") == 0.1)       # False

# Rounding and conversions follow the usual Python rules
print(math.floor(Rational(-7, 2)))   # -4
print(int(Rational(-7, 2)))          # -3
print(float(Rational(1, 4)))         # 0.25
print(Rational(-6, 8).num, Rational(-6, 8).den)  # -3 4

# The hash matches Python's numeric types, so Rationals can be mixed with them in sets and dicts
print(hash(Rational(1, 2)) == hash(0.5) == hash(Fraction(1, 2)))  # True
print(Rational(3) in {3})            # True
```

In C++, any integral type can be used, denominators can be negative, and conversions to integers are exact,
throwing `lightrat::errors::conversion_error` when the value does not fit:

```cpp
using Rational = lightrat::Rational<>;

Rational a{3LL, -4};                                    // -3/4
Rational b{std::numeric_limits<std::uint64_t>::max()};  // stored with GMP
auto i = static_cast<std::int64_t>(Rational{-7, 2});    // -3, truncated towards zero
auto d = static_cast<double>(a);                        // -0.75
std::string s = (b + 1).str();                          // "18446744073709551616"

try {
  auto u = static_cast<std::uint32_t>(Rational{-5});
} catch (const lightrat::errors::conversion_error& e) {
  std::cerr << e.what() << std::endl;  // -5 does not fit in an unsigned integer
}
```

## Special values and strict variants

Infinity and NaN follow the IEEE 754 rules of floating-point numbers:

```python
print(Rational(1) / 0)                         # inf
print(Rational.infinity() - Rational.infinity())  # nan
print(Rational.nan() == Rational.nan())        # False
```

In C++, the template parameters `Rational<Infinity, NaN>` can disable either special value.
The operations that would produce it throw `lightrat::errors::infinity_error` or `lightrat::errors::nan_error` instead,
and invalid strings throw `lightrat::errors::string_parsing_error` instead of producing NaN:

```cpp
using Strict = lightrat::Rational<false, false>;

try {
  Strict r = Strict{1} / Strict{0};
} catch (const lightrat::errors::infinity_error& e) {
  std::cerr << e.what() << std::endl;  // Infinity is not enabled for this Rational type.
}
```

## Typical operations

lightrat supports the standard operations you would expect from a rational-number type:

- construction from integers of any size, strings, and floating-point values, all converted exactly
- exact addition, subtraction, multiplication, and division
- comparison against other rationals, integers, strings, or floats
- normalization and simplification of fractions, applied upon construction
- conversion to strings, integers, floating-point values and GMP types
- detection of zero, sign, integer, infinity, and NaN states
- hashing, consistent with equality and, in Python, with the built-in numeric types

That is enough to begin using lightrat for exact numeric calculations, symbolic math helpers, and any code that needs rational arithmetic without floating-point rounding errors.
See the [class documentation](https://tendto.github.io/lightrat/classlightrat_1_1Rational.html) to know more.
