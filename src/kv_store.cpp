#include "kv_store.hpp"

void KVStore::put(
    const std::string& key,
    const std::string& value
) {
    data_[key] = value;
}

std::optional<std::string> KVStore::get(
    const std::string& key
) const {
    const auto it = data_.find(key);

    if (it == data_.end()) {
        return std::nullopt;
    }

    return it->second;
}

bool KVStore::erase(
    const std::string& key
) {
    return data_.erase(key) > 0;
}

std::size_t KVStore::size() const {
    return data_.size();
}
