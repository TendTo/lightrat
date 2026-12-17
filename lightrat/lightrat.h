/**
 * @author TendTo (https://github.com/TendTo)
 * @copyright 2026 lightrat
 * @licence Apache License 2.0
 * @file
 * C API of the lightrat library.
 *
 * The C API exposes the default rational type of the library,
 * with infinity and NaN enabled depending on how the library was built (see `LIGHTRAT_INFINITY` and `LIGHTRAT_NAN`).
 * As with GMP, every `lightrat_t` must be initialized with `lightrat_init()` before use
 * and released with `lightrat_clear()` when it is no longer needed.
 * @code
 * #include <stdio.h>
 * #include <stdlib.h>
 * #include <lightrat/lightrat.h>
 *
 * int main(void) {
 *   lightrat_t a, b;
 *   lightrat_init(a);
 *   lightrat_init(b);
 *   lightrat_set_si(a, 1, 3);
 *   lightrat_set_si(b, 3, 4);
 *   lightrat_add(a, b);  // a = 1/3 + 3/4
 *
 *   char* str = lightrat_to_str(a);
 *   printf("%s\n", str);  // 13/12
 *   free(str);
 *
 *   lightrat_clear(a);
 *   lightrat_clear(b);
 *   return 0;
 * }
 * @endcode
 */
#pragma once

#include <gmp.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/**
 * Exception specification of the C API.
 * The C API functions never let C++ exceptions escape: if an operation would throw,
 * e.g., because it would produce an infinity or NaN sentinel the library was built without,
 * `std::terminate` is called instead.
 */
#ifdef __cplusplus
#define LIGHTRAT_NOEXCEPT noexcept
#else
#define LIGHTRAT_NOEXCEPT
#endif

/*
 * Defined if the platform is big-endian.
 * It is detected automatically with GCC, Clang and compatible compilers, and every MSVC target is little-endian.
 * Define it manually only when building with a compiler that does not provide `__BYTE_ORDER__`
 * on a big-endian platform. The library checks at compile time that the resulting layout is correct.
 */
#if !defined(LIGHTRAT_WORDS_BIGENDIAN) && defined(__BYTE_ORDER__) && defined(__ORDER_BIG_ENDIAN__)
#if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
#define LIGHTRAT_WORDS_BIGENDIAN 1
#endif
#endif

/*
 * Defined if the numerator must precede the denominator in `lightrat_32_s`.
 * The least significant bit of the tagged GMP pointer must overlap the least significant bit of the denominator.
 * On little-endian platforms the least significant byte of the pointer comes first, so the denominator comes first.
 * On big-endian platforms it comes last: with 64-bit pointers it is in the second 32-bit word,
 * so the numerator comes first, while with 32-bit pointers the pointer only overlaps the first word.
 */
#if defined(LIGHTRAT_WORDS_BIGENDIAN) && UINTPTR_MAX > 0xFFFFFFFFu
#define LIGHTRAT_NUM_FIRST 1
#endif

