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
