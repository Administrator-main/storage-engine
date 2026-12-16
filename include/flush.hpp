#pragma once

#include "memtable.hpp"
#include <filesystem>

void flush_memtable(
    const MemTable& table,
    const std::filesystem::path& destination
);
