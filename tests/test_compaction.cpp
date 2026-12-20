#include "compaction.hpp"
#include "sstable.hpp"
#include "flush.hpp"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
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
            / "storagecore-compaction-XXXXXX"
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

std::string file_bytes(
    const std::filesystem::path& path
) {
    std::ifstream input(path, std::ios::binary);

    return std::string(
        std::istreambuf_iterator<char>(input),
        std::istreambuf_iterator<char>()
    );
}

int main() {
    try {
        TempDirectory temp;

        const auto first = temp.path / "001.sst";
        const auto second = temp.path / "002.sst";
        const auto third = temp.path / "003.sst";
        const auto output = temp.path / "compacted.sst";

        publish_sstable({
            {"apple", "100"},
            {"banana", "200"},
            {"orange", "300"}
        }, first);

        publish_sstable({
            {"banana", "500"},
            {"orange", std::nullopt}
        }, second);

        publish_sstable({
            {"banana", "900"},
            {"grape", "400"}
        }, third);

        const auto before1 = file_bytes(first);
        const auto before2 = file_bytes(second);
        const auto before3 = file_bytes(third);

        const auto stats = compact_sstables(
            {first, second, third},
            output
        );

        check(stats.input_entries == 7,
              "Wrong input count");

        check(stats.output_entries == 4,
              "Wrong output count");

        check(stats.duplicates_removed == 3,
              "Wrong duplicate count");

        std::cout << "[PASS] Duplicate entries removed\n";

        SSTableReader reader(output.string());

        check(reader.lookup("banana")->value == "900",
              "Newest value lost");

        std::cout << "[PASS] Newest value preserved\n";

        check(reader.lookup("apple")->value == "100",
              "Unique old value lost");

        check(reader.lookup("grape")->value == "400",
              "Unique new value lost");

        std::cout << "[PASS] Unique keys preserved\n";

        const auto tombstone = reader.lookup("orange");

        check(tombstone && !tombstone->value,
              "Tombstone lost");

        std::cout << "[PASS] Tombstone preserved\n";

        check(
            file_bytes(first) == before1 &&
            file_bytes(second) == before2 &&
            file_bytes(third) == before3,
            "Input files changed"
        );

        std::cout << "[PASS] Source SSTables preserved\n";

        const auto before_output = file_bytes(output);

        bool rejected = false;

        try {
            compact_sstables({first, second}, output);
        } catch (const std::exception&) {
            rejected = true;
        }

        check(rejected, "Existing output overwritten");

        check(file_bytes(output) == before_output,
              "Existing output changed");

        std::cout << "[PASS] Existing output preserved\n";

        std::cout << "Input entries: "
                  << stats.input_entries << '\n';

        std::cout << "Output entries: "
                  << stats.output_entries << '\n';

        std::cout << "Duplicates removed: "
                  << stats.duplicates_removed << '\n';

        std::cout << "All 6 compaction checks passed.\n";

        return 0;

    } catch (const std::exception& error) {
        std::cerr << "[FAIL] " << error.what() << '\n';
        return 1;
    }
}
