#include "lsm_store.hpp"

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
            / "storagecore-lsm-store-XXXXXX"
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

            check(store.get("apple") == "100",
                  "MemTable lookup failed");

            std::cout << "[PASS] WAL and MemTable write\n";

            store.flush();

            check(store.generation() == 2,
                  "WAL rotation failed");

            check(store.sstable_count() == 1,
                  "Missing SSTable");

            check(store.memtable_size() == 0,
                  "MemTable not cleared");

            std::cout << "[PASS] Flush and WAL rotation\n";

            store.put("banana", "500");
            store.erase("orange");

            store.flush();

            check(store.get("banana") == "500",
                  "Latest value incorrect");

            check(!store.get("orange"),
                  "Deleted key resurrected");

            std::cout << "[PASS] Multiple generations\n";

            store.put("pending", "999");

            bool rejected = false;

            try {
                LSMStore second(temp.path);
            } catch (const std::exception&) {
                rejected = true;
            }

            check(rejected, "Database lock failed");

            std::cout << "[PASS] Exclusive database lock\n";
        }

        {
            LSMStore store(temp.path);

            check(store.sstable_count() == 2,
                  "Wrong recovered table count");

            check(store.get("apple") == "100",
                  "Older value lost");

            check(store.get("banana") == "500",
                  "Latest value lost");

            std::cout << "[PASS] SSTable recovery\n";

            check(store.get("pending") == "999",
                  "Unflushed WAL data lost");

            check(store.memtable_size() == 1,
                  "Unexpected active WAL size");

            std::cout << "[PASS] Active WAL recovery\n";

            check(!store.get("orange"),
                  "Tombstone recovery failed");

            std::cout << "[PASS] Tombstone recovery\n";

            store.flush();

            check(store.generation() == 4,
                  "Rotation after recovery failed");

            std::cout << "[PASS] Flush after recovery\n";
        }

        {
            LSMStore store(temp.path);

            check(store.sstable_count() == 3,
                  "Missing tables after restart");

            check(store.get("pending") == "999",
                  "Flushed data lost");

            check(store.memtable_size() == 0,
                  "Sealed WAL replayed unnecessarily");

            std::cout << "[PASS] Multiple restart recovery\n";
        }

        std::cout << "All 9 persistent LSM checks passed.\n";

        return 0;

    } catch (const std::exception& error) {
        std::cerr << "[FAIL] " << error.what() << '\n';
        return 1;
    }
}
