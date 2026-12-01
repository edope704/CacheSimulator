#include <gtest/gtest.h>

#include <cstdint>
#include <cstring>
#include <memory>

#include "common.hpp"
#include "fully_associative_cache.hpp"
#include "main_mem.hpp"
#include "replacement.hpp"

class FullyAssociativeCacheLRUTest : public ::testing::Test {
 protected:
  void SetUp() override {
    mem_ = std::make_unique<MainMemory>();
    cache_ = std::make_unique<FullyAssociativeCache<LeastRecentlyUsed>>();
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
  std::unique_ptr<FullyAssociativeCache<LeastRecentlyUsed>> cache_;
};

TEST_F(FullyAssociativeCacheLRUTest, NewlyConstructedCacheHasNoStaleValidLines) {
  using CacheType = FullyAssociativeCache<LeastRecentlyUsed>;
  auto raw = std::make_unique<unsigned char[]>(sizeof(CacheType));
  std::memset(raw.get(), 0, sizeof(CacheType));

  CacheType* first = new (raw.get()) CacheType;
  first->initialize(mem_.get());
  WriteBackingMemory(0x0000u, 0x24681357u);
  EXPECT_EQ(first->read(0x0000u), 0x24681357u);
  first->~CacheType();

  WriteBackingMemory(0x0000u, 0x55667788u);
  CacheType* second = new (raw.get()) CacheType;
  second->initialize(mem_.get());
  EXPECT_EQ(second->read(0x0000u), 0x55667788u);
  second->~CacheType();
}

TEST_F(FullyAssociativeCacheLRUTest, Holds512ConflictingStrideLinesWithoutEviction) {
  // Stride of 0x1000 would conflict in both direct-mapped and 4-way set-associative caches
  constexpr uint32_t stride = 0x1000u;
  for (uint32_t i = 0; i < N_CACHE_LINES; ++i) {
    const uint32_t addr = i * stride;
    WriteBackingMemory(addr, 0xC0000000u + i);
    EXPECT_EQ(cache_->read(addr), 0xC0000000u + i);
  }

  // Overwrite main memory: all 512 lines must remain cached
  for (uint32_t i = 0; i < N_CACHE_LINES; ++i) {
    const uint32_t addr = i * stride;
    WriteBackingMemory(addr, 0u);
    EXPECT_EQ(cache_->read(addr), 0xC0000000u + i);
  }
}

TEST_F(FullyAssociativeCacheLRUTest, EvictsLeastRecentlyUsedLineOn513thInsert) {
  constexpr uint32_t stride = 0x1000u;
  for (uint32_t i = 0; i < N_CACHE_LINES; ++i) {
    WriteBackingMemory(i * stride, 0x3000u + i);
    EXPECT_EQ(cache_->read(i * stride), 0x3000u + i);
  }

  // Touch line 0 so line 1 (0x1000) becomes the LRU victim
  EXPECT_EQ(cache_->read(0u), 0x3000u);

  // Insert 513th line
  constexpr uint32_t extra_addr = N_CACHE_LINES * stride;
  WriteBackingMemory(extra_addr, 0x9999u);
  EXPECT_EQ(cache_->read(extra_addr), 0x9999u);

  // Mutate backing memory for line 0, line 1, and extra_addr
  WriteBackingMemory(0u, 0xFFFFFFFFu);
  WriteBackingMemory(stride, 0xEEEEEEEEu);
  WriteBackingMemory(extra_addr, 0xDDDDDDDDu);

  EXPECT_EQ(cache_->read(0u), 0x3000u);          // Line 0 preserved (hit)
  EXPECT_EQ(cache_->read(extra_addr), 0x9999u);  // New line cached (hit)
  EXPECT_EQ(cache_->read(stride), 0xEEEEEEEEu);  // Line 1 evicted -> reloaded
}

TEST_F(FullyAssociativeCacheLRUTest, WriteHitUpdatesCacheAndMainMemory) {
  WriteBackingMemory(0x0400u, 0x00000011u);
  EXPECT_EQ(cache_->read(0x0400u), 0x00000011u);

  cache_->write(0x0400u, 0x00000022u);
  EXPECT_EQ(ReadBackingMemory(0x0400u), 0x00000022u);

  WriteBackingMemory(0x0400u, 0x00000099u);
  EXPECT_EQ(cache_->read(0x0400u), 0x00000022u);
}

TEST_F(FullyAssociativeCacheLRUTest, WriteMissWritesThroughWithoutAllocating) {
  cache_->write(0x0500u, 0x11223344u);
  EXPECT_EQ(ReadBackingMemory(0x0500u), 0x11223344u);

  WriteBackingMemory(0x0500u, 0x55667788u);
  EXPECT_EQ(cache_->read(0x0500u), 0x55667788u);
}

TEST(FullyAssociativeCacheRandomTest, PreservesDataAcrossCapacityOverflow) {
  auto mem = std::make_unique<MainMemory>();
  auto cache = std::make_unique<FullyAssociativeCache<RandomReplacement>>();
  cache->initialize(mem.get());

  for (uint32_t i = 0; i < N_CACHE_LINES + 100u; ++i) {
    cache->write(i * CACHE_LINE_SIZE, 0x70000u + i);
  }
  for (uint32_t i = 0; i < N_CACHE_LINES + 100u; ++i) {
    EXPECT_EQ(cache->read(i * CACHE_LINE_SIZE), 0x70000u + i);
  }
}

#ifdef ENABLE_CACHE_STATS
TEST_F(FullyAssociativeCacheLRUTest, ReportsAccurateHitRatesAtFullCapacity) {
  EXPECT_FLOAT_EQ(cache_->get_total_hit_rate(), 0.0f);

  for (uint32_t i = 0; i < N_CACHE_LINES; ++i) {
    cache_->read(i * 0x1000u);  // 512 misses
  }
  for (uint32_t i = 0; i < N_CACHE_LINES; ++i) {
    cache_->read(i * 0x1000u);  // 512 hits
  }

  EXPECT_FLOAT_EQ(cache_->get_read_hitrate(), 0.5f);
  EXPECT_FLOAT_EQ(cache_->get_write_hitrate(), 0.0f);
  EXPECT_FLOAT_EQ(cache_->get_total_hit_rate(), 0.5f);
}
#endif
