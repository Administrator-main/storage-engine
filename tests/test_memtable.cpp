#include "memtable.hpp"
#include "flush.hpp"
#include "sstable.hpp"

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
            / "storagecore-flush-XXXXXX"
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
        MemTable table;

        table.put("banana", "200");
        table.put("apple", "100");
        table.put("banana", "300");

        check(table.size() == 2, "Wrong size");

        check(
            table.lookup("banana")->value == "300",
            "Overwrite failed"
        );

        std::cout << "[PASS] MemTable overwrite\n";

        table.erase("orange");

        const auto deleted = table.lookup("orange");

        check(
            deleted && !deleted->value,
            "Tombstone missing"
        );

        check(
            !table.lookup("missing"),
            "Missing key returned"
        );

        std::cout << "[PASS] Tombstone and missing key\n";

        const auto entries = table.snapshot();

        check(
            entries[0].key == "apple" &&
            entries[1].key == "banana" &&
            entries[2].key == "orange",
            "Snapshot is not sorted"
        );

        std::cout << "[PASS] Sorted snapshot\n";

        const auto path = temp.path / "table-0001.sst";

        flush_memtable(table, path);

        check(
            std::filesystem::is_regular_file(path),
            "SSTable missing"
        );

        std::cout << "[PASS] Flush to disk\n";

        SSTableReader reader(path.string());

        check(
            reader.lookup("banana")->value == "300",
            "Flushed value incorrect"
        );

        check(
            reader.lookup("orange") &&
            !reader.lookup("orange")->value,
            "Flushed tombstone incorrect"
        );

        std::cout << "[PASS] Flushed SSTable lookup\n";

        table.put("banana", "999");

        bool rejected = false;

        try {
            flush_memtable(table, path);
        } catch (const std::exception&) {
            rejected = true;
        }

        check(rejected, "Existing SSTable overwritten");

        SSTableReader reopened(path.string());

        check(
            reopened.lookup("banana")->value == "300",
            "Original SSTable changed"
        );

        std::cout << "[PASS] Existing SSTable preserved\n";

        check(
            table.size() == 3,
            "MemTable cleared automatically"
        );

        std::cout << "[PASS] MemTable retained after flush\n";

        std::size_t files = 0;

        for (const auto& item :
            std::filesystem::directory_iterator(temp.path)) {
            (void)item;
            ++files;
        }

        check(files == 1, "Temporary file leaked");

        std::cout << "[PASS] Temporary files cleaned up\n";

        std::cout << "All 8 MemTable checks passed.\n";

        return 0;

    } catch (const std::exception& error) {
        std::cerr << "[FAIL] " << error.what() << '\n';
        return 1;
    }
}
