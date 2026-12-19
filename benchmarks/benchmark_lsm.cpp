#include "lsm_store.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <memory>
#include <optional>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>
#include <unistd.h>

using Clock = std::chrono::steady_clock;

struct TempDirectory {
    std::filesystem::path path;

    TempDirectory() {
        auto pattern = (
            std::filesystem::temp_directory_path()
            / "storagecore-bench-XXXXXX"
        ).string();

        if (::mkdtemp(pattern.data()) == nullptr) {
            throw std::runtime_error("Cannot create temp dir");
        }

        path = pattern;
    }

    ~TempDirectory() {
        std::error_code error;
        std::filesystem::remove_all(path, error);
    }
};

double milliseconds(Clock::time_point start) {
    return std::chrono::duration<double, std::milli>(
        Clock::now() - start
    ).count();
}

double microseconds(Clock::time_point start) {
    return std::chrono::duration<double, std::micro>(
        Clock::now() - start
    ).count();
}

double percentile(
    const std::vector<double>& sorted,
    double p
) {
    auto index = static_cast<std::size_t>(
        std::ceil(p * sorted.size())
    );

    return sorted[std::max<std::size_t>(1, index) - 1];
}

void report(
    const std::string& name,
    std::vector<double> latencies,
    double elapsed_ms
) {
    std::sort(latencies.begin(), latencies.end());

    std::cout << "\n=== " << name << " ===\n";

    std::cout << "Operations: "
              << latencies.size() << '\n';

    std::cout << "Throughput: "
              << latencies.size() * 1000.0 / elapsed_ms
              << " ops/sec\n";

    std::cout << "p50 latency: "
              << percentile(latencies, 0.50)
              << " us\n";

    std::cout << "p95 latency: "
              << percentile(latencies, 0.95)
              << " us\n";

    std::cout << "p99 latency: "
              << percentile(latencies, 0.99)
              << " us\n";
}

std::uintmax_t storage_bytes(
    const std::filesystem::path& directory
) {
    std::uintmax_t total = 0;

    for (const auto& item :
        std::filesystem::directory_iterator(directory)) {

        if (item.is_regular_file()) {
            total += item.file_size();
        }
    }

    return total;
}

std::string make_key(std::size_t i) {
    return "key-" + std::to_string(i);
}

std::string make_value(int version) {
    const auto prefix = std::to_string(version);

    return prefix +
        std::string(128 - prefix.size(), 'x');
}

struct Query {
    std::string key;
    std::optional<std::string> expected;
};

void benchmark_reads(
    LSMStore& store,
    const std::vector<Query>& queries,
    const std::string& label
) {
    std::vector<double> latencies;
    latencies.reserve(queries.size());

    const auto begin = Clock::now();

    for (const auto& query : queries) {
        const auto start = Clock::now();

        const auto value = store.get(query.key);

        latencies.push_back(microseconds(start));

        if (value != query.expected) {
            throw std::runtime_error(
                "Benchmark data verification failed"
            );
        }
    }

    const auto elapsed = milliseconds(begin);

    report(label, std::move(latencies), elapsed);
}

int main(int argc, char* argv[]) {
    try {
        std::size_t count = 10000;

        if (argc > 1) {
            count = std::stoull(argv[1]);
        }

        if (count < 100 || count > 100000) {
            throw std::runtime_error(
                "Choose between 100 and 100000 keys"
            );
        }

        std::cout << std::fixed
                  << std::setprecision(2);

        TempDirectory temp;

        auto store = std::make_unique<LSMStore>(
            temp.path
        );

        std::cout << "=== STORAGECORE BENCHMARK ===\n";
        std::cout << "Unique keys: " << count << '\n';
        std::cout << "Value size: 128 bytes\n";
        std::cout << "Durability: fsync per write\n";

        std::vector<int> versions(count, 0);
        std::vector<double> write_latencies;

        double total_write_ms = 0;
        double total_flush_ms = 0;

        for (int round = 0; round < 4; ++round) {
            const auto begin = Clock::now();

            for (std::size_t i = 0; i < count; ++i) {

                if (round != 0 &&
                    i % 4 != static_cast<std::size_t>(round - 1)) {
                    continue;
                }

                const auto key = make_key(i);
                const auto value = make_value(round);

                const auto start = Clock::now();

                store->put(key, value);

                write_latencies.push_back(
                    microseconds(start)
                );

                versions[i] = round;
            }

            total_write_ms += milliseconds(begin);

            const auto flush_start = Clock::now();

            store->flush();

            total_flush_ms += milliseconds(flush_start);
        }

        report(
            "SYNCHRONOUS WRITES",
            std::move(write_latencies),
            total_write_ms
        );

        std::cout << "Total flush time: "
                  << total_flush_ms << " ms\n";

        std::cout << "SSTables before compaction: "
                  << store->sstable_count() << '\n';

        std::mt19937 rng(42);

        std::uniform_int_distribution<std::size_t> distribution(
            0,
            count + count / 10 - 1
        );

        std::vector<Query> queries;

        for (std::size_t i = 0; i < count * 2; ++i) {
            const auto id = distribution(rng);

            queries.push_back({
                make_key(id),
                id < count
                    ? std::optional<std::string>{
                        make_value(versions[id])
                      }
                    : std::nullopt
            });
        }

        const auto bytes_before =
            storage_bytes(temp.path);

        benchmark_reads(
            *store,
            queries,
            "READ BEFORE COMPACTION"
        );

        const auto compact_start = Clock::now();

        const auto compact_stats = store->compact();

        const auto compact_ms =
            milliseconds(compact_start);

        benchmark_reads(
            *store,
            queries,
            "READ AFTER COMPACTION"
        );

        const auto gc_start = Clock::now();

        const auto gc_stats =
            store->collect_garbage();

        const auto gc_ms =
            milliseconds(gc_start);

        const auto bytes_after =
            storage_bytes(temp.path);

        std::cout << "\n=== COMPACTION & GC ===\n";

        std::cout << "Compaction time: "
                  << compact_ms << " ms\n";

        std::cout << "GC time: "
                  << gc_ms << " ms\n";

        std::cout << "Input entries: "
                  << compact_stats.input_entries << '\n';

        std::cout << "Output entries: "
                  << compact_stats.output_entries << '\n';

        std::cout << "Duplicates removed: "
                  << compact_stats.duplicates_removed << '\n';

        std::cout << "SSTables after compaction: "
                  << store->sstable_count() << '\n';

        std::cout << "Files removed: "
                  << gc_stats.files_removed << '\n';

        std::cout << "Bytes before: "
                  << bytes_before << '\n';

        std::cout << "Bytes after: "
                  << bytes_after << '\n';

        const double reduction =
            100.0 *
            (1.0 - static_cast<double>(bytes_after)
                / static_cast<double>(bytes_before));

        std::cout << "Storage reduction: "
                  << reduction << "%\n";

        store.reset();

        const auto reopen_start = Clock::now();

        store = std::make_unique<LSMStore>(temp.path);

        std::cout << "\n=== RECOVERY ===\n";

        std::cout << "Reopen time: "
                  << milliseconds(reopen_start)
                  << " ms\n";

        for (const auto& query : queries) {
            if (store->get(query.key) != query.expected) {
                throw std::runtime_error(
                    "Recovery verification failed"
                );
            }
        }

        std::cout
            << "Recovery verification: PASS\n";

        return 0;

    } catch (const std::exception& error) {
        std::cerr << "[FAIL] " << error.what() << '\n';
        return 1;
    }
}
