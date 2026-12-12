/**
 * @file tests/unit/test_utility_from_hex.cpp
 * @brief Test util::from_hex bounds.
 *
 * apollo-lts: adapted from the regression test in Sunshine commit f86c4c9c1 (tests/unit/test_utility.cpp).
 */
#include "../tests_common.h"

// standard includes
#include <array>
#include <cstdint>

// local includes
#include "src/utility.h"

TEST(UtilityFromHexBoundsTest, LongInputKeepsTheLowOrderBytes) {
  EXPECT_EQ(util::from_hex<std::uint32_t>("123456789A"), util::endian::little(std::uint32_t {0x3456789A}));
  EXPECT_EQ(util::from_hex<std::uint32_t>("123456789A", true), util::endian::big(std::uint32_t {0x3456789A}));
}

TEST(UtilityFromHexBoundsTest, VeryLongInputDoesNotOverflowTheTarget) {
  const std::string hex(4096, 'f');
  EXPECT_EQ(util::from_hex<std::uint32_t>(hex), std::uint32_t {0xFFFFFFFF});
  const auto bytes = util::from_hex<std::array<std::uint8_t, 2>>(hex, true);
  EXPECT_EQ(bytes, (std::array<std::uint8_t, 2> {0xFF, 0xFF}));
}

TEST(UtilityFromHexBoundsTest, ShortInputPadsUnusedBytesWithZeros) {
  EXPECT_EQ(util::from_hex<std::uint64_t>("ABCD", true), util::endian::big(std::uint64_t {0xABCD}));
}
