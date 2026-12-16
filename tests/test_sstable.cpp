#include "sstable.hpp"

#include <iostream>
#include <sstream>
#include <stdexcept>

void check(bool condition, const char* message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

template <typename Function>
void expect_failure(Function function) {
    bool failed = false;

    try {
        function();
    } catch (const std::exception&) {
        failed = true;
    }

    check(failed, "Expected failure");
}

int main() {
    try {
        std::ostringstream output;

        write_sstable(output, {
            {"orange", std::nullopt},
            {"banana", "300"},
            {"empty", ""},
            {"apple", "100"},
            {"binary", std::string("A\0B", 3)}
        });

        const auto data = output.str();

        std::istringstream input(data);
        const auto entries = read_sstable(input);

        check(entries.size() == 5, "Wrong entry count");

        check(entries[0].key == "apple", "Wrong sort order");
        check(entries[1].key == "banana", "Wrong sort order");

        std::cout << "[PASS] Sorted keys\n";

        check(entries[1].value == "300", "Wrong value");

        std::cout << "[PASS] Value round trip\n";

        check(
            entries[2].value == std::string("A\0B", 3),
            "Wrong binary value"
        );

        std::cout << "[PASS] Binary value\n";

        check(entries[3].value == "", "Wrong empty value");

        std::cout << "[PASS] Empty value\n";

        check(!entries[4].value.has_value(), "Wrong tombstone");

        std::cout << "[PASS] Tombstone\n";

        expect_failure([] {
            std::ostringstream duplicate;

            write_sstable(duplicate, {
                {"key", "first"},
                {"key", "second"}
            });
        });

        std::cout << "[PASS] Duplicate key rejected\n";

        auto damaged = data;
        damaged[8] ^= 1;

        expect_failure([&] {
            std::istringstream corrupted(damaged);
            read_sstable(corrupted);
        });

        std::cout << "[PASS] Header corruption rejected\n";

        damaged = data;
        damaged[16 + 8] ^= 1;

        expect_failure([&] {
            std::istringstream corrupted(damaged);
            read_sstable(corrupted);
        });

        std::cout << "[PASS] Entry corruption rejected\n";

        expect_failure([&] {
            std::istringstream truncated(
                data.substr(0, data.size() - 1)
            );

            read_sstable(truncated);
        });

        std::cout << "[PASS] Truncated SSTable rejected\n";

        expect_failure([&] {
            std::istringstream trailing(data + "X");
            read_sstable(trailing);
        });

        std::cout << "[PASS] Trailing data rejected\n";

        std::cout << "All 10 SSTable checks passed.\n";

        return 0;

    } catch (const std::exception& error) {
        std::cerr << "[FAIL] " << error.what() << '\n';
        return 1;
    }
}
