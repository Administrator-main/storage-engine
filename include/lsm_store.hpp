#pragma once

#include "memtable.hpp"
#include "sstable_set.hpp"
#include "wal.hpp"
#include "flush.hpp"
#include "compaction.hpp"
#include "manifest.hpp"

#include <filesystem>
#include <memory>
#include <mutex>
#include <cstdint>

enum class CompactionStage {
    AfterSSTablePublication,
    BeforeManifestRename,
    AfterManifestRename,
    AfterManifestSync,
    AfterInstall
};

using CompactionHook =
    std::function<void(CompactionStage)>;

struct GarbageCollectionStats {
    std::size_t files_removed = 0;
    std::uintmax_t bytes_reclaimed = 0;
};

class LSMStore {
private:
    mutable std::mutex mutex_;
    std::filesystem::path directory_;
    int lock_fd_ = -1;

    std::uint64_t generation_ = 1;

    MemTable memory_;
    SSTableSet disk_;

    std::vector<std::filesystem::path> active_tables_;

    std::unique_ptr<WriteAheadLog> wal_;

    bool failed_ = false;

    void ensure_healthy() const;
    void open_active_wal();
    void recover_active_wal();

public:
    explicit LSMStore(
        const std::filesystem::path& directory
    );

    ~LSMStore();

    LSMStore(const LSMStore&) = delete;
    LSMStore& operator=(const LSMStore&) = delete;

    void put(
        const std::string& key,
        const std::string& value
    );

    void erase(const std::string& key);

    std::optional<std::string> get(
        const std::string& key
    );

    void flush(const FlushHook& hook = {});

    CompactionStats compact(const CompactionHook& hook = {});

    GarbageCollectionStats collect_garbage();

    std::size_t memtable_size() const;
    std::size_t sstable_count() const;
    std::uint64_t generation() const;
};
