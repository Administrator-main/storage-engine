#pragma once

#include "sstable.hpp"

#include <map>
#include <optional>
#include <string>
#include <vector>

class MemTable {
private:
    std::map<
        std::string,
        std::optional<std::string>
    > entries_;

public:
    void put(
        const std::string& key,
        const std::string& value
    );

    void erase(const std::string& key);

    std::optional<SSTableEntry> lookup(
        const std::string& key
    ) const;

    std::vector<SSTableEntry> snapshot() const;

    std::size_t size() const;

    void clear();
};
