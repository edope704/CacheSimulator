#include <gtest/gtest.h>

#include <cstdint>
#include <memory>
#include <string>

#include "cache.hpp"
#include "common.hpp"
#include "main_mem.hpp"
#include "memory_processor.hpp"
#include "replacement.hpp"

template <typename CacheT>
class MemoryProcessorTypedTest : public ::testing::Test {
 protected:
  void SetUp() override { processor_ = std::make_unique<MemoryProcessor<CacheT>>(); }

  std::unique_ptr<MemoryProcessor<CacheT>> processor_;
};

using AllCacheConfigurations = ::testing::Types<
    DirectlyMappedCache,
    SetAssociativeCache<LeastRecentlyUsed>,
    SetAssociativeCache<RandomReplacement>,
    FullyAssociativeCache<LeastRecentlyUsed>,
    FullyAssociativeCache<RandomReplacement>>;

TYPED_TEST_SUITE(MemoryProcessorTypedTest, AllCacheConfigurations);

TYPED_TEST(MemoryProcessorTypedTest, UnwrittenAddressesReadAsZero) {
  EXPECT_EQ(this->processor_->read(0x0000u), 0u);
  EXPECT_EQ(this->processor_->read(0x1234u), 0u);
  EXPECT_EQ(this->processor_->read(MAIN_MEM_SIZE - sizeof(uint32_t)), 0u);
}

TYPED_TEST(MemoryProcessorTypedTest, WriteThenReadAndOverwritePersistsCorrectly) {
  constexpr uint32_t addr = 0x1000u;
  // Write miss -> main memory
  this->processor_->write(addr, 0xDEADBEEFu);
  EXPECT_EQ(this->processor_->read(addr), 0xDEADBEEFu);

  // Write hit -> cache + main memory
  this->processor_->write(addr, 0xCAFEBABEu);
  EXPECT_EQ(this->processor_->read(addr), 0xCAFEBABEu);
}

TYPED_TEST(MemoryProcessorTypedTest, SubLineWordsRemainIndependentAcrossEvictions) {
  constexpr uint32_t base = 0x4000u;
  constexpr uint32_t words_per_line = CACHE_LINE_SIZE / sizeof(uint32_t);

  // Load line into cache, then write all 16 words in the 64-byte line
  (void)this->processor_->read(base);
  for (uint32_t w = 0; w < words_per_line; ++w) {
    this->processor_->write(base + w * sizeof(uint32_t), 0xABCD0000u + w);
  }

  // Force evictions by sweeping 1024 distinct lines (> 512 cache lines)
  for (uint32_t line = 1; line <= 1024; ++line) {
    const uint32_t sweep_addr = base + line * CACHE_LINE_SIZE;
    this->processor_->write(sweep_addr, line);
    EXPECT_EQ(this->processor_->read(sweep_addr), line);
  }

  // Reload original line and verify every word persisted intact in main memory
  for (uint32_t w = 0; w < words_per_line; ++w) {
    EXPECT_EQ(this->processor_->read(base + w * sizeof(uint32_t)), 0xABCD0000u + w);
  }
}

TYPED_TEST(MemoryProcessorTypedTest, SeparateInstancesHaveIsolatedState) {
  auto other = std::make_unique<MemoryProcessor<TypeParam>>();
  this->processor_->write(0x0200u, 0x11111111u);
  other->write(0x0200u, 0x22222222u);

  EXPECT_EQ(this->processor_->read(0x0200u), 0x11111111u);
  EXPECT_EQ(other->read(0x0200u), 0x22222222u);
}

TEST(CachePolymorphismSystemTest, BasePointerWorksAcrossAllArchitectures) {
  MainMemory mem;
  auto dm = std::make_unique<DirectlyMappedCache>();
  auto sa = std::make_unique<SetAssociativeCache<LeastRecentlyUsed>>();
  auto fa = std::make_unique<FullyAssociativeCache<LeastRecentlyUsed>>();

  Cache* caches[] = {dm.get(), sa.get(), fa.get()};
  for (uint32_t i = 0; i < 3; ++i) {
    caches[i]->initialize(&mem);
    const uint32_t addr = 0x2000u + i * CACHE_LINE_SIZE;
    caches[i]->write(addr, 0x55AA0000u + i);
    EXPECT_EQ(caches[i]->read(addr), 0x55AA0000u + i);
  }
}

