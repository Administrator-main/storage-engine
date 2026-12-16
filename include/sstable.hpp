#pragma once

#include <iosfwd>
#include <optional>
#include <string>
#include <vector>

struct SSTableEntry {
    std::string key;
    std::optional<std::string> value;

    bool operator==(const SSTableEntry&) const = default;
};

void write_sstable(
    std::ostream& output,
    std::vector<SSTableEntry> entries
);

std::vector<SSTableEntry> read_sstable(
    std::istream& input
);
