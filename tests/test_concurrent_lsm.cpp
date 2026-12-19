#include "lsm_store.hpp"

#include <atomic>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <thread>
#include <vector>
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
            / "storagecore-concurrent-XXXXXX"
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

constexpr int THREADS = 4;
constexpr int KEYS_PER_THREAD = 100;

std::string make_key(int thread, int index) {
    return "thread-" +
        std::to_string(thread) + "-" +
        std::to_string(index);
}

int main() {
    try {
        TempDirectory temp;

        {
            LSMStore store(temp.path);

            std::atomic<bool> failed{false};
            std::atomic<bool> start{false};

            std::vector<std::jthread> workers;

            for (int t = 0; t < THREADS; ++t) {
                workers.emplace_back([&, t] {

                    while (!start.load()) {
                        std::this_thread::yield();
                    }

                    try {
                        for (int i = 0;
                             i < KEYS_PER_THREAD;
                             ++i) {

                            const auto key = make_key(t, i);
                            const auto value = std::to_string(i);

                            store.put(key, value);

                            check(
                                store.get(key) == value,
                                "Concurrent write/read failed"
                            );

                            if (i % 10 == 0) {
                                store.erase(key);
                            }
                        }

                    } catch (...) {
                        failed.store(true);
                    }
                });
            }

            workers.emplace_back([&] {

                while (!start.load()) {
                    std::this_thread::yield();
                }

                try {
                    for (int i = 0; i < 4; ++i) {
                        store.flush();
                        store.compact();
                        store.collect_garbage();

                        std::this_thread::yield();
                    }

                } catch (...) {
                    failed.store(true);
                }
            });

            start.store(true);

            for (auto& worker : workers) {
                worker.join();
            }

            check(
                !failed.load(),
                "Concurrent operation failed"
            );

            std::cout << "[PASS] Concurrent reads and writes\n";
            std::cout << "[PASS] Concurrent maintenance calls\n";

            int live = 0;
            int deleted = 0;

            for (int t = 0; t < THREADS; ++t) {
                for (int i = 0; i < KEYS_PER_THREAD; ++i) {

                    const auto result =
                        store.get(make_key(t, i));

                    if (i % 10 == 0) {
                        check(!result,
                              "Deleted key resurrected");
                        ++deleted;
                    } else {
                        check(
                            result == std::to_string(i),
                            "Concurrent data lost"
                        );

                        ++live;
                    }
                }
            }

            check(live == 360, "Wrong live count");
            check(deleted == 40, "Wrong deleted count");

            std::cout << "[PASS] Data integrity verified\n";

            std::cout << "Live keys: " << live << '\n';
            std::cout << "Deleted keys: " << deleted << '\n';

            store.flush();
            store.compact();
            store.collect_garbage();
        }

        {
            LSMStore store(temp.path);

            for (int t = 0; t < THREADS; ++t) {
                for (int i = 0; i < KEYS_PER_THREAD; ++i) {

                    const auto result =
                        store.get(make_key(t, i));

                    if (i % 10 == 0) {
                        check(!result,
                              "Deleted key recovered");
                    } else {
                        check(
                            result == std::to_string(i),
                            "Data lost after restart"
                        );
                    }
                }
            }

            std::cout << "[PASS] Restart after concurrent workload\n";
        }

        std::cout
            << "All 4 concurrent LSM checks passed.\n";

        return 0;

    } catch (const std::exception& error) {
        std::cerr << "[FAIL] " << error.what() << '\n';
        return 1;
    }
}
