#include "crc32.hpp"

#include <iostream>
#include <stdexcept>
#include <string>

void check(bool condition, const std::string& message) {
    if (!condition) {
        throw std::runtime_error(message);
    }

    std::cout << "[PASS] " << message << '\n';
}

int main() {
    try {
        check(
            crc32("") == 0x00000000u,
            "Empty input"
        );

        check(
            crc32("123456789") == 0xCBF43926u,
            "Standard CRC32 test vector"
        );

        check(
            crc32("abc") == 0x352441C2u,
            "Known checksum"
        );

        check(
            crc32("999") != crc32("998"),
            "Single-bit corruption detected"
        );

        const std::string binary("A\0B", 3);

        check(
            crc32(binary) != crc32("A"),
            "Embedded null byte"
        );

        const std::string large(1000000, 'A');
        auto corrupted = large;
        corrupted[500000] ^= 1;

        check(
            crc32(large) != crc32(corrupted),
            "Large payload corruption detected"
        );

        std::cout << "All 6 CRC32 checks passed.\n";

        return 0;

    } catch (const std::exception& error) {
        std::cerr << "[FAIL] " << error.what() << '\n';
        return 1;
    }
}
