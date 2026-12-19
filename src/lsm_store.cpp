#include "lsm_store.hpp"
#include "wal_format.hpp"
#include "flush.hpp"

#include <fcntl.h>
#include <unistd.h>
#include <sys/file.h>

#include <cerrno>
#include <charconv>
#include <fstream>
#include <limits>
#include <map>
#include <utility>
#include <unordered_set>
#include <string_view>
#include <stdexcept>
#include <system_error>

namespace {

std::string segment_name(
    std::uint64_t generation,
    const std::string& extension
) {
    return "segment-" +
        std::to_string(generation) + extension;
}

void sync_directory(
    const std::filesystem::path& path
) {
    const int fd = ::open(
        path.c_str(),
        O_RDONLY | O_DIRECTORY | O_CLOEXEC
    );

    if (fd == -1) {
        throw std::system_error(
            errno,
            std::generic_category(),
            "Cannot open database directory"
        );
    }

    int result;

    do {
        result = ::fsync(fd);
    } while (result == -1 && errno == EINTR);

    const int error = errno;

    ::close(fd);

    if (result == -1) {
        throw std::system_error(
            error,
            std::generic_category(),
            "Directory sync failed"
        );
    }
}

struct SegmentState {
    bool wal = false;
    bool sstable = false;
};

}

LSMStore::LSMStore(
    const std::filesystem::path& directory
)
    : directory_(directory) {

    if (!std::filesystem::is_directory(directory_)) {
        throw std::runtime_error(
            "Database directory must exist"
        );
    }

    const auto lock_path = directory_ / ".lsm.lock";

    lock_fd_ = ::open(
        lock_path.c_str(),
        O_CREAT | O_RDWR | O_CLOEXEC,
        0644
    );

    if (lock_fd_ == -1) {
        throw std::system_error(
            errno,
            std::generic_category(),
            "Cannot open database lock"
        );
    }

    try {
        int result;

        do {
            result = ::flock(
                lock_fd_,
                LOCK_EX | LOCK_NB
            );
        } while (result == -1 && errno == EINTR);

        if (result == -1) {
            throw std::runtime_error(
                "Database is already open"
            );
        }

        std::map<std::uint64_t, SegmentState> segments;

        for (const auto& item :
            std::filesystem::directory_iterator(directory_)) {

            const auto name = item.path().filename().string();
            const auto extension = item.path().extension().string();

            if (!name.starts_with("segment-") ||
                (extension != ".sst" &&
                 extension != ".wal")) {
                continue;
            }

            if (!item.is_regular_file()) {
                throw std::runtime_error("Invalid segment file");
            }

            const auto digits = name.substr(
                8,
                name.size() - 8 - extension.size()
            );

            std::uint64_t id = 0;

            const auto parsed = std::from_chars(
                digits.data(),
                digits.data() + digits.size(),
                id
            );

            if (parsed.ec != std::errc{} ||
                parsed.ptr != digits.data() + digits.size() ||
                id == 0 || std::to_string(id) != digits) {
                throw std::runtime_error(
                    "Invalid segment generation"
                );
            }

            if (extension == ".wal") {
                segments[id].wal = true;
            } else {
                segments[id].sstable = true;
            }
        }

        const auto manifest =
            load_manifest(directory_).value_or(Manifest{});

        if (manifest.covered_through > 0 &&
            (segments.empty() ||
             manifest.covered_through >=
                 segments.rbegin()->first)) {
            throw std::runtime_error(
                "Manifest generation exceeds available segments"
            );
        }

        for (const auto& table : manifest.tables) {
            const auto path = directory_ / table;

            disk_.add(path.string());
            active_tables_.push_back(path);
        }

        std::uint64_t expected =
            manifest.covered_through + 1;

        for (const auto& [id, state] : segments) {

            if (id <= manifest.covered_through) {
                continue;
            }

            if (id != expected || !state.wal) {
                throw std::runtime_error(
                    "Missing segment generation or WAL"
                );
            }

            if (state.sstable) {
                const auto path =
                    directory_ / segment_name(id, ".sst");

                disk_.add(path.string());
                active_tables_.push_back(path);

            } else if (id != segments.rbegin()->first) {
                throw std::runtime_error(
                    "Unexpected unflushed older segment"
                );
            }

            if (id ==
                std::numeric_limits<std::uint64_t>::max()) {
                throw std::runtime_error(
                    "Generation limit reached"
                );
            }

            expected = id + 1;
        }

        if (!segments.empty()) {
            const auto& [last_id, state] =
                *segments.rbegin();

            generation_ = state.sstable
                ? last_id + 1
                : last_id;
        }

        open_active_wal();
        recover_active_wal();

    } catch (...) {
        wal_.reset();
        ::close(lock_fd_);
        lock_fd_ = -1;
        throw;
    }
}

