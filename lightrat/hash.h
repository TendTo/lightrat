/**
 * @author TendTo (https://github.com/TendTo)
 * @copyright 2026 lightrat
 * @licence Apache License 2.0
 * @file
 * Utility hash functions.
 */
#pragma once

#include <gmp.h>
#include <gmpxx.h>

#include <bit>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <iterator>

/**
 * Hash specialization for GMP integer types.
 * The size of the mpz_t is negative for negative numbers.
 * Including it in the hash ensures that negated numbers have different hashes.
 * @see https://gmplib.org/list-archives/gmp-discuss/2021-June/006703.html
 */
template <>
struct std::hash<mpz_t> {
  size_t operator()(const mpz_t z) const noexcept {
    std::size_t h = std::hash<decltype(z->_mp_size)>{}(z->_mp_size);
    for (std::size_t i = 0; i < mpz_size(z); ++i) h ^= std::hash<mp_limb_t>()(mpz_getlimbn(z, static_cast<int>(i)));
    return h;
  }
};

/**
 * Hash specialization for GMP rational types.
 * It combines the hashes of the numerator and denominator using a bitwise XOR,
 * after rotating the hash of the denominator right by half the width of `std::size_t`.
 */
template <>
struct std::hash<mpq_t> {
  size_t operator()(const mpq_t q) const noexcept {
    return std::hash<mpz_t>()(mpq_numref(q)) ^ std::rotr(std::hash<mpz_t>()(mpq_denref(q)), 4 * sizeof(std::size_t));
  }
};

/** Hash specialization for GMP integer types for C++ wrapper classes. */
template <>
struct std::hash<mpz_class> {
  size_t operator()(const mpz_class& z) const noexcept { return std::hash<mpz_t>()(z.get_mpz_t()); }
};

/** Hash specialization for GMP rational types for C++ wrapper classes. */
template <>
struct std::hash<mpq_class> {
  size_t operator()(const mpq_class& q) const noexcept { return std::hash<mpq_t>()(q.get_mpq_t()); }
};

namespace lightrat {

/**
 * Hash a pair of a 32-bit signed numerator and a 32-bit unsigned denominator.
 * If `std::size_t` is 64 bits wide, the bits of the two integers are interleaved into a single 64-bit value,
 * so that neither the numerator nor the denominator is favoured and every pair has a unique hash.
 * Otherwise, the two values are combined in a 64-bit integer and mixed down to the size of `std::size_t`.
 * @note The numerator is reinterpreted as an unsigned 32-bit value before being widened,
 * so that negative numerators are not sign-extended into the upper half of the 64-bit value.
 * @see https://chromium.googlesource.com/chromium/src/base/+/e0998c057ffcbb6a47f867fe7e760856a8a88bc3/hash.h
 * @see https://stackoverflow.com/a/39490836
 * @param num The numerator.
 * @param den The denominator.
 * @return The hash of the pair.
 */
inline std::size_t hash_int_pair(const std::int32_t num, const std::uint32_t den) noexcept {
  static_assert(sizeof(std::size_t) == 4 || sizeof(std::size_t) == 8, "size_t must be either 32 or 64 bits");
  auto x = static_cast<std::uint64_t>(static_cast<std::uint32_t>(num));
  auto y = static_cast<std::uint64_t>(den);
  if constexpr (sizeof(std::size_t) == sizeof(std::uint32_t)) {
    // From Chromium: multiply by an odd random number, add a random number and take the upper bits.
    const std::uint64_t hash64 = (x << 32) | y;
    constexpr std::uint64_t odd_random = 481046412ULL << 32 | 1025306955ULL;
    constexpr std::uint32_t shift_random = 10121U << 16;
    return static_cast<std::size_t>((hash64 * odd_random + shift_random) >> 32);
  } else {
    // Interleave the bits of x and y (Morton code).
    // In principle, we could just do `return (x << 32) | y;`,
    // but by interweaving the bits we do not favour the denominator too strongly over the numerator.
    // Depending on the implementation of the hash table,
    // this could save a lot of space at the cost of a few more CPU cycles.
    constexpr std::uint64_t mask[] = {0x5555555555555555, 0x3333333333333333, 0x0F0F0F0F0F0F0F0F,
                                      0x00FF00FF00FF00FF, 0x0000FFFF0000FFFF};
    constexpr std::uint64_t shift[] = {1, 2, 4, 8, 16};
    static_assert(std::size(mask) == std::size(shift), "mask and shift must have the same size");
    for (std::size_t i = std::size(shift); i-- > 0;) {
      x = (x | (x << shift[i])) & mask[i];
      y = (y | (y << shift[i])) & mask[i];
    }
    return static_cast<std::size_t>(x | (y << 1));
  }
}

}  // namespace lightrat
