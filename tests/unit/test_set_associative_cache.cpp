#include <gtest/gtest.h>

#include <cstdint>
#include <cstring>
#include <memory>

#include "common.hpp"
#include "main_mem.hpp"
#include "replacement.hpp"
#include "set_associative_cache.hpp"

class SetAssociativeCacheLRUTest : public ::testing::Test {
 protected:
  void SetUp() override {
    mem_ = std::make_unique<MainMemory>();
    cache_ = std::make_unique<SetAssociativeCache<LeastRecentlyUsed>>();
    cache_->initialize(mem_.get());
  }

  void WriteBackingMemory(uint32_t address, uint32_t value) {
    mem_->write(address, sizeof(uint32_t), reinterpret_cast<uint8_t*>(&value));
  }

  uint32_t ReadBackingMemory(uint32_t address) {
    uint32_t value = 0;
    mem_->read(address, sizeof(uint32_t), reinterpret_cast<uint8_t*>(&value));
    return value;
  }

  std::unique_ptr<MainMemory> mem_;
  std::unique_ptr<SetAssociativeCache<LeastRecentlyUsed>> cache_;
};

TEST_F(SetAssociativeCacheLRUTest, NewlyConstructedCacheHasNoStaleValidLines) {
  using CacheType = SetAssociativeCache<LeastRecentlyUsed>;
  auto raw = std::make_unique<unsigned char[]>(sizeof(CacheType));
  std::memset(raw.get(), 0, sizeof(CacheType));

  CacheType* first = new (raw.get()) CacheType;
  first->initialize(mem_.get());
  WriteBackingMemory(0x0000u, 0x13572468u);
  EXPECT_EQ(first->read(0x0000u), 0x13572468u);
  first->~CacheType();

  WriteBackingMemory(0x0000u, 0x99887766u);
  CacheType* second = new (raw.get()) CacheType;
  second->initialize(mem_.get());
  EXPECT_EQ(second->read(0x0000u), 0x99887766u);
  second->~CacheType();
}

TEST_F(SetAssociativeCacheLRUTest, HoldsAllFourWaysInSameSetWithoutEviction) {
  // Stride of 0x1000 (64 sets * 64 bytes) maps every address to Set 0
  constexpr uint32_t stride = SET_ASSOCIATIVE_CACHE_N_SETS * CACHE_LINE_SIZE;
  for (uint32_t way = 0; way < SET_ASSOCIATIVE_CACHE_N_WAYS; ++way) {
    const uint32_t addr = way * stride;
    WriteBackingMemory(addr, 0x100u + way);
    EXPECT_EQ(cache_->read(addr), 0x100u + way);
  }

  // Mutate main memory: all 4 ways must remain resident and serve cached values
  for (uint32_t way = 0; way < SET_ASSOCIATIVE_CACHE_N_WAYS; ++way) {
    const uint32_t addr = way * stride;
    WriteBackingMemory(addr, 0xFFFFFFFFu);
    EXPECT_EQ(cache_->read(addr), 0x100u + way);
  }
}

TEST_F(SetAssociativeCacheLRUTest, EvictsLeastRecentlyUsedWayWhenSetIsFull) {
  constexpr uint32_t stride = SET_ASSOCIATIVE_CACHE_N_SETS * CACHE_LINE_SIZE;  // 0x1000
  constexpr uint32_t addr0 = 0u * stride;
  constexpr uint32_t addr1 = 1u * stride;
  constexpr uint32_t addr2 = 2u * stride;
  constexpr uint32_t addr3 = 3u * stride;
  constexpr uint32_t addr4 = 4u * stride;

  WriteBackingMemory(addr0, 0xA0u);
  WriteBackingMemory(addr1, 0xA1u);
  WriteBackingMemory(addr2, 0xA2u);
  WriteBackingMemory(addr3, 0xA3u);
  WriteBackingMemory(addr4, 0xA4u);

  EXPECT_EQ(cache_->read(addr0), 0xA0u);
  EXPECT_EQ(cache_->read(addr1), 0xA1u);
  EXPECT_EQ(cache_->read(addr2), 0xA2u);
  EXPECT_EQ(cache_->read(addr3), 0xA3u);

  // Touch addr0 so it becomes MRU; addr1 becomes the LRU victim
  EXPECT_EQ(cache_->read(addr0), 0xA0u);

  // Loading 5th line in Set 0 must evict addr1
  EXPECT_EQ(cache_->read(addr4), 0xA4u);

  // Mutate backing memory for all 5 addresses
  WriteBackingMemory(addr0, 0xB0u);
  WriteBackingMemory(addr1, 0xB1u);
  WriteBackingMemory(addr2, 0xB2u);
  WriteBackingMemory(addr3, 0xB3u);
  WriteBackingMemory(addr4, 0xB4u);

  // addr0, addr2, addr3, addr4 should still hit (old cached values)
  EXPECT_EQ(cache_->read(addr0), 0xA0u);
  EXPECT_EQ(cache_->read(addr2), 0xA2u);
  EXPECT_EQ(cache_->read(addr3), 0xA3u);
  EXPECT_EQ(cache_->read(addr4), 0xA4u);

  // addr1 was evicted, so it must reload the updated backing value
  EXPECT_EQ(cache_->read(addr1), 0xB1u);
}

