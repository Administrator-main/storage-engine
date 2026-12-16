#include "wal.hpp"
#include "wal_format.hpp"

#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#include <cerrno>
#include <fstream>
#include <stdexcept>
#include <system_error>

WriteAheadLog::WriteAheadLog(
    const std::string& path
) {
    do {
        fd_ = ::open(
            path.c_str(),
            O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC,
            0644
        );
    } while (fd_ == -1 && errno == EINTR);

    if (fd_ == -1) {
        throw std::system_error(
            errno,
            std::generic_category(),
            "Cannot open WAL"
        );
    }

    try {
        struct stat info{};

        if (::fstat(fd_, &info) == -1) {
            throw std::system_error(
                errno,
                std::generic_category(),
                "Cannot inspect WAL"
            );
        }

        if (!S_ISREG(info.st_mode)) {
            throw std::runtime_error(
                "WAL must be a regular file"
            );
        }

        if (info.st_size == 0) {
            write_all(wal_header(wal_version_));
            sync();
        } else {
            std::ifstream input(
                path,
                std::ios::binary
            );

            if (!input) {
                throw std::runtime_error(
                    "Cannot validate existing WAL"
                );
            }

            wal_version_ = validate_wal_header(input);

            while (read_wal_record(input, wal_version_)) {
            }
        }

    } catch (...) {
        ::close(fd_);
        fd_ = -1;
        throw;
    }
}

WriteAheadLog::~WriteAheadLog() {
    if (fd_ != -1) {
        ::close(fd_);
    }
}

void WriteAheadLog::write_all(
    const std::string& data
) {
    std::size_t offset = 0;

    while (offset < data.size()) {
        const auto written = ::write(
            fd_,
            data.data() + offset,
            data.size() - offset
        );

        if (written < 0) {
            if (errno == EINTR) {
                continue;
            }

            throw std::system_error(
                errno,
                std::generic_category(),
                "WAL write failed"
            );
        }

        if (written == 0) {
            throw std::runtime_error(
                "WAL write made no progress"
            );
        }

        offset += static_cast<std::size_t>(written);
    }
}

void WriteAheadLog::sync() {
    int result;

    do {
        result = ::fsync(fd_);
    } while (result == -1 && errno == EINTR);

    if (result == -1) {
        throw std::system_error(
            errno,
            std::generic_category(),
            "WAL sync failed"
        );
    }
}

void WriteAheadLog::append(
    WALOperation operation,
    const std::string& key,
    const std::string& value
) {
    if (failed_) {
        throw std::runtime_error(
            "WAL is in a failed state"
        );
    }

    const auto bytes = encode_wal_record(
        {operation, key, value}, wal_version_
    );

    try {
        write_all(bytes);
        sync();
    } catch (...) {
        failed_ = true;
        throw;
    }
}

void WriteAheadLog::append_put(
    const std::string& key,
    const std::string& value
) {
    append(WALOperation::Put, key, value);
}

void WriteAheadLog::append_delete(
    const std::string& key
) {
    append(WALOperation::Delete, key, "");
}
