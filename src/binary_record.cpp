#include "binary_record.hpp"

#include <array>
#include <cstdint>
#include <stdexcept>

namespace {

constexpr std::uint32_t MAX_FIELD_SIZE =
    16 * 1024 * 1024;

void write_u32(
    std::ostream& output,
    std::uint32_t value
) {
    std::array<unsigned char, 4> bytes{};

    for (unsigned int i = 0; i < 4; ++i) {
        bytes[i] = static_cast<unsigned char>(
            (value >> (8 * i)) & 0xFF
        );
    }

    output.write(
        reinterpret_cast<const char*>(bytes.data()),
        bytes.size()
    );

    if (!output) {
        throw std::runtime_error("Integer write failed");
    }
}

std::uint32_t read_u32(std::istream& input) {
    std::array<unsigned char, 4> bytes{};

    input.read(
        reinterpret_cast<char*>(bytes.data()),
        bytes.size()
    );

    if (!input) {
        throw std::runtime_error("Truncated integer");
    }

    std::uint32_t value = 0;

    for (unsigned int i = 0; i < 4; ++i) {
        value |=
            static_cast<std::uint32_t>(bytes[i])
            << (8 * i);
    }

    return value;
}

}

void write_record(
    std::ostream& output,
    const BinaryRecord& record
) {
    if (record.key.size() > MAX_FIELD_SIZE ||
        record.value.size() > MAX_FIELD_SIZE) {
        throw std::length_error("Record field too large");
    }

    write_u32(
        output,
        static_cast<std::uint32_t>(record.key.size())
    );

    write_u32(
        output,
        static_cast<std::uint32_t>(record.value.size())
    );

    output.write(
        record.key.data(),
        record.key.size()
    );

    output.write(
        record.value.data(),
        record.value.size()
    );

    if (!output) {
        throw std::runtime_error("Record write failed");
    }
}

std::optional<BinaryRecord> read_record(
    std::istream& input
) {
    if (input.peek() == std::char_traits<char>::eof()) {
        if (input.eof() && !input.bad()) {
            return std::nullopt;
        }

        throw std::runtime_error("Record read failed");
    }

    const auto key_size = read_u32(input);
    const auto value_size = read_u32(input);

    if (key_size > MAX_FIELD_SIZE ||
        value_size > MAX_FIELD_SIZE) {
        throw std::runtime_error("Invalid record size");
    }

    BinaryRecord record;

    record.key.resize(key_size);
    record.value.resize(value_size);

    input.read(
        record.key.data(),
        key_size
    );

    if (!input) {
        throw std::runtime_error("Truncated key");
    }

    input.read(
        record.value.data(),
        value_size
    );

    if (!input) {
        throw std::runtime_error("Truncated value");
    }

    return record;
}