LSMStore::~LSMStore() {
    wal_.reset();

    if (lock_fd_ != -1) {
        ::close(lock_fd_);
    }
}

void LSMStore::open_active_wal() {
    const auto path =
        directory_ / segment_name(generation_, ".wal");

    wal_ = std::make_unique<WriteAheadLog>(
        path.string(),
        WALRecoveryPolicy::RepairIncompleteTail
    );

    sync_directory(directory_);
}

void LSMStore::recover_active_wal() {
    const auto path =
        directory_ / segment_name(generation_, ".wal");

    std::ifstream input(path, std::ios::binary);

    if (!input) {
        throw std::runtime_error(
            "Cannot open active WAL"
        );
    }

    const auto version = validate_wal_header(input);

    if (version != 3) {
        throw std::runtime_error(
            "LSM segments require WAL v3"
        );
    }

    while (const auto record =
        read_wal_record(input, version)) {

        if (record->operation == WALOperation::Put) {
            memory_.put(record->key, record->value);
        } else {
            memory_.erase(record->key);
        }
    }
}

void LSMStore::ensure_healthy() const {
    if (failed_) {
        throw std::runtime_error(
            "LSMStore failed; restart required"
        );
    }
}

void LSMStore::put(
    const std::string& key,
    const std::string& value
) {
    std::lock_guard<std::mutex> lock(mutex_);
    ensure_healthy();

    try {
        wal_->append_put(key, value);
        memory_.put(key, value);
    } catch (...) {
        failed_ = true;
        throw;
    }
}

void LSMStore::erase(const std::string& key) {
    std::lock_guard<std::mutex> lock(mutex_);
    ensure_healthy();

    try {
        wal_->append_delete(key);
        memory_.erase(key);
    } catch (...) {
        failed_ = true;
        throw;
    }
}

std::optional<std::string> LSMStore::get(
    const std::string& key
) {
    std::lock_guard<std::mutex> lock(mutex_);
    ensure_healthy();

    return lookup_lsm(memory_, disk_, key);
}

void LSMStore::flush(const FlushHook& hook) {
    std::lock_guard<std::mutex> lock(mutex_);
    ensure_healthy();

    if (memory_.size() == 0) {
        return;
    }

    if (generation_ ==
        std::numeric_limits<std::uint64_t>::max()) {
        throw std::runtime_error(
            "Generation limit reached"
        );
    }

    try {
        const auto destination =
            directory_ /
            segment_name(generation_, ".sst");

        flush_memtable(memory_, destination, hook);

        disk_.add(destination.string());
        active_tables_.push_back(destination);

        wal_.reset();

        if (hook) {
            hook(FlushStage::AfterOldWALClose);
        }

        ++generation_;

        open_active_wal();

        if (hook) {
            hook(FlushStage::AfterNewWALOpen);
        }

        memory_.clear();

        if (hook) {
            hook(FlushStage::AfterMemTableClear);
        }

    } catch (...) {
        failed_ = true;
        throw;
    }
}

std::size_t LSMStore::memtable_size() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return memory_.size();
}

std::size_t LSMStore::sstable_count() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return disk_.size();
}

std::uint64_t LSMStore::generation() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return generation_;
}

