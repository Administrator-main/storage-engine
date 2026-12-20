#include "sstable_set.hpp"

#ifndef STORAGECORE_INDEX_STRIDE
#define STORAGECORE_INDEX_STRIDE 8
#endif

void SSTableSet::add(const std::string& path) {
    tables_.push_back(
        std::make_unique<SSTableReader>(path, STORAGECORE_INDEX_STRIDE)
    );
}

std::optional<SSTableEntry> SSTableSet::lookup(
    const std::string& key
) {
    for (auto it = tables_.rbegin();
         it != tables_.rend();
         ++it) {

        auto result = (*it)->lookup(key);

        if (result.has_value()) {
            return result;
        }
    }

    return std::nullopt;
}

std::size_t SSTableSet::size() const {
    return tables_.size();
}

std::optional<std::string> lookup_lsm(
    const MemTable& memory,
    SSTableSet& disk,
    const std::string& key
) {
    const auto current = memory.lookup(key);

    if (current.has_value()) {
        return current->value;
    }

    const auto stored = disk.lookup(key);

    if (stored.has_value()) {
        return stored->value;
    }

    return std::nullopt;
}
