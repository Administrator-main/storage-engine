#include "wal_format.hpp"
#include <unistd.h>
#include "wal.hpp"
#include "binary_record.hpp"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <cstdlib>

void check(bool condition, const std::string& message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

struct TempDirectory {
    std::filesystem::path path;

    TempDirectory() {
        std::string pattern =
            (std::filesystem::temp_directory_path()
             / "storagecore-wal-XXXXXX").string();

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
        const auto path = temp.path / "test.wal";

        {
            WriteAheadLog wal(path.string());

            wal.append_put("key", "first");
            wal.append_put("key", "second");
        }

        {
            WriteAheadLog wal(path.string());

            wal.append_delete("key");
        }

        std::ifstream input(path, std::ios::binary);

        check(input.is_open(), "Cannot read WAL");
        const auto version = validate_wal_header(input);
        check(version == 3, "New WAL must use version 3");



        auto first = read_wal_record(input, version);

        check(
            first &&
            first->operation == WALOperation::Put &&
            first->key == "key" &&
            first->value == "first",
            "Invalid first record"
        );

        std::cout << "[PASS] PUT record\n";



        auto second = read_wal_record(input, version);

        check(
            second &&
            second->operation == WALOperation::Put &&
            second->key == "key" &&
            second->value == "second",
            "Invalid second record"
        );

        std::cout << "[PASS] Overwrite history\n";



        auto third = read_wal_record(input, version);

        check(
            third &&
            third->operation == WALOperation::Delete &&
            third->key == "key" &&
            third->value.empty(),
            "Invalid DELETE record"
        );

        std::cout << "[PASS] DELETE record\n";

        check(
            input.peek() == std::char_traits<char>::eof()
            && !input.bad(),
            "Unexpected trailing data"
        );

        std::cout << "[PASS] Append across reopen\n";

        bool open_failed = false;

        try {
            WriteAheadLog invalid(
                (temp.path / "missing" / "test.wal").string()
            );
        } catch (const std::exception&) {
            open_failed = true;
        }

        check(open_failed, "Expected open failure");

        std::cout << "[PASS] File open error\n";

        std::cout << "All WAL checks passed.\n";

        return 0;

    } catch (const std::exception& error) {
        std::cerr << "[FAIL] " << error.what() << '\n';
        return 1;
    }
}
