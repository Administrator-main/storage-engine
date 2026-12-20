#pragma once

#include "kv_store.hpp"
#include "wal.hpp"

#include <string>
#include <optional>
#include <cstddef>

class PersistentKVStore {
private:
    WriteAheadLog wal_;
    KVStore store_;
    bool failed_ = false;

    void ensure_healthy() const;

public:
    explicit PersistentKVStore(
        const std::string& path
    );

    void put(
        const std::string& key,
        const std::string& value
    );

    std::optional<std::string> get(
        const std::string& key
    ) const;

    bool erase(const std::string& key);

    std::size_t size() const;
};
