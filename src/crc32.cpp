#include "crc32.hpp"

std::uint32_t crc32(std::string_view data) {
    constexpr std::uint32_t POLYNOMIAL =
        0xEDB88320u;

    std::uint32_t crc = 0xFFFFFFFFu;

    for (unsigned char byte : data) {
        crc ^= byte;

        for (int bit = 0; bit < 8; ++bit) {
            if (crc & 1u) {
                crc = (crc >> 1) ^ POLYNOMIAL;
            } else {
                crc >>= 1;
            }
        }
    }

    return crc ^ 0xFFFFFFFFu;
}
