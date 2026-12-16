#include "flush.hpp"
#include "sstable.hpp"

#include <fcntl.h>
#include <unistd.h>

#include <cerrno>
#include <cstdlib>
#include <fstream>
#include <utility>
#include <stdexcept>
#include <system_error>

namespace {

void sync_fd(int fd) {
    int result;

    do {
        result = ::fsync(fd);
    } while (result == -1 && errno == EINTR);

    if (result == -1) {
        throw std::system_error(
            errno,
            std::generic_category(),
            "SSTable sync failed"
        );
    }
}

}

void publish_sstable(
    std::vector<SSTableEntry> entries,
    const std::filesystem::path& destination,
    const FlushHook& hook
) {
    const auto parent =
        destination.parent_path().empty()
        ? std::filesystem::path(".")
        : destination.parent_path();

    auto temporary = (
        parent / ".sstable-XXXXXX"
    ).string();

    const int fd = ::mkstemp(temporary.data());

    if (fd == -1) {
        throw std::system_error(
            errno,
            std::generic_category(),
            "Cannot create temporary SSTable"
        );
    }

    int directory_fd = -1;

    try {
        {
            std::ofstream output(
                temporary,
                std::ios::binary | std::ios::trunc
            );

            if (!output) {
                throw std::runtime_error(
                    "Cannot open temporary SSTable"
                );
            }

            write_sstable(output, std::move(entries));

            output.close();

            if (!output) {
                throw std::runtime_error(
                    "Cannot finish SSTable write"
                );
            }
        }

        sync_fd(fd);

        directory_fd = ::open(
            parent.c_str(),
            O_RDONLY | O_DIRECTORY | O_CLOEXEC
        );

        if (directory_fd == -1) {
            throw std::system_error(
                errno,
                std::generic_category(),
                "Cannot open SSTable directory"
            );
        }

        if (hook) {
            hook(FlushStage::BeforePublish);
        }

        if (::link(
            temporary.c_str(),
            destination.c_str()
        ) == -1) {
            throw std::system_error(
                errno,
                std::generic_category(),
                "Cannot publish SSTable"
            );
        }

        if (hook) {
            hook(FlushStage::AfterPublish);
        }

        if (::unlink(temporary.c_str()) == -1) {
            throw std::system_error(
                errno,
                std::generic_category(),
                "Cannot remove temporary SSTable"
            );
        }

        sync_fd(directory_fd);

        if (hook) {
            hook(FlushStage::AfterDirectorySync);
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

void flush_memtable(
    const MemTable& table,
    const std::filesystem::path& destination,
    const FlushHook& hook
) {
    publish_sstable(
        table.snapshot(),
        destination,
        hook
    );
}
