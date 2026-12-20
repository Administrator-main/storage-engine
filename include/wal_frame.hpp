#pragma once

#include <iosfwd>
#include <optional>
#include <string>
#include <string_view>

std::string encode_wal_frame(
    std::string_view payload
);

std::optional<std::string> read_wal_frame(
    std::istream& input
);