#ifdef ENABLE_CACHE_STATS
TEST(MemoryProcessorSystemStatsTest, SequentialScanExhibitsSpatialLocality) {
  auto dm = std::make_unique<MemoryProcessor<DirectlyMappedCache>>();
  auto sa = std::make_unique<MemoryProcessor<SetAssociativeCache<LeastRecentlyUsed>>>();
  auto fa = std::make_unique<MemoryProcessor<FullyAssociativeCache<LeastRecentlyUsed>>>();

  constexpr uint32_t words_per_line = CACHE_LINE_SIZE / sizeof(uint32_t);  // 16
  for (uint32_t w = 0; w < words_per_line; ++w) {
    const uint32_t addr = 0x1000u + w * sizeof(uint32_t);
    dm->read(addr);
    sa->read(addr);
    fa->read(addr);
  }

  // First word misses; remaining 15 words in the same 64-byte line hit
  constexpr float expected_hit_rate = 15.0f / 16.0f;
  EXPECT_FLOAT_EQ(dm->get_read_hitrate(), expected_hit_rate);
  EXPECT_FLOAT_EQ(sa->get_read_hitrate(), expected_hit_rate);
  EXPECT_FLOAT_EQ(fa->get_read_hitrate(), expected_hit_rate);
}

TEST(MemoryProcessorSystemStatsTest, StridedWorkloadDifferentiatesArchitectures) {
  auto dm = std::make_unique<MemoryProcessor<DirectlyMappedCache>>();
  auto sa = std::make_unique<MemoryProcessor<SetAssociativeCache<LeastRecentlyUsed>>>();
  auto fa = std::make_unique<MemoryProcessor<FullyAssociativeCache<LeastRecentlyUsed>>>();

  // 4 addresses separated by 0x8000 all map to line 0 in DM and set 0 (4 ways) in SA
  constexpr uint32_t stride = 0x8000u;
  for (int round = 0; round < 4; ++round) {
    for (uint32_t i = 0; i < 4; ++i) {
      const uint32_t addr = i * stride;
      dm->read(addr);
      sa->read(addr);
      fa->read(addr);
    }
  }

  EXPECT_FLOAT_EQ(dm->get_read_hitrate(), 0.0f);   // Constant conflict misses
  EXPECT_FLOAT_EQ(sa->get_read_hitrate(), 0.75f);  // 4 cold misses + 12 hits
  EXPECT_FLOAT_EQ(fa->get_read_hitrate(), 0.75f);  // 4 cold misses + 12 hits

  // Now test 5 conflicting addresses in SA (4 ways) vs FA (512 lines)
  auto sa5 = std::make_unique<MemoryProcessor<SetAssociativeCache<LeastRecentlyUsed>>>();
  auto fa5 = std::make_unique<MemoryProcessor<FullyAssociativeCache<LeastRecentlyUsed>>>();
  for (int round = 0; round < 4; ++round) {
    for (uint32_t i = 0; i < 5; ++i) {
      const uint32_t addr = i * stride;
      sa5->read(addr);
      fa5->read(addr);
    }
  }

  EXPECT_FLOAT_EQ(sa5->get_read_hitrate(), 0.0f);  // LRU thrashes 5 lines in 4-way set
  EXPECT_FLOAT_EQ(fa5->get_read_hitrate(), 0.75f);  // 5 cold misses + 15 hits
}

TEST(MemoryProcessorSystemStatsTest, ReportsCombinedReadAndWriteStatistics) {
  auto mp = std::make_unique<MemoryProcessor<SetAssociativeCache<LeastRecentlyUsed>>>();

  mp->read(0x0100u);            // Read miss
  mp->write(0x0100u, 0x1111u);  // Write hit
  mp->read(0x0100u);            // Read hit
  mp->write(0x0200u, 0x2222u);  // Write miss

  EXPECT_FLOAT_EQ(mp->get_read_hitrate(), 0.5f);
  EXPECT_FLOAT_EQ(mp->get_write_hitrate(), 0.5f);
  EXPECT_FLOAT_EQ(mp->get_total_hit_rate(), 0.5f);
}
#endif

#ifdef ENABLE_LOGGING
TEST(MemoryProcessorSystemLoggingTest, EmitsDiagnosticOutputOnReadsAndWrites) {
  auto mp = std::make_unique<MemoryProcessor<SetAssociativeCache<LeastRecentlyUsed>>>();

  testing::internal::CaptureStdout();
  mp->write(0x0100u, 0x12345678u);
  const uint32_t first_read = mp->read(0x0100u);
  const uint32_t second_read = mp->read(0x0100u);
  const std::string output = testing::internal::GetCapturedStdout();

  EXPECT_EQ(first_read, 0x12345678u);
  EXPECT_EQ(second_read, 0x12345678u);
  EXPECT_NE(output.find("Writing to main memory"), std::string::npos);
  EXPECT_NE(output.find("Reading from main memory"), std::string::npos);
  EXPECT_NE(output.find("Cache miss"), std::string::npos);
  EXPECT_NE(output.find("Cache hit"), std::string::npos);
}
#endif
