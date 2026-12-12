#include "wal_recovery.hpp"
#include "wal.hpp"
#include "binary_record.hpp"

#include <filesystem>
#include <fstream>
#include <stdexcept>

KVStore recover_wal(const std::string& path) {
    KVStore store;

    if (!std::filesystem::exists(path)) {
        return store;
    }

    std::ifstream input(path, std::ios::binary);

    if (!input) {
        throw std::runtime_error("Cannot open WAL for recovery");
    }

    while (true) {
        const int operation = input.get();

        if (operation == std::char_traits<char>::eof()) {
            if (input.eof() && !input.bad()) {
                break;
            }

            throw std::runtime_error("WAL read failed");
        }

        if (operation != static_cast<int>(WALOperation::Put) &&
            operation != static_cast<int>(WALOperation::Delete)) {
            throw std::runtime_error("Invalid WAL operation");
        }

        const auto record = read_record(input);

        if (!record.has_value()) {
            throw std::runtime_error("Incomplete WAL record");
        }

        if (operation == static_cast<int>(WALOperation::Put)) {
            store.put(record->key, record->value);
        } else {
            if (!record->value.empty()) {
                throw std::runtime_error("Invalid DELETE record");
            }

            store.erase(record->key);
        }
    }

    return store;
}
