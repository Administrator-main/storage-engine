#include "persistent_kv_store.hpp"

#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>
#include <cstdlib>

int main(int argc, char* argv[]) {
    try {
        if (argc < 3) {
            std::cerr
                << "Usage: persistent_demo PATH COMMAND [KEY] [VALUE]\n";
            return 1;
        }

        const std::string path = argv[1];
        const std::string command = argv[2];

        const auto parent =
            std::filesystem::path(path).parent_path();

        if (!parent.empty()) {
            std::filesystem::create_directories(parent);
        }

        PersistentKVStore store(path);

        if (command == "put" && argc == 5) {
            store.put(argv[3], argv[4]);
            std::cout << "OK\n";

        } else if (command == "get" && argc == 4) {
            const auto value = store.get(argv[3]);

            if (value.has_value()) {
                std::cout << *value << '\n';
            } else {
                std::cout << "Key not found\n";
            }

        } else if (command == "delete" && argc == 4) {
            std::cout << std::boolalpha
                      << store.erase(argv[3]) << '\n';

        } else if (command == "size" && argc == 3) {
            std::cout << store.size() << '\n';

        } else if (command == "crash-put" && argc == 5) {
            store.put(argv[3], argv[4]);

            std::cout << "Write completed. Simulating abrupt exit.\n"
                      << std::flush;

            std::_Exit(99);

        } else {
            throw std::runtime_error("Invalid command");
        }

        return 0;

    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
