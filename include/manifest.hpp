#pragma once

#include <filesystem>
#include <cstdint>
#include <string>
#include <vector>
#include <optional>
#include <functional>

enum class ManifestStage {
    BeforeRename,
    AfterRename,
    AfterDirectorySync
};

using ManifestHook = std::function<void(ManifestStage)>;

struct Manifest {
    std::uint64_t covered_through = 0;

    std::vector<std::string> tables;

    bool operator==(const Manifest&) const = default;
};

void save_manifest(
    const std::filesystem::path& directory,
    const Manifest& manifest,
    const ManifestHook& hook = {}
);

std::optional<Manifest> load_manifest(
    const std::filesystem::path& directory
);
