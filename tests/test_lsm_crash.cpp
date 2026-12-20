#include "lsm_store.hpp"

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
            / "storagecore-crash-XXXXXX"
        ).string();

        if (::mkdtemp(pattern.data()) == nullptr) {
            throw std::runtime_error(
                "Cannot create temp directory"
            );
        }

        path = pattern;
    }

    ~TempDirectory() {
        std::error_code error;
        std::filesystem::remove_all(path, error);
    }
};

void test_crash(
    FlushStage target,
    const char* name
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
        store.put("pending", "999");
    }

    const pid_t child = ::fork();

    check(child >= 0, "fork failed");

    if (child == 0) {
        try {
            LSMStore store(temp.path);

            store.flush(
                [target](FlushStage stage) {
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

    {
        LSMStore recovered(temp.path);

        check(
            recovered.get("apple") == "100",
            "Previously flushed data lost"
        );

        check(
            recovered.get("banana") == "500",
            "Latest value lost"
        );

        check(
            !recovered.get("orange"),
            "Deleted key resurrected"
        );

        check(
            recovered.get("pending") == "999",
            "Pending value lost"
        );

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
            reopened.get("banana") == "500",
            "Recovered value changed"
        );

        check(
            !reopened.get("orange"),
            "Deleted value resurrected after restart"
        );
    }

    std::cout << "[PASS] " << name << '\n';
}

int main() {
    try {
        test_crash(
            FlushStage::BeforePublish,
            "Crash before SSTable publication"
        );

        test_crash(
            FlushStage::AfterPublish,
            "Crash after SSTable publication"
        );

        test_crash(
            FlushStage::AfterDirectorySync,
            "Crash after directory sync"
        );

        test_crash(
            FlushStage::AfterOldWALClose,
            "Crash after old WAL close"
        );

        test_crash(
            FlushStage::AfterNewWALOpen,
            "Crash after new WAL creation"
        );

        test_crash(
            FlushStage::AfterMemTableClear,
            "Crash after MemTable clear"
        );

        std::cout
            << "All 6 LSM crash injection tests passed.\n";

        return 0;

    } catch (const std::exception& error) {
        std::cerr << "[FAIL] " << error.what() << '\n';
        return 1;
    }
}