#ifdef __cplusplus
extern "C" {
#endif

/**
 * A light rational number is a compact representation of a rational number.
 * It can represent rational numbers whose numerator and denominator have absolute values up to 2^30 - 1.
 * For larger rational numbers, it uses a pointer to a GMP rational value.
 * Since GMP values are aligned, the least significant bit of their address is always 0.
 * The denominator is shifted left by 1 bit, so that the least significant bit can be used as a tag
 * to distinguish between the two representations.
 * The infinity, negative infinity and NaN sentinels are stored as the pairs 1/0, -1/0 and 0/0 respectively.
 * @note The order of the fields depends on the byte order of the platform,
 * see the "Endianness" section of the @ref md_docs_2Installation "installation guide".
 * @note Whether the infinity and NaN sentinels are available depends on whether the library was built with
 * `LIGHTRAT_INFINITY` and `LIGHTRAT_NAN` defined. If they are not, operations that would produce them
 * call `std::terminate`, see `LIGHTRAT_NOEXCEPT`.
 */
typedef struct {
#ifdef LIGHTRAT_NUM_FIRST
  int32_t num;
  uint32_t den;
#else
  uint32_t den;
  int32_t num;
#endif
} lightrat_32_s;

/**
 * Pointer to a GMP rational value.
 * The least significant bit is set to 1 to indicate that this is a pointer to a GMP rational value.
 * This technique is called [tagged pointer](https://en.wikipedia.org/wiki/Tagged_pointer).
 */
typedef struct {
  intptr_t gmp;
} lightrat_gmp_s;

/**
 * The internal data of a light rational is a union of size 64 bits.
 * If the least bit is 1 it represents a pointer to a gmp number.
 * If the least bit is zero it is a struct consisting of a 32-bit signed numerator and a 31-bit unsigned denominator.
 */
typedef union {
  lightrat_32_s s;   ///< 32-bit representation.
  lightrat_gmp_s p;  ///< Pointer to GMP representation.
} lightrat_u;

typedef lightrat_u lightrat_t[1];  ///< A convenient type for a light rational number.
typedef lightrat_u* lightrat_ptr;  ///< A pointer to a light rational number.

/**
 * Check if a light rational number is the NaN sentinel.
 * @note A light rational number whose internal data is all zeros is NaN. Use `lightrat_init()` to initialize it to 0.
 * @param rat The light rational number to check.
 * @return true if the light rational number is NaN.
 * @return false if the light rational number is not NaN.
 */
extern bool lightrat_is_nan(const lightrat_t rat) LIGHTRAT_NOEXCEPT;
/**
 * Initialize a light rational number to 0/1.
 * Every light rational number must be initialized before use, and cleared with `lightrat_clear()` afterwards.
 * @code
 * lightrat_t rat;
 * lightrat_init(rat);
 * // ...
 * lightrat_clear(rat);
 * @endcode
 * @param rat The light rational number to initialize.
 */
extern void lightrat_init(lightrat_t rat) LIGHTRAT_NOEXCEPT;
/**
 * Clear a light rational number, freeing any allocated memory if it is represented with a GMP rational value.
 * The number is reset to 0/1, so it can still be used afterwards.
 * @pre `rat` must be initialized.
 * @param rat The light rational number to clear.
 */
extern void lightrat_clear(lightrat_t rat) LIGHTRAT_NOEXCEPT;
/**
 * Check if a light rational number is represented with a GMP rational value.
 * @param rat The light rational number to check.
 * @return true if the light rational number is represented with a GMP rational value.
 * @return false if the light rational number is represented with a 32-bit signed numerator and a 31-bit unsigned
 * denominator.
 */
extern bool lightrat_is_gmp(const lightrat_t rat) LIGHTRAT_NOEXCEPT;
/**
 * Check if a light rational number is represented with a 32-bit signed numerator and a 31-bit unsigned denominator.
 * @param rat The light rational number to check.
 * @return true if the light rational number is represented with a 32-bit signed numerator and a 31-bit unsigned
 * denominator.
 * @return false if the light rational number is represented with a GMP rational value.
 */
extern bool lightrat_is_rat32(const lightrat_t rat) LIGHTRAT_NOEXCEPT;
/**
 * Check if a light rational number is infinity (i.e., `rat == inf`).
 * @param rat The light rational number to check.
 * @return true if the light rational number is infinity.
 * @return false if the light rational number is not infinity.
 */
extern bool lightrat_is_infinity(const lightrat_t rat) LIGHTRAT_NOEXCEPT;
/**
 * Check if a light rational number is negative infinity (i.e., `rat == -inf`).
 * @param rat The light rational number to check.
 * @return true if the light rational number is negative infinity.
 * @return false if the light rational number is not negative infinity.
 */
extern bool lightrat_is_ninfinity(const lightrat_t rat) LIGHTRAT_NOEXCEPT;
/**
 * Check if a light rational number is finite (not infinity, negative infinity or NaN).
 * @param rat The light rational number to check.
 * @return true if the light rational number is finite.
 * @return false if the light rational number is infinity, negative infinity or NaN.
 */
extern bool lightrat_is_finite(const lightrat_t rat) LIGHTRAT_NOEXCEPT;
/**
 * Check if a light rational number is zero (i.e., `rat == 0`).
 * @param rat The light rational number to check.
 * @return true if the light rational number is zero.
 * @return false if the light rational number is not zero.
 */
extern bool lightrat_is_zero(const lightrat_t rat) LIGHTRAT_NOEXCEPT;
/**
 * Check if a light rational number is positive (i.e., `rat > 0`).
 * @param rat The light rational number to check.
 * @return true if the light rational number is positive.
 * @return false if the light rational number is negative or zero.
 */
extern bool lightrat_is_pos(const lightrat_t rat) LIGHTRAT_NOEXCEPT;
/**
 * Set the value of a light rational number to another light rational number.
 * @param dst The light rational number to set.
 * @param src The light rational number to copy from.
 */
extern void lightrat_set(lightrat_t dst, const lightrat_t src) LIGHTRAT_NOEXCEPT;
/**
 * Set the value of a light rational number to a pair of integers.
 * The fraction is canonicalized.
 * If the denominator is zero, the value is set to infinity, negative infinity or NaN,
 * depending on the sign of the numerator.
 * @code
 * lightrat_set_si(rat, -6, 8);  // -3/4
 * @endcode
 * @param rat The light rational number to set.
 * @param num The numerator of the rational number.
 * @param den The denominator of the rational number.
 */
extern void lightrat_set_si(lightrat_t rat, int32_t num, uint32_t den) LIGHTRAT_NOEXCEPT;
/**
 * Set the value of a light rational number to a GMP rational value, copying it.
 * @pre The GMP rational value must be initialized and canonicalized.
 * @param rat The light rational number to set.
 * @param gmp The GMP rational value to copy from.
 */
extern void lightrat_set_gmp(lightrat_t rat, const mpq_t gmp) LIGHTRAT_NOEXCEPT;
/**
 * Set the value of a light rational number to the exact value of a double.
 * Infinite and NaN doubles produce the corresponding sentinels.
 * @code
 * lightrat_set_d(rat, 0.25);  // 1/4
 * @endcode
 * @param rat The light rational number to set.
 * @param d The double to set the rational number to.
 */
extern void lightrat_set_d(lightrat_t rat, double d) LIGHTRAT_NOEXCEPT;
/**
 * Set the value of a light rational number to the infinity sentinel.
 * @param rat The light rational number to set.
 */
extern void lightrat_set_infinity(lightrat_t rat) LIGHTRAT_NOEXCEPT;
/**
 * Set the value of a light rational number to the negative infinity sentinel.
 * @param rat The light rational number to set.
 */
extern void lightrat_set_ninfinity(lightrat_t rat) LIGHTRAT_NOEXCEPT;
/**
 * Get the numerator of a light rational number in the compact representation.
 * @pre `lightrat_is_rat32(rat) && lightrat_is_finite(rat)`
 * @param rat The light rational number to get the numerator from.
 * @return The numerator of the light rational number.
 */
extern int32_t lightrat_get_num(const lightrat_t rat) LIGHTRAT_NOEXCEPT;
/**
 * Get the denominator of a light rational number in the compact representation.
 * @pre `lightrat_is_rat32(rat) && lightrat_is_finite(rat)`
 * @param rat The light rational number to get the denominator from.
 * @return The denominator of the light rational number.
 */
extern uint32_t lightrat_get_den(const lightrat_t rat) LIGHTRAT_NOEXCEPT;
/**
 * Get the GMP rational value from a light rational number.
 * The value is owned by `rat`: the pointer is invalidated when `rat` is modified or cleared.
 * @pre `lightrat_is_gmp(rat)`
 * @param rat The light rational number to get the GMP rational value from.
 * @return A pointer to the GMP rational value.
 */
extern mpq_ptr lightrat_get_gmp(const lightrat_t rat) LIGHTRAT_NOEXCEPT;
/**
 * Convert a light rational number to a GMP rational value.
 * @code
 * mpq_t q;
 * mpq_init(q);
 * lightrat_to_gmp(rat, q);
 * // ...
 * mpq_clear(q);
 * @endcode
 * @pre `lightrat_is_finite(rat)`
 * @pre `gmp` must be initialized.
 * @param rat The light rational number to convert.
 * @param gmp The GMP rational value to store the result in.
 */
extern void lightrat_to_gmp(const lightrat_t rat, mpq_t gmp) LIGHTRAT_NOEXCEPT;
/**
 * Convert a light rational number to a double, rounding towards zero if it is not exactly representable.
 * The infinity and NaN sentinels are converted to the corresponding double values.
 * @param rat The light rational number to convert.
 * @return The double representation of the light rational number.
 */
extern double lightrat_to_d(const lightrat_t rat) LIGHTRAT_NOEXCEPT;
/**
 * Compare two light rational numbers.
 * @pre Neither `rat` nor `other` is NaN.
 * @param rat The first light rational number to compare.
 * @param other The second light rational number to compare.
 * @return a negative value if `rat < other`.
 * @return 0 if `rat == other`.
 * @return a positive value if `rat > other`.
 */
extern int lightrat_compare(const lightrat_t rat, const lightrat_t other) LIGHTRAT_NOEXCEPT;
/**
 * Compare a light rational number with a GMP rational value.
 * @pre `rat` is not NaN.
 * @pre `gmp` must be initialized and canonicalized.
 * @param rat The first light rational number to compare.
 * @param gmp The GMP rational value to compare.
 * @return a negative value if `rat < gmp`.
 * @return 0 if `rat == gmp`.
 * @return a positive value if `rat > gmp`.
 */
extern int lightrat_compare_gmp(const lightrat_t rat, const mpq_t gmp) LIGHTRAT_NOEXCEPT;
/**
 * Compare a light rational number with a pair of signed integers.
 * @pre `rat` is not NaN.
 * @pre `num` and `den` must not both be zero.
 * @param rat The light rational number to compare.
 * @param num The numerator of the second value to compare.
 * @param den The denominator of the second value to compare.
 * @return a negative value if `rat < num/den`.
 * @return 0 if `rat == num/den`.
 * @return a positive value if `rat > num/den`.
 */
extern int lightrat_compare_si(const lightrat_t rat, int32_t num, uint32_t den) LIGHTRAT_NOEXCEPT;
/**
 * Compare a light rational number with a double.
 * @pre Neither `rat` nor `d` is NaN.
 * @param rat The light rational number to compare.
 * @param d The double to compare.
 * @return a negative value if `rat < d`.
 * @return 0 if `rat == d`.
 * @return a positive value if `rat > d`.
 */
extern int lightrat_compare_d(const lightrat_t rat, double d) LIGHTRAT_NOEXCEPT;
/**
 * Convert a light rational number to a string, such as `-3/4`, `2`, `inf`, `-inf` or `nan`.
 * @code
 * char* str = lightrat_to_str(rat);
 * if (str != NULL) {
 *   printf("%s\n", str);
 *   free(str);
 * }
 * @endcode
 * @note The returned string is allocated with `malloc` and must be freed by the caller.
 * @param rat The light rational number to convert.
 * @return A string representation of the light rational number, or `NULL` if the allocation fails.
 */
extern char* lightrat_to_str(const lightrat_t rat) LIGHTRAT_NOEXCEPT;
/**
 * Invert a light rational number.
 * If `rat` is zero or not finite, the result is NaN.
 * @param rat The light rational number to invert.
 */
extern void lightrat_invert(lightrat_t rat) LIGHTRAT_NOEXCEPT;
/**
 * Negate a light rational number.
 * @param rat The light rational number to negate.
 */
extern void lightrat_negate(lightrat_t rat) LIGHTRAT_NOEXCEPT;
/**
 * Add two light rational numbers.
 * The result is stored in `dst`.
 * @code
 * lightrat_add(a, b);  // a = a + b
 * @endcode
 * @param dst The first light rational number to add.
 * @param src The second light rational number to add.
 */
extern void lightrat_add(lightrat_t dst, const lightrat_t src) LIGHTRAT_NOEXCEPT;
/**
 * Subtract two light rational numbers.
 * The result is stored in `dst`.
 * @param dst The first light rational number to subtract from.
 * @param src The second light rational number to subtract.
 */
extern void lightrat_sub(lightrat_t dst, const lightrat_t src) LIGHTRAT_NOEXCEPT;
/**
 * Multiply two light rational numbers.
 * The result is stored in `dst`.
 * @param dst The first light rational number to multiply.
 * @param src The second light rational number to multiply.
 */
extern void lightrat_mul(lightrat_t dst, const lightrat_t src) LIGHTRAT_NOEXCEPT;
/**
 * Divide two light rational numbers.
 * The result is stored in `dst`.
 * Dividing by zero produces infinity, negative infinity or NaN, as with the C++ API.
 * @param dst The first light rational number to divide.
 * @param src The second light rational number to divide by.
 */
extern void lightrat_div(lightrat_t dst, const lightrat_t src) LIGHTRAT_NOEXCEPT;
/**
 * Add a GMP rational value to a light rational number.
 * The result is stored in `rat`.
 * @pre `gmp` must be initialized and canonicalized.
 * @param rat The light rational number to store the result in.
 * @param gmp The GMP rational value to add.
 */
extern void lightrat_add_gmp(lightrat_t rat, const mpq_t gmp) LIGHTRAT_NOEXCEPT;
/**
 * Subtract a GMP rational value from a light rational number.
 * The result is stored in `rat`.
 * @pre `gmp` must be initialized and canonicalized.
 * @param rat The light rational number to store the result in.
 * @param gmp The GMP rational value to subtract.
 */
extern void lightrat_sub_gmp(lightrat_t rat, const mpq_t gmp) LIGHTRAT_NOEXCEPT;
/**
 * Multiply a light rational number by a GMP rational value.
 * The result is stored in `rat`.
 * @pre `gmp` must be initialized and canonicalized.
 * @param rat The light rational number to store the result in.
 * @param gmp The GMP rational value to multiply by.
 */
extern void lightrat_mul_gmp(lightrat_t rat, const mpq_t gmp) LIGHTRAT_NOEXCEPT;
/**
 * Divide a light rational number by a GMP rational value.
 * The result is stored in `rat`.
 * @pre `gmp` must be initialized and canonicalized.
 * Dividing by zero produces infinity, negative infinity or NaN, as with the C++ API.
 * @param rat The light rational number to store the result in.
 * @param gmp The GMP rational value to divide by.
 */
extern void lightrat_div_gmp(lightrat_t rat, const mpq_t gmp) LIGHTRAT_NOEXCEPT;
/**
 * Add a pair of signed integers to a light rational number.
 * The result is stored in `rat`.
 * As with `lightrat_set_si()`, a zero denominator makes the operand an infinity or NaN.
 * @param rat The light rational number to store the result in.
 * @param num The numerator of the pair of signed integers to add.
 * @param den The denominator of the pair of signed integers to add.
 */
extern void lightrat_add_si(lightrat_t rat, int32_t num, uint32_t den) LIGHTRAT_NOEXCEPT;
/**
 * Subtract a pair of signed integers from a light rational number.
 * The result is stored in `rat`.
 * As with `lightrat_set_si()`, a zero denominator makes the operand an infinity or NaN.
 * @param rat The light rational number to store the result in.
 * @param num The numerator of the pair of signed integers to subtract.
 * @param den The denominator of the pair of signed integers to subtract.
 */
extern void lightrat_sub_si(lightrat_t rat, int32_t num, uint32_t den) LIGHTRAT_NOEXCEPT;
/**
 * Multiply a light rational number by a pair of signed integers.
 * The result is stored in `rat`.
 * As with `lightrat_set_si()`, a zero denominator makes the operand an infinity or NaN.
 * @param rat The light rational number to store the result in.
 * @param num The numerator of the pair of signed integers to multiply by.
 * @param den The denominator of the pair of signed integers to multiply by.
 */
extern void lightrat_mul_si(lightrat_t rat, int32_t num, uint32_t den) LIGHTRAT_NOEXCEPT;
/**
 * Divide a light rational number by a pair of signed integers.
 * The result is stored in `rat`.
 * As with `lightrat_set_si()`, a zero denominator makes the operand an infinity or NaN.
 * Dividing by zero produces infinity, negative infinity or NaN, as with the C++ API.
 * @param rat The light rational number to store the result in.
 * @param num The numerator of the pair of signed integers to divide by.
 * @param den The denominator of the pair of signed integers to divide by.
 */
extern void lightrat_div_si(lightrat_t rat, int32_t num, uint32_t den) LIGHTRAT_NOEXCEPT;
/**
 * Compute the hash of a light rational number.
 * Equal values always have the same hash, and the hash is the same as the one computed by the C++ API.
 * @param rat The light rational number to compute the hash of.
 * @return The hash of the light rational number.
 */
extern size_t lightrat_hash(const lightrat_t rat) LIGHTRAT_NOEXCEPT;

#ifdef __cplusplus
}
#endif
