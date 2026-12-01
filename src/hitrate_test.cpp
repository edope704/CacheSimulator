#ifndef ENABLE_CACHE_STATS
#define ENABLE_CACHE_STATS
#endif

#include <cstdint>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <memory>
#include <random>
#include <string>
#include <vector>

#include "cache.hpp"
#include "common.hpp"
#include "memory_processor.hpp"
#include "replacement.hpp"

namespace {

struct BenchmarkResult {
    std::string name;
    float total_hit_rate;
    float read_hit_rate;
    float write_hit_rate;
};

template <typename CacheType, typename WorkloadFn>
BenchmarkResult run_benchmark( const std::string& name, WorkloadFn&& workload ) {
  std::srand( 42 );
  auto processor = std::make_unique<MemoryProcessor<CacheType>>();
  workload( *processor );

  return BenchmarkResult{
      name,
      processor->get_total_hit_rate() * 100.0f,
      processor->get_read_hitrate() * 100.0f,
      processor->get_write_hitrate() * 100.0f,
  };
}

template <typename WorkloadFn>
void run_suite( const std::string& title, const std::string& description, WorkloadFn&& workload ) {
  std::cout << "\n========================================================================\n";
  std::cout << "  " << title << "\n";
  std::cout << "  " << description << "\n";
  std::cout << "========================================================================\n";

  std::vector<BenchmarkResult> results;
  results.push_back( run_benchmark<DirectlyMappedCache>( "Direct-Mapped", workload ) );
  results.push_back(
      run_benchmark<SetAssociativeCache<LeastRecentlyUsed>>( "Set-Assoc (4-way, LRU)", workload ) );
  results.push_back( run_benchmark<SetAssociativeCache<RandomReplacement>>(
      "Set-Assoc (4-way, Random)", workload ) );
  results.push_back(
      run_benchmark<FullyAssociativeCache<LeastRecentlyUsed>>( "Fully-Assoc (LRU)", workload ) );
  results.push_back(
      run_benchmark<FullyAssociativeCache<RandomReplacement>>( "Fully-Assoc (Random)", workload ) );

  std::cout << std::left << std::setw( 28 ) << "Cache Architecture" << std::right << std::setw( 14 )
            << "Total Hit %" << std::setw( 14 ) << "Read Hit %" << std::setw( 14 )
            << "Write Hit %\n";
  std::cout << std::string( 70, '-' ) << "\n";

  std::cout << std::fixed << std::setprecision( 2 );
  for ( const auto& r : results ) {
    std::cout << std::left << std::setw( 28 ) << r.name << std::right << std::setw( 13 )
              << r.total_hit_rate << "%" << std::setw( 13 ) << r.read_hit_rate << "%"
              << std::setw( 13 ) << r.write_hit_rate << "%\n";
  }
}

void workload_sequential_scan( auto& mem ) {
  // 4,096 words (16 KB): sequential read/write passes exercising spatial locality
  constexpr uint32_t num_words = 4096;
  for ( uint32_t i = 0; i < num_words; ++i ) {
    mem.read( i * sizeof( uint32_t ) );
  }
  for ( uint32_t i = 0; i < num_words; ++i ) {
    mem.write( i * sizeof( uint32_t ), i );
  }
  for ( uint32_t i = 0; i < num_words; ++i ) {
    (void)mem.read( i * sizeof( uint32_t ) );
  }
}

void workload_strided_4_way( auto& mem ) {
  // 4 addresses separated by 32 KB (all map to Line 0 in DM and Set 0 in 4-way SA)
  constexpr uint32_t stride = N_CACHE_LINES * CACHE_LINE_SIZE;  // 0x8000
  for ( int round = 0; round < 100; ++round ) {
    for ( uint32_t i = 0; i < 4; ++i ) {
      mem.read( i * stride );
    }
  }
}

void workload_strided_5_way( auto& mem ) {
  // 5 addresses separated by 32 KB (exceeds 4-way Set 0 capacity, fits in Fully-Assoc)
  constexpr uint32_t stride = N_CACHE_LINES * CACHE_LINE_SIZE;  // 0x8000
  for ( int round = 0; round < 100; ++round ) {
    for ( uint32_t i = 0; i < 5; ++i ) {
      mem.read( i * stride );
    }
  }
}

void workload_hot_cold_mixed( auto& mem ) {
  // 80% accesses to a hot 128-line working set, 20% to a cold 640-line region
  std::mt19937 rng( 42 );
  std::uniform_int_distribution<int> pct_dist( 0, 99 );
  std::uniform_int_distribution<uint32_t> hot_line( 0, 127 );
  std::uniform_int_distribution<uint32_t> cold_line( 128, 767 );
  std::uniform_int_distribution<uint32_t> word_offset(
      0, ( CACHE_LINE_SIZE / sizeof( uint32_t ) ) - 1 );

  constexpr int total_ops = 10000;
  for ( int op = 0; op < total_ops; ++op ) {
    const uint32_t line = ( pct_dist( rng ) < 80 ) ? hot_line( rng ) : cold_line( rng );
    const uint32_t addr = line * CACHE_LINE_SIZE + word_offset( rng ) * sizeof( uint32_t );
    if ( op % 4 == 0 ) {
      mem.write( addr, static_cast<uint32_t>( op ) );
    } else {
      (void)mem.read( addr );
    }
  }
}

}  // namespace

int main() {
  run_suite( "1. Sequential Scan (16 KB, Spatial Locality)",
             "Contiguous reads, writes, and re-reads across 4,096 words",
             []( auto& mem ) { workload_sequential_scan( mem ); } );

  run_suite( "2. Strided Conflict (4 Lines @ 32 KB Stride)",
             "4 addresses mapping to Line 0 (DM) / Set 0 (SA), 100 rounds",
             []( auto& mem ) { workload_strided_4_way( mem ); } );

  run_suite( "3. Strided Set Overflow (5 Lines @ 32 KB Stride)",
             "5 addresses exceeding 4-way Set 0 capacity, 100 rounds",
             []( auto& mem ) { workload_strided_5_way( mem ); } );

  run_suite( "4. Hot/Cold Mixed Workload (10,000 Ops, 75% Read / 25% Write)",
             "80% accesses to 128 hot lines (8 KB), 20% to 640 cold lines (40 KB)",
             []( auto& mem ) { workload_hot_cold_mixed( mem ); } );

  return 0;
}
