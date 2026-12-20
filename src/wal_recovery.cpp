#include "wal_recovery.hpp"
#include "wal_format.hpp"

#include <filesystem>
#include <fstream>
#include <stdexcept>

KVStore recover_wal(const std::string& path) {
    KVStore store;

    if (!std::filesystem::exists(path)) {
        return store;
    }

    std::ifstream input(
        path,
        std::ios::binary
    );

    if (!input) {
        throw std::runtime_error(
            "Cannot open WAL for recovery"
        );
    }

    if (std::filesystem::file_size(path) == 0) {
        return store;
    }

    const auto version = validate_wal_header(input);

    while (const auto record = read_wal_record(input, version)) {
        if (record->operation == WALOperation::Put) {
            store.put(record->key, record->value);
        } else {
            store.erase(record->key);
        }
    }

    return store;
}
