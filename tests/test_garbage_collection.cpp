#include "lsm_store.hpp"
#include "manifest.hpp"

#include <filesystem>
#include <fstream>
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
            / "storagecore-gc-XXXXXX"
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

int main() {
    try {
        TempDirectory temp;

        {
            std::ofstream unrelated(
                temp.path / "keep.txt"
            );

            unrelated << "Do not delete";
        }

        {
            LSMStore store(temp.path);

            store.put("apple", "100");
            store.put("banana", "200");
            store.flush();

            store.put("banana", "500");
            store.erase("apple");
            store.flush();

            const auto early = store.collect_garbage();

            check(early.files_removed == 0,
                  "Files deleted before compaction");

            std::cout
                << "[PASS] No deletion before compaction\n";

            store.compact();

            store.put("pending", "999");

            const auto stats = store.collect_garbage();

            check(stats.files_removed == 4,
                  "Wrong obsolete file count");

            check(stats.bytes_reclaimed > 0,
                  "No capacity reclaimed");

            check(
                !std::filesystem::exists(
                    temp.path / "segment-1.wal"
                ),
                "Obsolete WAL remains"
            );

            check(
                !std::filesystem::exists(
                    temp.path / "segment-2.sst"
                ),
                "Obsolete SSTable remains"
            );

            std::cout << "[PASS] Obsolete files removed\n";

            std::cout << "Files removed: "
                      << stats.files_removed << '\n';

            std::cout << "Bytes reclaimed: "
                      << stats.bytes_reclaimed << '\n';

            check(
                std::filesystem::exists(
                    temp.path / "segment-3.wal"
                ),
                "Active WAL removed"
            );

            const auto manifest = load_manifest(temp.path);

            check(
                manifest &&
                std::filesystem::exists(
                    temp.path / manifest->tables.front()
                ),
                "Active compacted table removed"
            );

            check(
                std::filesystem::exists(
                    temp.path / "keep.txt"
                ),
                "Unrelated file removed"
            );

            std::cout << "[PASS] Active and unrelated files preserved\n";

            check(
                store.collect_garbage().files_removed == 0,
                "Garbage collection is not idempotent"
            );

            std::cout << "[PASS] Repeated GC safe\n";
        }

        {
            LSMStore store(temp.path);

            check(store.get("banana") == "500",
                  "Compacted data lost");

            check(!store.get("apple"),
                  "Deleted key resurrected");

            check(store.get("pending") == "999",
                  "Active WAL data lost");

            std::cout << "[PASS] Restart after GC\n";

            store.flush();
            store.compact();

            const auto stats = store.collect_garbage();

            check(stats.files_removed == 3,
                  "Second GC count incorrect");

            std::cout << "[PASS] Repeated compaction and GC\n";
        }

        {
            LSMStore store(temp.path);

            check(store.get("banana") == "500",
                  "Data lost after repeated GC");

            check(store.get("pending") == "999",
                  "Flushed pending data lost");

            check(!store.get("apple"),
                  "Tombstone lost after repeated GC");

            std::cout << "[PASS] Final restart recovery\n";
        }

        std::cout << "All 7 garbage collection checks passed.\n";

        return 0;

    } catch (const std::exception& error) {
        std::cerr << "[FAIL] " << error.what() << '\n';
        return 1;
    }
}
