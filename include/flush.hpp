#pragma once

#include "memtable.hpp"
#include <filesystem>
#include <functional>

enum class FlushStage {
    BeforePublish,
    AfterPublish,
    AfterDirectorySync,
    AfterOldWALClose,
    AfterNewWALOpen,
    AfterMemTableClear
};

using FlushHook = std::function<void(FlushStage)>;

void flush_memtable(
    const MemTable& table,
    const std::filesystem::path& destination,
    const FlushHook& hook = {}
);

void publish_sstable(
    std::vector<SSTableEntry> entries,
    const std::filesystem::path& destination,
    const FlushHook& hook = {}
);
