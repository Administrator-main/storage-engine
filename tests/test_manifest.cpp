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

struct TempDirectory {
    std::filesystem::path path;

    TempDirectory() {
        auto pattern = (
            std::filesystem::temp_directory_path()
            / "storagecore-manifest-XXXXXX"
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

        check(!load_manifest(temp.path),
              "Unexpected manifest");

        std::cout << "[PASS] Missing manifest\n";

        const Manifest first{
            2,
            {"segment-1.sst", "segment-2.sst"}
        };

        save_manifest(temp.path, first);

        check(load_manifest(temp.path) == first,
              "Manifest round trip failed");

        std::cout << "[PASS] Manifest round trip\n";

        const Manifest second{
            3,
            {"compacted-3.sst"}
        };

        save_manifest(temp.path, second);

        check(load_manifest(temp.path) == second,
              "Manifest replacement failed");

        std::cout << "[PASS] Atomic manifest replacement\n";

        expect_failure([&] {
            save_manifest(
                temp.path,
                Manifest{3, {"../unsafe.sst"}}
            );
        });

        std::cout << "[PASS] Unsafe filename rejected\n";

        expect_failure([&] {
            save_manifest(
                temp.path,
                Manifest{3, {"same.sst", "same.sst"}}
            );
        });

        std::cout << "[PASS] Duplicate filename rejected\n";

        check(load_manifest(temp.path) == second,
              "Valid manifest was changed");

        std::cout << "[PASS] Existing manifest preserved\n";

        const auto path = temp.path / "MANIFEST";

        {
            std::fstream file(
                path,
                std::ios::in |
                std::ios::out |
                std::ios::binary
            );

            file.seekg(8);

            char byte = 0;
            file.get(byte);

            file.seekp(8);
            file.put(byte ^ 1);
        }

        expect_failure([&] {
            load_manifest(temp.path);
        });

        std::cout << "[PASS] Manifest corruption rejected\n";

        save_manifest(temp.path, second);

        std::filesystem::resize_file(
            path,
            std::filesystem::file_size(path) - 1
        );

        expect_failure([&] {
            load_manifest(temp.path);
        });

        std::cout << "[PASS] Truncated manifest rejected\n";

        std::cout << "All 8 manifest checks passed.\n";

        return 0;

    } catch (const std::exception& error) {
        std::cerr << "[FAIL] " << error.what() << '\n';
        return 1;
    }
}
