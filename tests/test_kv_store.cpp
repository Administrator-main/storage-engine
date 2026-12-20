#include "kv_store.hpp"

#include <iostream>
#include <stdexcept>
#include <string>
#include <optional>

void check(bool condition, const std::string& message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

void test_put_and_get() {
    KVStore store;

    store.put("language", "C++20");

    check(
        store.get("language") == std::optional<std::string>{"C++20"},
        "Incorrect value"
    );
}

void test_overwrite() {
    KVStore store;

    store.put("key", "old");
    store.put("key", "new");

    check(
        store.get("key") == std::optional<std::string>{"new"},
        "Overwrite failed"
    );

    check(store.size() == 1, "Duplicate key created");
}

void test_missing_key() {
    KVStore store;

    check(
        !store.get("unknown").has_value(),
        "Missing key returned a value"
    );
}

void test_erase() {
    KVStore store;

    store.put("key", "value");

    check(store.erase("key"), "Erase failed");
    check(!store.get("key").has_value(), "Key still exists");
    check(store.size() == 0, "Incorrect size");
}

void test_erase_missing() {
    KVStore store;

    check(
        !store.erase("unknown"),
        "Missing key erase returned true"
    );
}

void test_size() {
    KVStore store;

    check(store.size() == 0, "Initial size is not zero");

    store.put("a", "1");
    store.put("b", "2");
    store.put("c", "3");

    check(store.size() == 3, "Incorrect insertion count");

    store.erase("b");

    check(store.size() == 2, "Incorrect deletion count");
}

void test_empty_value() {
    KVStore store;

    store.put("empty", "");

    const auto value = store.get("empty");

    check(value.has_value(), "Empty value treated as missing");
    check(value->empty(), "Value is not empty");
}

void test_empty_key() {
    KVStore store;

    store.put("", "value");

    check(
        store.get("") == std::optional<std::string>{"value"},
        "Empty key failed"
    );
}

void test_double_erase() {
    KVStore store;

    store.put("key", "value");

    check(store.erase("key"), "First erase failed");
    check(!store.erase("key"), "Second erase should fail");
}

void test_large_dataset() {
    KVStore store;

    constexpr int count = 100000;

    for (int i = 0; i < count; ++i) {
        const auto key = std::to_string(i);

        store.put("key_" + key, "value_" + key);
    }

    check(store.size() == count, "Incorrect dataset size");

    for (int i = 0; i < count; ++i) {
        const auto key = std::to_string(i);

        check(
            store.get("key_" + key) ==
                std::optional<std::string>{"value_" + key},
            "Dataset value mismatch"
        );
    }
}

void run_test(const std::string& name, void (*test)()) {
    test();

    std::cout << "[PASS] " << name << '\n';
}

int main() {
    try {
        run_test("Put and get", test_put_and_get);
        run_test("Overwrite", test_overwrite);
        run_test("Missing key", test_missing_key);
        run_test("Erase", test_erase);
        run_test("Erase missing key", test_erase_missing);
        run_test("Size", test_size);
        run_test("Empty value", test_empty_value);
        run_test("Empty key", test_empty_key);
        run_test("Double erase", test_double_erase);
        run_test("Large dataset", test_large_dataset);

        std::cout << "\nAll 10 tests passed.\n";

        return 0;
    } catch (const std::exception& error) {
        std::cerr << "[FAIL] " << error.what() << '\n';

        return 1;
    }
}
