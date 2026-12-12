#include <iostream>
#include "kv_store.hpp"

int main() {
    KVStore store;

    store.put("name", "Shuhei");
    store.put("language", "C++20");
    store.put("project", "StorageCore");

    const auto value = store.get("language");

    if (value.has_value()) {
        std::cout << "GET language: "
                  << value.value() << '\n';
    }

    std::cout << "Size: "
              << store.size() << '\n';

    store.erase("name");

    std::cout << "Size after erase: "
              << store.size() << '\n';

    return 0;
}
