#include "persistent_kv_store.hpp"
#include "wal_recovery.hpp"

#include <stdexcept>

PersistentKVStore::PersistentKVStore(
    const std::string& path
)
    : wal_(path, WALRecoveryPolicy::RepairIncompleteTail),
      store_(recover_wal(path)) {
}

void PersistentKVStore::ensure_healthy() const {
    if (failed_) {
        throw std::runtime_error(
            "Store is in a failed state; restart required"
        );
    }
}

void PersistentKVStore::put(
    const std::string& key,
    const std::string& value
) {
    ensure_healthy();

    try {
        wal_.append_put(key, value);
        store_.put(key, value);
    } catch (...) {
        failed_ = true;
        throw;
    }
}

std::optional<std::string> PersistentKVStore::get(
    const std::string& key
) const {
    ensure_healthy();

    return store_.get(key);
}

bool PersistentKVStore::erase(
    const std::string& key
) {
    ensure_healthy();

    if (!store_.get(key).has_value()) {
        return false;
    }

    try {
        wal_.append_delete(key);
        return store_.erase(key);
    } catch (...) {
        failed_ = true;
        throw;
    }
}

std::size_t PersistentKVStore::size() const {
    ensure_healthy();

    return store_.size();
}
