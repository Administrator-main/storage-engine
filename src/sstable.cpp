#include "sstable.hpp"
#include "wal_format.hpp"
#include "crc32.hpp"

#include <algorithm>
#include <iterator>
#include <cstdint>
#include <istream>
#include <ostream>
#include <stdexcept>

namespace {

constexpr std::uint32_t MAX_ENTRIES = 1000000;

void append_u32(
    std::string& output,
    std::uint32_t value
) {
    for (unsigned int i = 0; i < 4; ++i) {
        output.push_back(
            static_cast<char>(
                (value >> (8 * i)) & 0xFFu
            )
        );
    }
}

std::uint32_t decode_u32(const char* bytes) {
    std::uint32_t value = 0;

    for (unsigned int i = 0; i < 4; ++i) {
        value |=
            static_cast<std::uint32_t>(
                static_cast<unsigned char>(bytes[i])
            ) << (8 * i);
    }

    return value;
}

}

void write_sstable(
    std::ostream& output,
    std::vector<SSTableEntry> entries
) {
    if (entries.size() > MAX_ENTRIES) {
        throw std::runtime_error("Too many SSTable entries");
    }

    std::sort(
        entries.begin(),
        entries.end(),
        [](const auto& a, const auto& b) {
            return a.key < b.key;
        }
    );

    for (std::size_t i = 1; i < entries.size(); ++i) {
        if (entries[i - 1].key == entries[i].key) {
            throw std::runtime_error("Duplicate SSTable key");
        }
    }

    std::string header = "SCST";

    append_u32(header, 1);

    append_u32(
        header,
        static_cast<std::uint32_t>(entries.size())
    );

    append_u32(header, crc32(header));

    output.write(header.data(), header.size());

    for (const auto& entry : entries) {
        const auto bytes = encode_wal_record(
            {
                entry.value.has_value()
                    ? WALOperation::Put
                    : WALOperation::Delete,
                entry.key,
                entry.value.value_or("")
            },
            3
        );

        output.write(bytes.data(), bytes.size());
    }

    if (!output) {
        throw std::runtime_error("SSTable write failed");
    }
}

namespace {

std::uint32_t read_sstable_header(std::istream& input) {
    std::string header(16, '\0');

    input.read(header.data(), header.size());

    if (!input) {
        throw std::runtime_error("Incomplete SSTable header");
    }

    if (header.substr(0, 4) != "SCST") {
        throw std::runtime_error("Invalid SSTable magic");
    }

    if (decode_u32(header.data() + 12) !=
        crc32(header.substr(0, 12))) {
        throw std::runtime_error("SSTable header checksum mismatch");
    }

    const auto version = decode_u32(header.data() + 4);

    if (version != 1) {
        throw std::runtime_error("Unsupported SSTable version");
    }

    const auto count = decode_u32(header.data() + 8);

    if (count > MAX_ENTRIES) {
        throw std::runtime_error("Invalid SSTable entry count");
    }

    return count;
}

}

std::vector<SSTableEntry> read_sstable(
    std::istream& input
) {
    const auto count = read_sstable_header(input);

    std::vector<SSTableEntry> entries;

    for (std::uint32_t i = 0; i < count; ++i) {
        const auto record = read_wal_record(input, 3);

        if (!record) {
            throw std::runtime_error("Missing SSTable entry");
        }

        if (!entries.empty() &&
            entries.back().key >= record->key) {
            throw std::runtime_error("Invalid SSTable key ordering");
        }

        SSTableEntry entry{
            record->key,
            std::nullopt
        };

        if (record->operation == WALOperation::Put) {
            entry.value = record->value;
        }

        entries.push_back(entry);
    }

    if (input.peek() != std::char_traits<char>::eof()
        || input.bad() || !input.eof()) {
        throw std::runtime_error("Unexpected SSTable trailing data");
    }

    return entries;
}

SSTableReader::SSTableReader(
    const std::string& path,
    std::size_t stride
)
    : input_(path, std::ios::binary),
      stride_(stride) {

    if (!input_) {
        throw std::runtime_error("Cannot open SSTable");
    }

    if (stride_ == 0) {
        throw std::runtime_error("Invalid index stride");
    }

    entry_count_ = read_sstable_header(input_);

    std::string previous_key;

    for (std::size_t i = 0; i < entry_count_; ++i) {
        const auto offset = input_.tellg();

        if (offset == std::streampos(-1)) {
            throw std::runtime_error("Invalid SSTable offset");
        }

        const auto record = read_wal_record(input_, 3);

        if (!record) {
            throw std::runtime_error("Missing SSTable record");
        }

        if (i > 0 && previous_key >= record->key) {
            throw std::runtime_error("Invalid SSTable ordering");
        }

        if (i % stride_ == 0) {
            index_.push_back({
                record->key,
                offset,
                i
            });
        }

        previous_key = record->key;
    }

    if (input_.peek() != std::char_traits<char>::eof()
        || input_.bad() || !input_.eof()) {
        throw std::runtime_error("Invalid SSTable end");
    }
}

std::optional<SSTableEntry> SSTableReader::lookup(
    std::string_view key
) {
    if (index_.empty()) {
        return std::nullopt;
    }

    auto it = std::upper_bound(
        index_.begin(),
        index_.end(),
        key,
        [](std::string_view target, const IndexEntry& entry) {
            return target < std::string_view(entry.key);
        }
    );

    if (it == index_.begin()) {
        return std::nullopt;
    }

    const auto& index_entry = *std::prev(it);

    input_.clear();
    input_.seekg(index_entry.offset);

    if (!input_) {
        throw std::runtime_error("SSTable seek failed");
    }

    const auto limit = std::min(
        stride_,
        entry_count_ - index_entry.ordinal
    );

    for (std::size_t i = 0; i < limit; ++i) {
        const auto record = read_wal_record(input_, 3);

        if (!record) {
            throw std::runtime_error("Missing indexed record");
        }

        if (record->key == key) {
            SSTableEntry result{
                record->key,
                std::nullopt
            };

            if (record->operation == WALOperation::Put) {
                result.value = record->value;
            }

            return result;
        }

        if (record->key > key) {
            return std::nullopt;
        }
    }

    return std::nullopt;
}

std::size_t SSTableReader::entry_count() const {
    return entry_count_;
}

std::size_t SSTableReader::index_size() const {
    return index_.size();
}
