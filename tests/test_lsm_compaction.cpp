#include "lsm_store.hpp"
#include "manifest.hpp"

#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <cstdlib>
#include <unistd.h>

void check(bool condition, const char* message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

struct TempDirectory {
    std::filesystem::path path;

    TempDirectory() {
        auto pattern = (
            std::filesystem::temp_directory_path()
            / "storagecore-lsm-compact-XXXXXX"
        ).string();

        if (::mkdtemp(pattern.data()) == nullptr) {
            throw std::runtime_error(
                "Cannot create temporary directory"
            );
        }

        path = pattern;
    }

    ~TempDirectory() {
        std::error_code error;
        std::filesystem::remove_all(path, error);
    }
};

int main() {
    try {
        TempDirectory temp;

        {
            LSMStore store(temp.path);

            store.put("apple", "100");
            store.put("banana", "200");
            store.put("orange", "300");
            store.flush();

            store.put("banana", "500");
            store.erase("orange");
            store.flush();

            store.put("banana", "900");
            store.put("grape", "400");
            store.flush();

            check(
                store.sstable_count() == 3,
                "Wrong initial table count"
            );

            const auto stats = store.compact();

            check(stats.input_entries == 7,
                  "Wrong input count");

            check(stats.output_entries == 4,
                  "Wrong output count");

            check(store.sstable_count() == 1,
                  "Compaction did not reduce tables");

            std::cout << "[PASS] Integrated compaction\n";

            check(store.get("banana") == "900",
                  "Latest value lost");

            check(store.get("apple") == "100",
                  "Old unique value lost");

            check(!store.get("orange"),
                  "Deleted key resurrected");

            std::cout << "[PASS] Values and tombstones preserved\n";

            const auto manifest = load_manifest(temp.path);

            check(
                manifest &&
                manifest->covered_through == 3 &&
                manifest->tables.size() == 1,
                "Incorrect manifest"
            );

            std::cout << "[PASS] Compaction manifest saved\n";

            check(
                std::filesystem::exists(
                    temp.path / "segment-1.sst"
                ),
                "Original SSTable removed prematurely"
            );

            std::cout << "[PASS] Original SSTables retained\n";

            store.put("pending", "999");
        }

        {
            LSMStore store(temp.path);

            check(store.sstable_count() == 1,
                  "Manifest was ignored during restart");

            check(store.get("banana") == "900",
                  "Compacted value lost");

            check(!store.get("orange"),
                  "Deleted key resurrected after restart");

            check(store.get("pending") == "999",
                  "Active WAL data lost");

            std::cout << "[PASS] Manifest and active WAL recovery\n";

            store.put("banana", "1000");

            store.flush();

            check(
                store.sstable_count() == 2,
                "Flush after compaction failed"
            );

            std::cout << "[PASS] Flush after compaction\n";

            store.compact();

            check(
                store.sstable_count() == 1,
                "Second compaction failed"
            );

            std::cout << "[PASS] Repeated compaction\n";
        }

        {
            LSMStore store(temp.path);

            check(store.sstable_count() == 1,
                  "Repeated manifest recovery failed");

            check(store.get("banana") == "1000",
                  "Latest compacted value lost");

            check(store.get("pending") == "999",
                  "Previously flushed value lost");

            check(!store.get("orange"),
                  "Tombstone lost");

            std::cout << "[PASS] Restart after repeated compaction\n";
        }

        std::cout
            << "All 8 integrated compaction checks passed.\n";

        return 0;

    } catch (const std::exception& error) {
        std::cerr << "[FAIL] " << error.what() << '\n';
        return 1;
    }
}
