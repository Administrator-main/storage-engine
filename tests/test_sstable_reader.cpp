#include "sstable.hpp"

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
            / "storagecore-sstable-XXXXXX"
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
        const auto path = temp.path / "table.sst";

        std::vector<SSTableEntry> entries;

        for (int i = 0; i < 1024; ++i) {
            entries.push_back({
                std::to_string(100000 + i * 2),
                std::to_string(i)
            });
        }

        entries[15].value = std::nullopt;
        entries[16].value = "";

        {
            std::ofstream output(path, std::ios::binary);
            write_sstable(output, entries);
            output.close();
            check(static_cast<bool>(output), "File write failed");
        }

        SSTableReader reader(path.string(), 64);

        check(reader.entry_count() == 1024, "Wrong entry count");
        check(reader.index_size() == 16, "Wrong index size");

        std::cout << "[PASS] Sparse index construction\n";

        for (const auto& entry : entries) {
            check(
                reader.lookup(entry.key) ==
                    std::optional<SSTableEntry>{entry},
                "Lookup failed"
            );
        }

        std::cout << "[PASS] All 1024 entries located\n";

        check(!reader.lookup("100001"), "Unexpected key");
        check(!reader.lookup("099999"), "Unexpected lower key");
        check(!reader.lookup("999999"), "Unexpected upper key");

        std::cout << "[PASS] Missing keys\n";

        const auto tombstone = reader.lookup("100030");

        check(
            tombstone && !tombstone->value,
            "Tombstone lost"
        );

        std::cout << "[PASS] Tombstone lookup\n";

        const auto empty = reader.lookup("100032");

        check(
            empty && empty->value == "",
            "Empty value lost"
        );

        std::cout << "[PASS] Empty value lookup\n";

        std::cout << "Entries: " << reader.entry_count() << '\n';
        std::cout << "Index entries: " << reader.index_size() << '\n';

        std::cout << "All 5 SSTable reader checks passed.\n";

        return 0;

    } catch (const std::exception& error) {
        std::cerr << "[FAIL] " << error.what() << '\n';
        return 1;
    }
}
