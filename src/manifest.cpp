#include "manifest.hpp"
#include "crc32.hpp"

#include <fcntl.h>
#include <unistd.h>

#include <cerrno>
#include <cstdlib>
#include <cstdio>
#include <fstream>
#include <stdexcept>
#include <string_view>
#include <system_error>
#include <unordered_set>

namespace {

constexpr std::size_t MAX_TABLES = 10000;
constexpr std::size_t MAX_NAME = 255;
constexpr std::size_t MAX_FILE_SIZE = 3 * 1024 * 1024;

void append_integer(
    std::string& output,
    std::uint64_t value,
    unsigned int width
) {
    for (unsigned int i = 0; i < width; ++i) {
        output.push_back(
            static_cast<char>(
                (value >> (8 * i)) & 0xFFu
            )
        );
    }
}

std::uint64_t read_integer(
    std::string_view& input,
    unsigned int width
) {
    if (input.size() < width) {
        throw std::runtime_error(
            "Incomplete manifest field"
        );
    }

    std::uint64_t result = 0;

    for (unsigned int i = 0; i < width; ++i) {
        result |=
            static_cast<std::uint64_t>(
                static_cast<unsigned char>(input[i])
            ) << (8 * i);
    }

    input.remove_prefix(width);

    return result;
}

void validate_manifest(const Manifest& manifest) {
    if (manifest.tables.size() > MAX_TABLES) {
        throw std::runtime_error(
            "Too many manifest tables"
        );
    }

    if ((manifest.covered_through == 0) !=
        manifest.tables.empty()) {
        throw std::runtime_error(
            "Invalid manifest generation"
        );
    }

    std::unordered_set<std::string> names;

    for (const auto& name : manifest.tables) {
        if (name.empty() ||
            name.size() > MAX_NAME ||
            !name.ends_with(".sst") ||
            name.find_first_not_of(
                "abcdefghijklmnopqrstuvwxyz"
                "ABCDEFGHIJKLMNOPQRSTUVWXYZ"
                "0123456789-_."
            ) != std::string::npos) {

            throw std::runtime_error(
                "Invalid SSTable filename"
            );
        }

        if (!names.insert(name).second) {
            throw std::runtime_error(
                "Duplicate manifest table"
            );
        }
    }
}

std::string encode_manifest(const Manifest& manifest) {
    validate_manifest(manifest);

    std::string output = "SCMF";

    append_integer(output, 1, 4);

    append_integer(
        output,
        manifest.covered_through,
        8
    );

    append_integer(
        output,
        manifest.tables.size(),
        4
    );

    for (const auto& name : manifest.tables) {
        append_integer(output, name.size(), 4);
        output.append(name);
    }

    append_integer(output, crc32(output), 4);

    return output;
}

void sync_fd(int fd) {
    int result;

    do {
        result = ::fsync(fd);
    } while (result == -1 && errno == EINTR);

    if (result == -1) {
        throw std::system_error(
            errno,
            std::generic_category(),
            "Manifest sync failed"
        );
    }
}

}

void save_manifest(
    const std::filesystem::path& directory,
    const Manifest& manifest,
    const ManifestHook& hook
) {
    const auto bytes = encode_manifest(manifest);

    const auto destination = directory / "MANIFEST";

    auto temporary = (
        directory / ".manifest-XXXXXX"
    ).string();

    const int fd = ::mkstemp(temporary.data());

    if (fd == -1) {
        throw std::system_error(
            errno,
            std::generic_category(),
            "Cannot create temporary manifest"
        );
    }

    int directory_fd = -1;

    try {
        std::size_t offset = 0;

        while (offset < bytes.size()) {
            const auto result = ::write(
                fd,
                bytes.data() + offset,
                bytes.size() - offset
            );

            if (result < 0 && errno == EINTR) {
                continue;
            }

            if (result <= 0) {
                throw std::runtime_error(
                    "Manifest write failed"
                );
            }

            offset += static_cast<std::size_t>(result);
        }

        sync_fd(fd);

        directory_fd = ::open(
            directory.c_str(),
            O_RDONLY | O_DIRECTORY | O_CLOEXEC
        );

        if (directory_fd == -1) {
            throw std::runtime_error(
                "Cannot open manifest directory"
            );
        }

        if (hook) {
            hook(ManifestStage::BeforeRename);
        }

        if (::rename(
            temporary.c_str(),
            destination.c_str()
        ) == -1) {
            throw std::system_error(
                errno,
                std::generic_category(),
                "Manifest publication failed"
            );
        }

        if (hook) {
            hook(ManifestStage::AfterRename);
        }

        sync_fd(directory_fd);

        if (hook) {
            hook(ManifestStage::AfterDirectorySync);
        }

        ::close(directory_fd);
        ::close(fd);

    } catch (...) {
        if (directory_fd != -1) {
            ::close(directory_fd);
        }

        ::close(fd);
        ::unlink(temporary.c_str());

        throw;
    }
}

std::optional<Manifest> load_manifest(
    const std::filesystem::path& directory
) {
    const auto path = directory / "MANIFEST";

    if (!std::filesystem::exists(path)) {
        return std::nullopt;
    }

    const auto size = std::filesystem::file_size(path);

    if (size < 24 || size > MAX_FILE_SIZE) {
        throw std::runtime_error(
            "Invalid manifest size"
        );
    }

    std::ifstream input(path, std::ios::binary);

    if (!input) {
        throw std::runtime_error(
            "Cannot open manifest"
        );
    }

    std::string bytes(
        static_cast<std::size_t>(size),
        '\0'
    );

    input.read(bytes.data(), bytes.size());

    if (!input ||
        input.peek() != std::char_traits<char>::eof() ||
        input.bad()) {
        throw std::runtime_error(
            "Manifest read failed"
        );
    }

    std::string_view body(
        bytes.data(),
        bytes.size() - 4
    );

    std::string_view checksum(
        bytes.data() + bytes.size() - 4,
        4
    );

    if (read_integer(checksum, 4) != crc32(body)) {
        throw std::runtime_error(
            "Manifest checksum mismatch"
        );
    }

    if (!body.starts_with("SCMF")) {
        throw std::runtime_error(
            "Invalid manifest magic"
        );
    }

    body.remove_prefix(4);

    if (read_integer(body, 4) != 1) {
        throw std::runtime_error(
            "Unsupported manifest version"
        );
    }

    Manifest manifest;

    manifest.covered_through =
        read_integer(body, 8);

    const auto count = read_integer(body, 4);

    if (count > MAX_TABLES) {
        throw std::runtime_error(
            "Invalid manifest table count"
        );
    }

    for (std::uint64_t i = 0; i < count; ++i) {
        const auto length = read_integer(body, 4);

        if (length > MAX_NAME ||
            length > body.size()) {
            throw std::runtime_error(
                "Invalid manifest name length"
            );
        }

        manifest.tables.emplace_back(
            body.substr(0, length)
        );

        body.remove_prefix(length);
    }

    if (!body.empty()) {
        throw std::runtime_error(
            "Unexpected manifest trailing data"
        );
    }

    validate_manifest(manifest);

    return manifest;
}
