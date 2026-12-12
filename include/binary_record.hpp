#pragma once

#include <string>
#include <optional>
#include <iostream>

struct BinaryRecord {
    std::string key;
    std::string value;
};

void write_record(
    std::ostream& output,
    const BinaryRecord& record
);

std::optional<BinaryRecord> read_record(
    std::istream& input
);
