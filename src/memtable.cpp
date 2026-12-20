#include "memtable.hpp"

void MemTable::put(
    const std::string& key,
    const std::string& value
) {
    entries_[key] = value;
}

void MemTable::erase(const std::string& key) {
    entries_[key] = std::nullopt;
}

std::optional<SSTableEntry> MemTable::lookup(
    const std::string& key
) const {
    const auto it = entries_.find(key);

    if (it == entries_.end()) {
        return std::nullopt;
    }

    return SSTableEntry{
        it->first,
        it->second
    };
}

std::vector<SSTableEntry> MemTable::snapshot() const {
    std::vector<SSTableEntry> result;

    result.reserve(entries_.size());

    for (const auto& [key, value] : entries_) {
        result.push_back({key, value});
    }

    return result;
}

std::size_t MemTable::size() const {
    return entries_.size();
}

void MemTable::clear() {
    entries_.clear();
}
