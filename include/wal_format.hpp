#pragma once

#include "wal.hpp"
#include <cstdint>

#include <string>
#include <optional>
#include <iosfwd>

struct WALRecord {
    WALOperation operation;
    std::string key;
    std::string value;
};

std::string wal_header(std::uint32_t version = 3);

std::uint32_t validate_wal_header(std::istream& input);

std::string encode_wal_record(
    const WALRecord& record,
    std::uint32_t version = 3
);

std::optional<WALRecord> read_wal_record(
    std::istream& input,
    std::uint32_t version = 3
);

#include <stdexcept>

class TruncatedWALRecord : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};
