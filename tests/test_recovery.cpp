#include "persistent_kv_store.hpp"

#include <unistd.h>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <cstdlib>
#include <string>
#include <optional>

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
             / "storagecore-recovery-XXXXXX").string();

        if (::mkdtemp(pattern.data()) == nullptr) {
            throw std::runtime_error("Cannot create temp directory");
        }

        path = pattern;
    }

    ~TempDirectory() {
        std::error_code error;
        std::filesystem::remove_all(path, error);
    }
};

template <typename Function>
void expect_failure(Function function) {
    bool failed = false;

    try {
        function();
    } catch (const std::exception&) {
        failed = true;
    }

    check(failed, "Expected recovery failure");
}

int main() {
    try {
        TempDirectory temp;

        const auto path = temp.path / "store.wal";

        {
            PersistentKVStore store(path.string());

            check(store.size() == 0, "New store not empty");

            store.put("a", "100");
            store.put("b", "200");
            store.put("empty", "");

            store.put("a", "300");

            check(store.erase("b"), "Delete failed");
            check(!store.erase("missing"), "Invalid delete");

            store.put("binary", std::string("A\0B", 3));
        }

        {
            PersistentKVStore store(path.string());

            check(store.size() == 3, "Wrong recovered size");

            check(
                store.get("a") ==
                    std::optional<std::string>{"300"},
                "Overwrite recovery failed"
            );

            check(
                !store.get("b").has_value(),
                "Deleted key resurrected"
            );

            check(
                store.get("empty") ==
                    std::optional<std::string>{""},
                "Empty value recovery failed"
            );

            check(
                store.get("binary") ==
                    std::optional<std::string>{
                        std::string("A\0B", 3)
                    },
                "Binary value recovery failed"
            );

            std::cout << "[PASS] Recovery after reopen\n";
            std::cout << "[PASS] Overwrite recovery\n";
            std::cout << "[PASS] Delete recovery\n";
            std::cout << "[PASS] Empty value recovery\n";
            std::cout << "[PASS] Binary value recovery\n";

            store.put("new", "value");
        }

        {
            PersistentKVStore store(path.string());

            check(
                store.get("new") ==
                    std::optional<std::string>{"value"},
                "Append after recovery failed"
            );

            check(store.size() == 4, "Wrong final size");

            std::cout << "[PASS] Append after recovery\n";
        }

        const auto truncated = temp.path / "truncated.wal";

        std::filesystem::copy_file(path, truncated);

        std::filesystem::resize_file(
            truncated,
            std::filesystem::file_size(truncated) - 1
        );

        {
            PersistentKVStore store(truncated.string());

            check(store.size() == 3,
                  "Wrong recovered size after tail repair");

            check(!store.get("new").has_value(),
                  "Incomplete record was recovered");

            check(store.get("a") ==
                  std::optional<std::string>{"300"},
                  "Valid record lost during tail repair");
        }

        std::cout << "[PASS] Truncated WAL recovered\n";

        const auto invalid = temp.path / "invalid.wal";

        {
            std::ofstream output(invalid, std::ios::binary);

            output.put(static_cast<char>(0xFF));
            output.close();

            check(static_cast<bool>(output), "Test write failed");
        }

        expect_failure([&] {
            PersistentKVStore store(invalid.string());
        });

        std::cout << "[PASS] Invalid operation rejected\n";

        std::cout << "All 8 recovery checks passed.\n";

        return 0;

    } catch (const std::exception& error) {
        std::cerr << "[FAIL] " << error.what() << '\n';
        return 1;
    }
}
