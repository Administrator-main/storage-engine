#pragma once

#include <string>
#include <unordered_map>
#include <optional>
#include <cstddef>

class KVStore {
private:
    std::unordered_map<std::string, std::string> data_;

public:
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
