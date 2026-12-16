/**
 * @author TendTo (https://github.com/TendTo)
 * @copyright 2026 lightrat
 * @licence Apache-2.0 license
 * @file
 */
#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <limits>
#include <unordered_set>

#include "lightrat/hash.h"

// Negative numerators used to be sign-extended before interleaving their bits, causing many collisions.
TEST(TestHash, HashIntPairIsInjectiveOnSample) {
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
