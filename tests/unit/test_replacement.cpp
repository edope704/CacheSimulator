#include <gtest/gtest.h>

#include <array>
#include <cstdint>

#include "common.hpp"
#include "replacement.hpp"

TEST(LeastRecentlyUsedTest, DefaultConstructorSupportsAllCacheLines) {
  LeastRecentlyUsed lru;
  const uint16_t initial_victim = lru.select_victim();
  EXPECT_EQ(initial_victim, N_CACHE_LINES - 1);

  lru.record_access(initial_victim);
  EXPECT_EQ(lru.select_victim(), N_CACHE_LINES - 2);
}

TEST(LeastRecentlyUsedTest, EvictsLeastRecentlyAccessedWay) {
  LeastRecentlyUsed lru;
  lru.SetWays(4);

  // Initial order is [0, 1, 2, 3], with back() == 3 as least recently used
  EXPECT_EQ(lru.select_victim(), 3u);

  // Simulate filling all 4 ways in victim order
  for (int i = 0; i < 4; ++i) {
    uint16_t victim = lru.select_victim();
    lru.record_access(victim);
  }

  // Fill order was 3, 2, 1, 0 -> MRU=0, LRU=3
  EXPECT_EQ(lru.select_victim(), 3u);

  // Touching way 3 promotes it to MRU -> LRU becomes 2
  lru.record_access(3);
  EXPECT_EQ(lru.select_victim(), 2u);

  // Repeated access to current MRU (3) must not disturb victim (2)
  lru.record_access(3);
  EXPECT_EQ(lru.select_victim(), 2u);

  // Access 2 and 1 -> LRU becomes 0
  lru.record_access(2);
  lru.record_access(1);
  EXPECT_EQ(lru.select_victim(), 0u);
}

TEST(LeastRecentlyUsedTest, HandlesBoundaryAndOutOfRangeWays) {
  LeastRecentlyUsed lru;

  lru.SetWays(0);
  EXPECT_EQ(lru.select_victim(), 0u);
  lru.record_access(0);
  EXPECT_EQ(lru.select_victim(), 0u);

  lru.SetWays(1);
  EXPECT_EQ(lru.select_victim(), 0u);
  lru.record_access(0);
  EXPECT_EQ(lru.select_victim(), 0u);

  lru.SetWays(4);
  const uint16_t victim_before = lru.select_victim();
  lru.record_access(999);  // Out of range: must be safely ignored
  EXPECT_EQ(lru.select_victim(), victim_before);
}

TEST(LeastRecentlyUsedTest, ReconfiguringWaysResetsRecencyState) {
  LeastRecentlyUsed lru;
  lru.SetWays(4);
  lru.record_access(3);
  lru.record_access(2);

  lru.SetWays(4);
  EXPECT_EQ(lru.select_victim(), 3u);
}

TEST(RandomReplacementTest, AlwaysSelectsWithinConfiguredWays) {
  RandomReplacement random;
  for (uint16_t ways : std::array<uint16_t, 3>{1u, 4u, N_CACHE_LINES}) {
    random.SetWays(ways);
    for (int trial = 0; trial < 500; ++trial) {
      EXPECT_LT(random.select_victim(), ways);
    }
  }
}

TEST(RandomReplacementTest, ZeroWaysReturnsZeroSafely) {
  RandomReplacement random;
  random.SetWays(0);
  random.record_access(0);
  EXPECT_EQ(random.select_victim(), 0u);
}