TEST_F(SetAssociativeCacheLRUTest, WriteHitUpdatesRecencyAndWritesThrough) {
  constexpr uint32_t stride = SET_ASSOCIATIVE_CACHE_N_SETS * CACHE_LINE_SIZE;
  constexpr uint32_t addr0 = 0u * stride;
  constexpr uint32_t addr1 = 1u * stride;
  constexpr uint32_t addr2 = 2u * stride;
  constexpr uint32_t addr3 = 3u * stride;
  constexpr uint32_t addr4 = 4u * stride;

  WriteBackingMemory(addr0, 0x10u);
  WriteBackingMemory(addr1, 0x11u);
  WriteBackingMemory(addr2, 0x12u);
  WriteBackingMemory(addr3, 0x13u);
  WriteBackingMemory(addr4, 0x14u);

  cache_->read(addr0);
  cache_->read(addr1);
  cache_->read(addr2);
  cache_->read(addr3);

  // Write hit to oldest line (addr0) promotes it to MRU and writes through
  cache_->write(addr0, 0x90u);
  EXPECT_EQ(ReadBackingMemory(addr0), 0x90u);

  // Loading addr4 should evict addr1 instead of addr0
  EXPECT_EQ(cache_->read(addr4), 0x14u);

  WriteBackingMemory(addr0, 0xFFu);
  WriteBackingMemory(addr1, 0xFFu);
  EXPECT_EQ(cache_->read(addr0), 0x90u);  // Still cached
  EXPECT_EQ(cache_->read(addr1), 0xFFu);  // Reloaded from memory
}

TEST_F(SetAssociativeCacheLRUTest, SetsAreIndependent) {
  constexpr uint32_t stride = SET_ASSOCIATIVE_CACHE_N_SETS * CACHE_LINE_SIZE;
  constexpr uint32_t set1_addr = 0x0040u;  // Set 1

  WriteBackingMemory(set1_addr, 0x77777777u);
  EXPECT_EQ(cache_->read(set1_addr), 0x77777777u);

  // Churn Set 0 heavily with 8 distinct lines
  for (uint32_t i = 0; i < 8; ++i) {
    cache_->read(i * stride);
  }

  // Set 1 entry must remain undisturbed in cache
  WriteBackingMemory(set1_addr, 0x00000000u);
  EXPECT_EQ(cache_->read(set1_addr), 0x77777777u);
}

TEST_F(SetAssociativeCacheLRUTest, WriteMissDoesNotAllocateLine) {
  cache_->write(0x0080u, 0xABCDEF01u);
  EXPECT_EQ(ReadBackingMemory(0x0080u), 0xABCDEF01u);

  WriteBackingMemory(0x0080u, 0x10FEDCBAu);
  EXPECT_EQ(cache_->read(0x0080u), 0x10FEDCBAu);
}

TEST(SetAssociativeCacheRandomTest, HandlesEvictionsAndMaintainsDataConsistency) {
  auto mem = std::make_unique<MainMemory>();
  auto cache = std::make_unique<SetAssociativeCache<RandomReplacement>>();
  cache->initialize(mem.get());

  constexpr uint32_t stride = SET_ASSOCIATIVE_CACHE_N_SETS * CACHE_LINE_SIZE;
  for (uint32_t i = 0; i < 16; ++i) {
    cache->write(i * stride, 0x5000u + i);
  }
  for (uint32_t i = 0; i < 16; ++i) {
    EXPECT_EQ(cache->read(i * stride), 0x5000u + i);
  }
}

#ifdef ENABLE_CACHE_STATS
TEST_F(SetAssociativeCacheLRUTest, TracksHitRatesAcrossSetConflicts) {
  EXPECT_FLOAT_EQ(cache_->get_total_hit_rate(), 0.0f);

  constexpr uint32_t stride = SET_ASSOCIATIVE_CACHE_N_SETS * CACHE_LINE_SIZE;
  // 4 cold read misses
  for (uint32_t way = 0; way < SET_ASSOCIATIVE_CACHE_N_WAYS; ++way) {
    cache_->read(way * stride);
  }
  // 4 read hits
  for (uint32_t way = 0; way < SET_ASSOCIATIVE_CACHE_N_WAYS; ++way) {
    cache_->read(way * stride);
  }
  // 2 write hits + 1 write miss
  cache_->write(0u * stride, 1u);
  cache_->write(1u * stride, 2u);
  cache_->write(4u * stride, 3u);

  EXPECT_FLOAT_EQ(cache_->get_read_hitrate(), 0.5f);
  EXPECT_FLOAT_EQ(cache_->get_write_hitrate(), 2.0f / 3.0f);
  EXPECT_FLOAT_EQ(cache_->get_total_hit_rate(), 6.0f / 11.0f);
}
#endif
