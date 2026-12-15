#pragma once

#include "wal.hpp"

#include <string>
#include <optional>
#include <iosfwd>

struct WALRecord {
    WALOperation operation;
    std::string key;
    std::string value;
};

std::string wal_header();

void validate_wal_header(std::istream& input);

std::string encode_wal_record(
    const WALRecord& record
);

std::optional<WALRecord> read_wal_record(
    std::istream& input
);

#include <stdexcept>

class TruncatedWALRecord : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};
