#pragma once

#include <iosfwd>
#include <fstream>
#include <string_view>
#include <cstddef>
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

class SSTableReader {
private:
    struct IndexEntry {
        std::string key;
        std::streampos offset;
        std::size_t ordinal;
    };

    std::ifstream input_;
    std::vector<IndexEntry> index_;
    std::size_t entry_count_ = 0;
    std::size_t stride_;

public:
    explicit SSTableReader(
        const std::string& path,
        std::size_t stride = 64
    );

    std::optional<SSTableEntry> lookup(
        std::string_view key
    );

    std::size_t entry_count() const;
    std::size_t index_size() const;
};
