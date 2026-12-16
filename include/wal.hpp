#pragma once

#include <string>
#include <cstdint>

enum class WALOperation : std::uint8_t {
    Put = 1,
    Delete = 2
};

class WriteAheadLog {
private:
    unsigned int wal_version_ = 3;

private:
    int fd_ = -1;
    bool failed_ = false;

    void append(
        WALOperation operation,
        const std::string& key,
        const std::string& value
    );

    void write_all(const std::string& data);

    void sync();

public:
    explicit WriteAheadLog(const std::string& path);

    ~WriteAheadLog();

    WriteAheadLog(const WriteAheadLog&) = delete;

    WriteAheadLog& operator=(
        const WriteAheadLog&
    ) = delete;

    void append_put(
        const std::string& key,
        const std::string& value
    );

    void append_delete(const std::string& key);
};
