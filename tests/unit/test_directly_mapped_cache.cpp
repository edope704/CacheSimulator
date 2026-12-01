#include <gtest/gtest.h>

#include <cstdint>
#include <cstring>
#include <memory>

#include "common.hpp"
#include "directly_mapped_cache.hpp"
#include "main_mem.hpp"

class DirectlyMappedCacheTest : public ::testing::Test {
 protected:
  void SetUp() override {
    mem_ = std::make_unique<MainMemory>();
    cache_ = std::make_unique<DirectlyMappedCache>();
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
  std::unique_ptr<DirectlyMappedCache> cache_;
};

TEST_F(DirectlyMappedCacheTest, ColdReadFetchesLineFromMainMemoryAndCachesIt) {
  WriteBackingMemory(0x0040u, 0x11223344u);
  WriteBackingMemory(0x0044u, 0x55667788u);

  EXPECT_EQ(cache_->read(0x0040u), 0x11223344u);

  // Mutate backing memory behind the cache's back: a hit must still return cached bytes
  WriteBackingMemory(0x0040u, 0xAAAAAAAAu);
  WriteBackingMemory(0x0044u, 0xBBBBBBBBu);
  EXPECT_EQ(cache_->read(0x0040u), 0x11223344u);
  EXPECT_EQ(cache_->read(0x0044u), 0x55667788u);
}

TEST_F(DirectlyMappedCacheTest, NewlyConstructedCacheHasNoStaleValidLines) {
  auto raw = std::make_unique<unsigned char[]>(sizeof(DirectlyMappedCache));
  std::memset(raw.get(), 0, sizeof(DirectlyMappedCache));

  // Populate first instance at address 0x0000, then destroy it without zeroing storage
  DirectlyMappedCache* first = new (raw.get()) DirectlyMappedCache;
  first->initialize(mem_.get());
  WriteBackingMemory(0x0000u, 0xCAFEBABEu);
  EXPECT_EQ(first->read(0x0000u), 0xCAFEBABEu);
  first->~DirectlyMappedCache();

  // Construct a new instance in the reused storage; it must not treat stale data as valid
  WriteBackingMemory(0x0000u, 0xDEADBEEFu);
  DirectlyMappedCache* second = new (raw.get()) DirectlyMappedCache;
  second->initialize(mem_.get());
  EXPECT_EQ(second->read(0x0000u), 0xDEADBEEFu);
  second->~DirectlyMappedCache();
}

TEST_F(DirectlyMappedCacheTest, WriteMissWritesThroughWithoutAllocatingLine) {
  cache_->write(0x0100u, 0xDEADBEEFu);
  EXPECT_EQ(ReadBackingMemory(0x0100u), 0xDEADBEEFu);

  // Because write miss does not allocate, mutating backing memory must be visible on read
  WriteBackingMemory(0x0100u, 0x12345678u);
  EXPECT_EQ(cache_->read(0x0100u), 0x12345678u);
}

TEST_F(DirectlyMappedCacheTest, WriteHitUpdatesBothCacheAndMainMemory) {
  WriteBackingMemory(0x0200u, 0x00000001u);
  EXPECT_EQ(cache_->read(0x0200u), 0x00000001u);  // Bring line into cache

  cache_->write(0x0200u, 0xCAFE1234u);
  EXPECT_EQ(ReadBackingMemory(0x0200u), 0xCAFE1234u);

  // Subsequent read must hit in cache rather than reading backdoor update
  WriteBackingMemory(0x0200u, 0x99999999u);
  EXPECT_EQ(cache_->read(0x0200u), 0xCAFE1234u);
}

TEST_F(DirectlyMappedCacheTest, SameIndexDifferentTagCausesConflictEviction) {
  constexpr uint32_t addr_a = 0x0000u;  // index = 0, tag = 0
  constexpr uint32_t addr_b = 0x8000u;  // index = 0, tag = 1 (512 * 64 = 0x8000)

  WriteBackingMemory(addr_a, 0x11111111u);
  WriteBackingMemory(addr_b, 0x22222222u);

  EXPECT_EQ(cache_->read(addr_a), 0x11111111u);
  EXPECT_EQ(cache_->read(addr_b), 0x22222222u);  // Evicts addr_a

  // Verify addr_a was evicted by mutating main memory and checking read reloads it
  WriteBackingMemory(addr_a, 0x33333333u);
  EXPECT_EQ(cache_->read(addr_a), 0x33333333u);
}

TEST_F(DirectlyMappedCacheTest, All512DistinctIndicesCoexistWithoutConflict) {
  for (uint32_t index = 0; index < N_CACHE_LINES; ++index) {
    const uint32_t addr = index * CACHE_LINE_SIZE;
    WriteBackingMemory(addr, 0xA0000000u + index);
    EXPECT_EQ(cache_->read(addr), 0xA0000000u + index);
  }

  // Overwrite backing memory and confirm all 512 lines still hit in cache
  for (uint32_t index = 0; index < N_CACHE_LINES; ++index) {
    const uint32_t addr = index * CACHE_LINE_SIZE;
    WriteBackingMemory(addr, 0x0u);
    EXPECT_EQ(cache_->read(addr), 0xA0000000u + index);
  }
}

#ifdef ENABLE_CACHE_STATS
TEST_F(DirectlyMappedCacheTest, TracksReadWriteAndTotalHitRatesAccurately) {
  EXPECT_FLOAT_EQ(cache_->get_total_hit_rate(), 0.0f);
  EXPECT_FLOAT_EQ(cache_->get_read_hitrate(), 0.0f);
  EXPECT_FLOAT_EQ(cache_->get_write_hitrate(), 0.0f);

  cache_->read(0x0000u);            // Read miss
  cache_->read(0x0000u);            // Read hit
  cache_->write(0x0000u, 0x1234u);  // Write hit
  cache_->write(0x0040u, 0x5678u);  // Write miss

  EXPECT_FLOAT_EQ(cache_->get_read_hitrate(), 0.5f);
  EXPECT_FLOAT_EQ(cache_->get_write_hitrate(), 0.5f);
  EXPECT_FLOAT_EQ(cache_->get_total_hit_rate(), 0.5f);
}
#endif
