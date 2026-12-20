#pragma once

#include <filesystem>
#include <vector>
#include <cstddef>

struct CompactionStats {
    std::size_t input_entries = 0;
    std::size_t output_entries = 0;
    std::size_t duplicates_removed = 0;
};

CompactionStats compact_sstables(
    const std::vector<std::filesystem::path>& inputs,
    const std::filesystem::path& output
);
