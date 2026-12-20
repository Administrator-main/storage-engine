#include "lsm_store.hpp"
#include "manifest.hpp"

#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <cstdlib>
#include <unistd.h>
#include <sys/wait.h>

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
            / "storagecore-manifest-crash-XXXXXX"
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

void test_crash(
    CompactionStage target,
    const char* name,
    bool repeated
) {
    TempDirectory temp;

    {
        LSMStore store(temp.path);

        store.put("apple", "100");
        store.put("banana", "200");
        store.put("orange", "300");
        store.flush();

        store.put("banana", "500");
        store.erase("orange");
        store.flush();

        if (repeated) {
            store.compact();

            store.put("banana", "900");
            store.flush();
        }

        store.put("pending", "999");
    }

    const auto previous = load_manifest(temp.path);

    const auto child = ::fork();

    check(child >= 0, "fork failed");

    if (child == 0) {
        try {
            LSMStore store(temp.path);

            store.compact(
                [target](CompactionStage stage) {
                    if (stage == target) {
                        ::_exit(77);
                    }
                }
            );

            ::_exit(78);

        } catch (...) {
            ::_exit(79);
        }
    }

    int status = 0;

    check(
        ::waitpid(child, &status, 0) == child,
        "waitpid failed"
    );

    check(
        WIFEXITED(status) &&
        WEXITSTATUS(status) == 77,
        "Expected crash was not injected"
    );

    const bool before_rename =
        target == CompactionStage::AfterSSTablePublication ||
        target == CompactionStage::BeforeManifestRename;

    const auto current = load_manifest(temp.path);

    if (before_rename) {
        check(
            current == previous,
            "Manifest changed before publication"
        );
    } else {
        check(
            current &&
            current->covered_through ==
                (repeated ? 3u : 2u),
            "New manifest missing"
        );
    }

    {
        LSMStore recovered(temp.path);

        check(
            recovered.get("apple") == "100",
            "Unique data lost"
        );

        check(
            recovered.get("banana") ==
                (repeated ? "900" : "500"),
            "Latest value lost"
        );

        check(
            !recovered.get("orange"),
            "Deleted key resurrected"
        );

        check(
            recovered.get("pending") == "999",
            "Active WAL data lost"
        );

        check(
            recovered.sstable_count() ==
                (before_rename ? 2u : 1u),
            "Wrong recovered SSTable count"
        );

        recovered.compact();

        recovered.put("after-crash", "recovered");
        recovered.flush();
    }

    {
        LSMStore reopened(temp.path);

        check(
            reopened.get("after-crash") == "recovered",
            "Post-crash write lost"
        );

        check(
            reopened.get("pending") == "999",
            "Recovered pending data lost"
        );

        check(
            !reopened.get("orange"),
            "Tombstone lost after restart"
        );
    }

    std::cout << "[PASS] "
              << (repeated ? "Repeated: " : "Initial: ")
              << name << '\n';
}

int main() {
    try {
        for (bool repeated : {false, true}) {
            test_crash(
                CompactionStage::AfterSSTablePublication,
                "After SSTable publication",
                repeated
            );

            test_crash(
                CompactionStage::BeforeManifestRename,
                "Before manifest rename",
                repeated
            );

            test_crash(
                CompactionStage::AfterManifestRename,
                "After manifest rename",
                repeated
            );

            test_crash(
                CompactionStage::AfterManifestSync,
                "After manifest sync",
                repeated
            );

            test_crash(
                CompactionStage::AfterInstall,
                "After in-memory installation",
                repeated
            );
        }

        std::cout
            << "All 10 manifest crash tests passed.\n";

        return 0;

    } catch (const std::exception& error) {
        std::cerr << "[FAIL] " << error.what() << '\n';
        return 1;
    }
}
