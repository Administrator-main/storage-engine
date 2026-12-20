#include "wal_frame.hpp"
#include "wal_format.hpp"
#include "crc32.hpp"

#include <array>
#include <cstdint>
#include <istream>
#include <stdexcept>

namespace {

constexpr std::uint32_t MAX_PAYLOAD_SIZE =
    32u * 1024u * 1024u + 9u;

constexpr std::uint32_t MIN_PAYLOAD_SIZE = 9u;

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
    std::uint32_t result = 0;

    for (unsigned int i = 0; i < 4; ++i) {
        result |=
            static_cast<std::uint32_t>(
                static_cast<unsigned char>(bytes[i])
            ) << (8 * i);
    }

    return result;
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
                "Incomplete WAL frame"
            );
        }

        throw std::runtime_error(
            "WAL frame I/O error"
        );
    }
}

void validate_size(std::uint32_t size) {
    if (size < MIN_PAYLOAD_SIZE ||
        size > MAX_PAYLOAD_SIZE) {
        throw std::runtime_error(
            "Invalid WAL payload size"
        );
    }
}

}

std::string encode_wal_frame(
    std::string_view payload
) {
    if (payload.size() > MAX_PAYLOAD_SIZE ||
        payload.size() < MIN_PAYLOAD_SIZE) {
        throw std::runtime_error(
            "Invalid WAL payload size"
        );
    }

    std::string output;

    output.reserve(payload.size() + 12);

    append_u32(
        output,
        static_cast<std::uint32_t>(
            payload.size()
        )
    );

    const auto length_crc = crc32(output);

    append_u32(output, length_crc);

    output.append(payload);

    append_u32(output, crc32(payload));

    return output;
}

std::optional<std::string> read_wal_frame(
    std::istream& input
) {
    const int first = input.peek();

    if (first == std::char_traits<char>::eof()) {
        if (input.eof() && !input.bad()) {
            return std::nullopt;
        }

        throw std::runtime_error(
            "WAL frame read failed"
        );
    }

    std::array<char, 8> header{};

    read_exact(
        input,
        header.data(),
        header.size()
    );

    const auto length =
        decode_u32(header.data());

    const auto stored_length_crc =
        decode_u32(header.data() + 4);

    const auto actual_length_crc =
        crc32(std::string_view(header.data(), 4));

    if (stored_length_crc != actual_length_crc) {
        throw std::runtime_error(
            "WAL length checksum mismatch"
        );
    }

    validate_size(length);

    std::string payload(length, '\0');

    read_exact(
        input,
        payload.data(),
        payload.size()
    );

    std::array<char, 4> checksum{};

    read_exact(
        input,
        checksum.data(),
        checksum.size()
    );

    if (decode_u32(checksum.data()) !=
        crc32(payload)) {
        throw std::runtime_error(
            "WAL payload checksum mismatch"
        );
    }

    return payload;
}
