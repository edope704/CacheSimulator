#include <gtest/gtest.h>

#include <array>
#include <cstdint>
#include <iostream>
#include <memory>
#include <sstream>
#include <stdexcept>

#include "common.hpp"
#include "main_mem.hpp"

class MainMemoryTest : public ::testing::Test {
 protected:
  void SetUp() override { mem_ = std::make_unique<MainMemory>(); }

  std::unique_ptr<MainMemory> mem_;
};

TEST_F(MainMemoryTest, InitializedToZeroAcrossAddressSpace) {
  std::array<uint8_t, CACHE_LINE_SIZE> buf{};
  buf.fill(0xFFu);

  mem_->read(0u, CACHE_LINE_SIZE, buf.data());
  for (uint8_t byte : buf) {
    EXPECT_EQ(byte, 0x00u);
  }

  buf.fill(0xFFu);
  mem_->read(MAIN_MEM_SIZE / 2u, CACHE_LINE_SIZE, buf.data());
  for (uint8_t byte : buf) {
    EXPECT_EQ(byte, 0x00u);
  }

  uint32_t last_word = 0xFFFFFFFFu;
  mem_->read(MAIN_MEM_SIZE - sizeof(uint32_t), sizeof(uint32_t),
             reinterpret_cast<uint8_t*>(&last_word));
  EXPECT_EQ(last_word, 0u);
}

TEST_F(MainMemoryTest, WriteAndReadWordPreservesNeighbors) {
  uint32_t value = 0xDEADBEEFu;
  mem_->write(0x1004u, sizeof(uint32_t), reinterpret_cast<uint8_t*>(&value));

  uint32_t read_back = 0u;
  mem_->read(0x1004u, sizeof(uint32_t), reinterpret_cast<uint8_t*>(&read_back));
  EXPECT_EQ(read_back, 0xDEADBEEFu);

  uint32_t before = 0xFFFFFFFFu;
  uint32_t after = 0xFFFFFFFFu;
  mem_->read(0x1000u, sizeof(uint32_t), reinterpret_cast<uint8_t*>(&before));
  mem_->read(0x1008u, sizeof(uint32_t), reinterpret_cast<uint8_t*>(&after));
  EXPECT_EQ(before, 0u);
  EXPECT_EQ(after, 0u);
}

TEST_F(MainMemoryTest, WriteAndReadFullCacheLineAtBoundary) {
  std::array<uint8_t, CACHE_LINE_SIZE> expected{};
  for (size_t i = 0; i < expected.size(); ++i) {
    expected[i] = static_cast<uint8_t>((i * 7u + 3u) & 0xFFu);
  }

  const uint32_t base = MAIN_MEM_SIZE - CACHE_LINE_SIZE;
  mem_->write(base, CACHE_LINE_SIZE, expected.data());

  std::array<uint8_t, CACHE_LINE_SIZE> actual{};
  mem_->read(base, CACHE_LINE_SIZE, actual.data());
  EXPECT_EQ(actual, expected);
}

TEST_F(MainMemoryTest, OutOfBoundsAccessThrows) {
  uint32_t value = 0x12345678u;
  EXPECT_THROW(mem_->read(MAIN_MEM_SIZE, sizeof(uint32_t), reinterpret_cast<uint8_t*>(&value)),
               std::out_of_range);
  EXPECT_THROW(mem_->write(MAIN_MEM_SIZE, sizeof(uint32_t), reinterpret_cast<uint8_t*>(&value)),
               std::out_of_range);
}

TEST_F(MainMemoryTest, PrintMemoryOutputsHexAndRestoresDecimalFormat) {
  uint32_t pattern = 0xCAFEBABEu;
  mem_->write(0x0000u, sizeof(uint32_t), reinterpret_cast<uint8_t*>(&pattern));

  std::ostringstream captured;
  std::streambuf* old_buf = std::cout.rdbuf(captured.rdbuf());
  mem_->print_memory();
  std::cout.rdbuf(old_buf);

  const std::string output = captured.str();
  EXPECT_NE(output.find("0x00000000:"), std::string::npos);
  EXPECT_NE(output.find("0x00000070:"), std::string::npos);
  EXPECT_EQ(std::cout.flags() & std::ios_base::basefield, std::ios_base::dec);
}
