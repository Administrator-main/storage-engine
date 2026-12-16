#include "sstable_set.hpp"
#include "flush.hpp"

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
            / "storagecore-lsm-XXXXXX"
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

        MemTable memory;
        SSTableSet disk;

        memory.put("apple", "100");
        memory.put("banana", "200");
        memory.put("orange", "300");

        const auto first = temp.path / "table-0001.sst";

        flush_memtable(memory, first);
        disk.add(first.string());
        memory.clear();

        check(
            lookup_lsm(memory, disk, "apple") == "100",
            "Disk lookup failed"
        );

        std::cout << "[PASS] Disk lookup\n";

        memory.put("banana", "500");
        memory.erase("orange");

        const auto second = temp.path / "table-0002.sst";

        flush_memtable(memory, second);
        disk.add(second.string());
        memory.clear();

        check(disk.size() == 2, "Wrong table count");

        check(
            lookup_lsm(memory, disk, "banana") == "500",
            "Newest SSTable not preferred"
        );

        std::cout << "[PASS] Newest SSTable wins\n";

        check(
            lookup_lsm(memory, disk, "apple") == "100",
            "Older SSTable lookup failed"
        );

        std::cout << "[PASS] Older SSTable fallback\n";

        check(
            !lookup_lsm(memory, disk, "orange"),
            "Deleted value resurrected"
        );

        std::cout << "[PASS] Disk tombstone prevents resurrection\n";

        memory.put("banana", "999");

        check(
            lookup_lsm(memory, disk, "banana") == "999",
            "MemTable priority failed"
        );

        std::cout << "[PASS] MemTable wins\n";

        memory.erase("apple");

        check(
            !lookup_lsm(memory, disk, "apple"),
            "MemTable tombstone ignored"
        );

        std::cout << "[PASS] MemTable tombstone wins\n";

        memory.put("orange", "700");

        check(
            lookup_lsm(memory, disk, "orange") == "700",
            "Reinsert failed"
        );

        std::cout << "[PASS] Reinsert deleted key\n";

        memory.put("empty", "");

        check(
            lookup_lsm(memory, disk, "empty") == "",
            "Empty value lost"
        );

        std::cout << "[PASS] Empty value preserved\n";

        check(
            !lookup_lsm(memory, disk, "missing"),
            "Missing key returned"
        );

        std::cout << "[PASS] Missing key\n";

        SSTableSet reopened;
        reopened.add(first.string());
        reopened.add(second.string());

        MemTable empty_memory;

        check(
            lookup_lsm(empty_memory, reopened, "banana") == "500",
            "Reopened table lookup failed"
        );

        check(
            !lookup_lsm(empty_memory, reopened, "orange"),
            "Reopened tombstone ignored"
        );

        std::cout << "[PASS] Reopen multiple SSTables\n";

        std::cout << "All 10 LSM read checks passed.\n";

        return 0;

    } catch (const std::exception& error) {
        std::cerr << "[FAIL] " << error.what() << '\n';
        return 1;
    }
}
