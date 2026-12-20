#include "wal_format.hpp"
#include "wal_frame.hpp"
#include "binary_record.hpp"
#include "crc32.hpp"

#include <array>
#include <cstdint>
#include <istream>
#include <sstream>
#include <stdexcept>

namespace {

constexpr std::uint32_t MAX_FIELD_SIZE =
    16 * 1024 * 1024;

void append_u32(
    std::string& output,
    std::uint32_t value
) {
    for (unsigned int i = 0; i < 4; ++i) {
        output.push_back(
            static_cast<char>(
                (value >> (8 * i)) & 0xFFu
            )
        );
    }
}

std::uint32_t decode_u32(const char* bytes) {
    std::uint32_t value = 0;

    for (unsigned int i = 0; i < 4; ++i) {
        value |=
            static_cast<std::uint32_t>(
                static_cast<unsigned char>(bytes[i])
            ) << (8 * i);
    }

    return value;
}

void read_exact(
    std::istream& input,
    char* destination,
    std::size_t size
) {
    input.read(
        destination,
        static_cast<std::streamsize>(size)
    );

    if (!input) {
        if (input.eof() && !input.bad()) {
            throw TruncatedWALRecord(
                "Incomplete WAL record"
            );
        }

        throw std::runtime_error(
            "WAL I/O error"
        );
    }
}

}

std::string wal_header(std::uint32_t version) {
    if (version != 2 && version != 3) {
        throw std::runtime_error("Unsupported WAL version");
    }
    std::string header = "SCWL";

    append_u32(header, version);

    return header;
}

std::uint32_t validate_wal_header(std::istream& input) {
    std::array<char, 8> header{};

    read_exact(
        input,
        header.data(),
        header.size()
    );

    const auto version = decode_u32(header.data() + 4);

    if (std::string(header.data(), 4) != "SCWL" ||
        (version != 2 && version != 3)) {
        throw std::runtime_error(
            "Unsupported WAL format or version"
        );
    }

    return version;
}

std::string encode_wal_record(
    const WALRecord& record,
    std::uint32_t version
) {
    if (record.operation != WALOperation::Put &&
        record.operation != WALOperation::Delete) {
        throw std::runtime_error("Invalid WAL operation");
    }

    if (record.operation == WALOperation::Delete &&
        !record.value.empty()) {
        throw std::runtime_error("Invalid DELETE record");
    }

    std::ostringstream output(
        std::ios::out | std::ios::binary
    );

    output.put(
        static_cast<char>(record.operation)
    );

    write_record(
        output,
        {record.key, record.value}
    );

    auto bytes = output.str();

    if (version == 3) {
        return encode_wal_frame(bytes);
    }

    if (version != 2) {
        throw std::runtime_error("Unsupported WAL version");
    }

    append_u32(bytes, crc32(bytes));

    return bytes;
}

std::optional<WALRecord> read_wal_record(
    std::istream& input,
    std::uint32_t version
) {
    if (version == 3) {
        const auto payload = read_wal_frame(input);

        if (!payload) {
            return std::nullopt;
        }

        if (payload->size() < 9) {
            throw std::runtime_error("Invalid WAL payload size");
        }

        const auto operation =
            static_cast<unsigned char>((*payload)[0]);

        const auto key_size =
            decode_u32(payload->data() + 1);

        const auto value_size =
            decode_u32(payload->data() + 5);

        if (key_size > MAX_FIELD_SIZE ||
            value_size > MAX_FIELD_SIZE ||
            payload->size() !=
                9 + static_cast<std::size_t>(key_size) +
                static_cast<std::size_t>(value_size)) {
            throw std::runtime_error("Invalid WAL payload lengths");
        }

        if (operation != static_cast<int>(WALOperation::Put) &&
            operation != static_cast<int>(WALOperation::Delete)) {
            throw std::runtime_error("Invalid WAL operation");
        }

        WALRecord record{
            static_cast<WALOperation>(operation),
            payload->substr(9, key_size),
            payload->substr(9 + key_size, value_size)
        };

        if (record.operation == WALOperation::Delete &&
            !record.value.empty()) {
            throw std::runtime_error("Invalid DELETE record");
        }

        return record;
    }

    if (version != 2) {
        throw std::runtime_error("Unsupported WAL version");
    }

    const int operation = input.get();

    if (operation == std::char_traits<char>::eof()) {
        if (input.eof() && !input.bad()) {
            return std::nullopt;
        }

        throw std::runtime_error("WAL read failed");
    }

    std::array<char, 8> lengths{};

    read_exact(
        input,
        lengths.data(),
        lengths.size()
    );

    const auto key_size =
        decode_u32(lengths.data());

    const auto value_size =
        decode_u32(lengths.data() + 4);

    if (key_size > MAX_FIELD_SIZE ||
        value_size > MAX_FIELD_SIZE) {
        throw std::runtime_error(
            "Invalid WAL field size"
        );
    }

    std::string payload;

    payload.push_back(
        static_cast<char>(operation)
    );

    payload.append(
        lengths.data(),
        lengths.size()
    );

    const auto data_size =
        static_cast<std::size_t>(key_size) +
        static_cast<std::size_t>(value_size);

    payload.resize(9 + data_size);

    read_exact(
        input,
        payload.data() + 9,
        data_size
    );

    std::array<char, 4> checksum_bytes{};

    read_exact(
        input,
        checksum_bytes.data(),
        checksum_bytes.size()
    );

    const auto stored_crc =
        decode_u32(checksum_bytes.data());

    const auto calculated_crc =
        crc32(payload);

    if (stored_crc != calculated_crc) {
        throw std::runtime_error(
            "WAL checksum mismatch"
        );
    }

    if (operation != static_cast<int>(WALOperation::Put) &&
        operation != static_cast<int>(WALOperation::Delete)) {
        throw std::runtime_error(
            "Invalid WAL operation"
        );
    }

    WALRecord record{
        static_cast<WALOperation>(operation),
        payload.substr(9, key_size),
        payload.substr(9 + key_size, value_size)
    };

    if (record.operation == WALOperation::Delete &&
        !record.value.empty()) {
        throw std::runtime_error(
            "Invalid DELETE record"
        );
    }

    return record;
}
