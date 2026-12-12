#pragma once

#include "kv_store.hpp"
#include <string>

KVStore recover_wal(const std::string& path);
