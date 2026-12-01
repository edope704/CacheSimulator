#include <gtest/gtest.h>

#include <cstdint>

#include "cache_base.hpp"
#include "common.hpp"

namespace {
using DirectlyMappedAddress =
    AddressParts<DIRECTLY_MAPPED_CACHE_TAG_SIZE, DIRECTLY_MAPPED_CACHE_INDEX_SIZE,
                 DIRECTLY_MAPPED_CACHE_OFFEST_SIZE>;

using SetAssociativeAddress =
    AddressParts<SET_ASSOCIATIVE_CACHE_TAG_SIZE, SET_ASSOCIATIVE_CACHE_INDEX_SIZE,
                 SET_ASSOCIATIVE_CACHE_OFFEST_SIZE>;

using FullyAssociativeAddress =
    AddressParts<FULLY_ASSOCIATIVE_CACHE_TAG_SIZE, 0, FULLY_ASSOCIATIVE_CACHE_OFFEST_SIZE>;
}  // namespace

TEST(AddressPartsTest, DirectlyMappedZeroAndBoundaryAddresses) {
  DirectlyMappedAddress zero{0x00000000u};
  EXPECT_EQ(zero.tag_, 0u);
  EXPECT_EQ(zero.index_, 0u);
  EXPECT_EQ(zero.offset_, 0u);

  DirectlyMappedAddress max_offset{0x0000003Fu};
  EXPECT_EQ(max_offset.tag_, 0u);
  EXPECT_EQ(max_offset.index_, 0u);
  EXPECT_EQ(max_offset.offset_, 63u);

  DirectlyMappedAddress index_one{0x00000040u};
  EXPECT_EQ(index_one.tag_, 0u);
  EXPECT_EQ(index_one.index_, 1u);
  EXPECT_EQ(index_one.offset_, 0u);

  DirectlyMappedAddress max_index{0x00007FC0u};
  EXPECT_EQ(max_index.tag_, 0u);
  EXPECT_EQ(max_index.index_, 511u);
  EXPECT_EQ(max_index.offset_, 0u);

  DirectlyMappedAddress tag_one{0x00008000u};
  EXPECT_EQ(tag_one.tag_, 1u);
  EXPECT_EQ(tag_one.index_, 0u);
  EXPECT_EQ(tag_one.offset_, 0u);

  DirectlyMappedAddress all_ones{0xFFFFFFFFu};
  EXPECT_EQ(all_ones.tag_, (1u << DIRECTLY_MAPPED_CACHE_TAG_SIZE) - 1u);
  EXPECT_EQ(all_ones.index_, 511u);
  EXPECT_EQ(all_ones.offset_, 63u);
}

TEST(AddressPartsTest, SetAssociativeSlicesCorrectly) {
  SetAssociativeAddress addr{0x00001084u};  // tag=1, index=2, offset=4
  EXPECT_EQ(addr.tag_, 1u);
  EXPECT_EQ(addr.index_, 2u);
  EXPECT_EQ(addr.offset_, 4u);

  SetAssociativeAddress max_set{0x00000FC0u};
  EXPECT_EQ(max_set.tag_, 0u);
  EXPECT_EQ(max_set.index_, 63u);
  EXPECT_EQ(max_set.offset_, 0u);

  SetAssociativeAddress all_ones{0xFFFFFFFFu};
  EXPECT_EQ(all_ones.tag_, (1u << SET_ASSOCIATIVE_CACHE_TAG_SIZE) - 1u);
  EXPECT_EQ(all_ones.index_, 63u);
  EXPECT_EQ(all_ones.offset_, 63u);
}

TEST(AddressPartsTest, FullyAssociativeHasZeroIndexAndFullTag) {
  FullyAssociativeAddress zero{0x00000000u};
  EXPECT_EQ(zero.tag_, 0u);
  EXPECT_EQ(zero.index_, 0u);
  EXPECT_EQ(zero.offset_, 0u);

  FullyAssociativeAddress line_one{0x00000044u};
  EXPECT_EQ(line_one.tag_, 1u);
  EXPECT_EQ(line_one.index_, 0u);
  EXPECT_EQ(line_one.offset_, 4u);

  FullyAssociativeAddress all_ones{0xFFFFFFFFu};
  EXPECT_EQ(all_ones.tag_, (1u << FULLY_ASSOCIATIVE_CACHE_TAG_SIZE) - 1u);
  EXPECT_EQ(all_ones.index_, 0u);
  EXPECT_EQ(all_ones.offset_, 63u);
}
