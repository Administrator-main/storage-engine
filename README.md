# StorageCore

[![StorageCore CI](https://github.com/Administrator-main/storage-engine/actions/workflows/ci.yml/badge.svg)](https://github.com/Administrator-main/storage-engine/actions/workflows/ci.yml)

A persistent LSM-tree key-value storage engine written in C++20, designed to explore storage internals, crash consistency, durability and performance engineering.

## Features

- Persistent LSM-tree architecture
- Segmented write-ahead logging
- Versioned WAL format with CRC32 validation
- Automatic incomplete WAL tail recovery
- Sorted String Tables (SSTables)
- Sparse-indexed disk lookups
- MemTable flushing and atomic file publication
- K-way merge compaction
- Checksummed manifest management
- Manifest-based garbage collection
- Exclusive database locking
- Thread-safe public storage operations
- Fault injection and regression testing
- Cross-platform CI on macOS and Linux

## Architecture

```mermaid
flowchart TD
    A[Application] --> B[LSMStore]
    B --> C[Write-Ahead Log]
    B --> D[MemTable]
    D -->|Flush| E[SSTables]
    E --> F[K-way Merge Compaction]
    F --> G[Compacted SSTable]
    G --> H[Manifest]
    H --> I[Garbage Collection]
    B -->|Read| D
    B -->|Sparse Index Lookup| E
```

## Performance

Benchmarks were executed locally on an ARM64 MacBook Air
using synthetic key-value workloads and Release builds.

### Baseline: 50,000 unique keys

| Metric | Result |
| --- | ---: |
| Synchronous write throughput | 47,098 ops/sec |
| Write p99 latency | 32.58 us |
| Read throughput before compaction | 10,187 ops/sec |
| Read throughput after compaction | 27,457 ops/sec |
| Read p99 before compaction | 264.71 us |
| Read p99 after compaction | 69.75 us |
| Logical storage reduction | 71.43% |
| Compaction time | 287.22 ms |
| Database reopen time | 112.19 ms |

### Sparse index optimisation

10,000 unique keys, median of three benchmark runs.

| Index stride | Read throughput | p99 latency |
| --- | ---: | ---: |
| 64 | 27,570 ops/sec | 69.38 us |
| 32 | 52,096 ops/sec | 35.79 us |
| 16 | 91,872 ops/sec | 18.75 us |
| 8 | 148,456 ops/sec | 10.42 us |

Reducing the index stride from 64 to 8 achieved:

- 5.38x higher read throughput.
- Approximately 85% lower p99 read latency.

This optimisation trades additional index memory for
reduced record scanning during lookups.

## Reliability and Crash Recovery

Fault injection covers:

- 27 WAL frame truncation points.
- 6 flush lifecycle crash scenarios.
- 10 initial and repeated compaction crash scenarios.

Additional tests validate checksums, tombstones,
backward compatibility, garbage collection,
restart recovery and concurrent access.

## Build

Requirements:

- C++20-compatible compiler
- CMake 3.20 or later
- Python 3 for integration tests
- POSIX-compatible operating system

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

## Run Tests

```bash
ctest --test-dir build --output-on-failure
```

## Run Benchmark

```bash
./build/benchmark_lsm 10000
./build/benchmark_lsm 50000
```

## Example API

```cpp
#include "lsm_store.hpp"

LSMStore store("data");

store.put("language", "C++20");
store.put("project", "StorageCore");

auto value = store.get("language");

store.flush();

store.put("language", "C++");
store.flush();

store.compact();
store.collect_garbage();
```

The database directory must already exist.

## Engineering Decisions

- Synchronous WAL writes prioritise durability.
- CRC32 detects accidental data corruption.
- Immutable SSTables support sorted disk-based lookup.
- Tombstones prevent deleted keys from reappearing.
- Atomic manifest publication controls visible SSTables.
- Obsolete files are reclaimed only after manifest publication.
- Coarse-grained locking prioritises correctness.

## Limitations

StorageCore is an independent educational systems
engineering project, not a production database.

- Benchmarks use synthetic workloads and OS caching.
- Compaction currently loads input records into memory.
- Concurrent requests are serialised by a mutex.
- Fault injection simulates process termination and file
  truncation, rather than physical power loss.
- No replication, distribution or transaction isolation.
- Flush and compaction are explicitly triggered.

## Author

Shuhei Mikami

Independent systems engineering project focusing on
storage internals, reliability and performance.
