#pragma once

#include "sstable.hpp"
#include "memtable.hpp"

#include <memory>
#include <optional>
#include <string>
#include <vector>

class SSTableSet {
private:
    std::vector<
        std::unique_ptr<SSTableReader>
    > tables_;

public:
    void add(const std::string& path);

    std::optional<SSTableEntry> lookup(
        const std::string& key
    );

    std::size_t size() const;
};

std::optional<std::string> lookup_lsm(
    const MemTable& memory,
    SSTableSet& disk,
    const std::string& key
);
