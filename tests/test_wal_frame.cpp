#include "wal_frame.hpp"
#include "wal_format.hpp"

#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>

void check(bool condition, const std::string& name) {
    if (!condition) {
        throw std::runtime_error(name);
    }

    std::cout << "[PASS] " << name << '\n';
}

std::optional<std::string> decode(
    const std::string& bytes
) {
    std::istringstream input(
        bytes,
        std::ios::in | std::ios::binary
    );

    return read_wal_frame(input);
}

std::string classify(const std::string& bytes) {
    try {
        decode(bytes);
        return "CLEAN";

    } catch (const TruncatedWALRecord&) {
        return "TRUNCATED";

    } catch (const std::exception& error) {
        return error.what();
    }
}

int main() {
    try {
        const std::string payload = "hello WAL";
        const auto frame = encode_wal_frame(payload);

        check(
            decode(frame) ==
                std::optional<std::string>{payload},
            "Frame round trip"
        );

        check(
            frame.size() == payload.size() + 12,
            "Frame overhead"
        );

        check(
            !decode("").has_value(),
            "Clean EOF"
        );

        auto damaged_length = frame;
        damaged_length[0] ^= 0x80;

        check(
            classify(damaged_length) ==
                "WAL length checksum mismatch",
            "Length corruption rejected"
        );

        auto damaged_header_crc = frame;
        damaged_header_crc[4] ^= 1;

        check(
            classify(damaged_header_crc) ==
                "WAL length checksum mismatch",
            "Length checksum corruption rejected"
        );

        auto damaged_payload = frame;
        damaged_payload[8] ^= 1;

        check(
            classify(damaged_payload) ==
                "WAL payload checksum mismatch",
            "Payload corruption rejected"
        );

        auto damaged_crc = frame;
        damaged_crc.back() ^= 1;

        check(
            classify(damaged_crc) ==
                "WAL payload checksum mismatch",
            "Payload checksum corruption rejected"
        );

        check(
            classify(frame.substr(0, 5)) ==
                "TRUNCATED",
            "Incomplete frame header"
        );

        check(
            classify(frame.substr(0, 10)) ==
                "TRUNCATED",
            "Incomplete payload"
        );

        check(
            classify(frame.substr(0, frame.size() - 1)) ==
                "TRUNCATED",
            "Incomplete payload checksum"
        );

        // Sequential frame decoding
        const auto first =
            encode_wal_frame("first WAL");

        const auto second =
            encode_wal_frame("second WAL");

        std::istringstream input(first + second);

        const auto record1 = read_wal_frame(input);
        const auto record2 = read_wal_frame(input);
        const auto record3 = read_wal_frame(input);

        check(
            record1 ==
                std::optional<std::string>{"first WAL"} &&
            record2 ==
                std::optional<std::string>{"second WAL"} &&
            !record3.has_value(),
            "Multiple consecutive frames"
        );

        std::cout
            << "All 11 WAL frame checks passed.\n";

        return 0;

    } catch (const std::exception& error) {
        std::cerr << "[FAIL] " << error.what() << '\n';
        return 1;
    }
}