CompactionStats LSMStore::compact(
    const CompactionHook& hook
) {
    std::lock_guard<std::mutex> lock(mutex_);
    ensure_healthy();

    if (active_tables_.size() < 2) {
        return {};
    }

    try {
        const auto covered = generation_ - 1;

        std::filesystem::path destination;

        std::uint64_t attempt = 0;

        do {
            destination = directory_ /
                ("compacted-" +
                 std::to_string(covered) + "-" +
                 std::to_string(attempt) + ".sst");

            if (!std::filesystem::exists(destination)) {
                break;
            }

            if (attempt ==
                std::numeric_limits<std::uint64_t>::max()) {
                throw std::runtime_error(
                    "Compaction filename exhausted"
                );
            }

            ++attempt;

        } while (true);

        const auto stats = compact_sstables(
            active_tables_,
            destination
        );

        if (hook) {
            hook(CompactionStage::AfterSSTablePublication);
        }

        SSTableSet replacement;

        replacement.add(destination.string());

        Manifest manifest{
            covered,
            {destination.filename().string()}
        };

        save_manifest(
            directory_,
            manifest,
            [&](ManifestStage stage) {
                if (!hook) {
                    return;
                }

                switch (stage) {
                case ManifestStage::BeforeRename:
                    hook(CompactionStage::BeforeManifestRename);
                    break;

                case ManifestStage::AfterRename:
                    hook(CompactionStage::AfterManifestRename);
                    break;

                case ManifestStage::AfterDirectorySync:
                    hook(CompactionStage::AfterManifestSync);
                    break;
                }
            }
        );

        disk_ = std::move(replacement);

        active_tables_ = {destination};

        if (hook) {
            hook(CompactionStage::AfterInstall);
        }

        return stats;

    } catch (...) {
        failed_ = true;
        throw;
    }
}

GarbageCollectionStats LSMStore::collect_garbage() {
    std::lock_guard<std::mutex> lock(mutex_);
    ensure_healthy();

    GarbageCollectionStats stats;

    const auto manifest = load_manifest(directory_);

    if (!manifest || manifest->covered_through == 0) {
        return stats;
    }

    if (manifest->covered_through >= generation_) {
        throw std::runtime_error(
            "Unsafe garbage collection generation"
        );
    }

    std::unordered_set<std::string> protected_names;

    for (const auto& path : active_tables_) {
        protected_names.insert(
            path.filename().string()
        );
    }

    protected_names.insert(
        segment_name(generation_, ".wal")
    );

    for (const auto& name : manifest->tables) {
        if (!protected_names.contains(name)) {
            throw std::runtime_error(
                "Manifest does not match active tables"
            );
        }
    }

    auto parse_id = [](
        std::string_view text,
        std::uint64_t& id
    ) {
        if (text.empty()) {
            return false;
        }

        const auto result = std::from_chars(
            text.data(),
            text.data() + text.size(),
            id
        );

        return result.ec == std::errc{} &&
            result.ptr == text.data() + text.size() &&
            std::to_string(id) == text;
    };

    std::vector<std::filesystem::path> obsolete;

    for (const auto& item :
        std::filesystem::directory_iterator(directory_)) {

        const auto name = item.path().filename().string();
        const auto extension = item.path().extension().string();

        if (protected_names.contains(name)) {
            continue;
        }

        if (!std::filesystem::is_regular_file(
            item.symlink_status()
        )) {
            continue;
        }

        std::uint64_t id = 0;

        if (name.starts_with("segment-") &&
            (extension == ".wal" || extension == ".sst")) {

            const auto digits = name.substr(
                8,
                name.size() - 8 - extension.size()
            );

            if (parse_id(digits, id) &&
                id > 0 &&
                id <= manifest->covered_through) {

                obsolete.push_back(item.path());
            }

        } else if (name.starts_with("compacted-") &&
                   extension == ".sst") {

            const auto stem =
                item.path().stem().string().substr(10);

            const auto separator = stem.find('-');

            if (separator == std::string::npos) {
                continue;
            }

            std::uint64_t attempt = 0;

            if (parse_id(stem.substr(0, separator), id) &&
                parse_id(stem.substr(separator + 1), attempt) &&
                id > 0 &&
                id <= manifest->covered_through) {

                obsolete.push_back(item.path());
            }
        }
    }

    // Ensure the committed manifest is durable before deletion.
    sync_directory(directory_);

    try {
        for (const auto& path : obsolete) {
            const auto bytes =
                std::filesystem::file_size(path);

            if (std::filesystem::remove(path)) {
                ++stats.files_removed;
                stats.bytes_reclaimed += bytes;
            }
        }

        sync_directory(directory_);

    } catch (...) {
        failed_ = true;
        throw;
    }

    return stats;
}
