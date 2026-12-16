#include "wal_format.hpp"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <cstdint>

int main(int argc, char* argv[]) {
    if (argc != 2) {
        std::cerr << "Usage: wal_inspector PATH\n";
        return 1;
    }

    try {
        const std::filesystem::path path(argv[1]);

        if (!std::filesystem::is_regular_file(path)) {
            throw std::runtime_error(
                "Not a regular WAL file"
            );
        }

        const auto file_size =
            std::filesystem::file_size(path);

        std::ifstream input(
            path,
            std::ios::binary
        );

        if (!input) {
            throw std::runtime_error(
                "Cannot open WAL"
            );
        }

        const auto version = validate_wal_header(input);

        std::uintmax_t last_valid_offset = 8;
        std::size_t record_count = 0;

        std::cout
            << "File size: "
            << file_size << '\n';

        while (true) {
            try {
                const auto record =
                    read_wal_record(input, version);

                if (!record) {
                    std::cout << "Status: CLEAN\n";
                    break;
                }

                const auto position = input.tellg();

                if (position == std::streampos(-1)) {
                    throw std::runtime_error(
                        "Cannot determine WAL offset"
                    );
                }

                last_valid_offset =
                    static_cast<std::uintmax_t>(
                        static_cast<std::streamoff>(
                            position
                        )
                    );

                ++record_count;

                std::cout
                    << "Record " << record_count
                    << " verified, end offset: "
                    << last_valid_offset << '\n';

            } catch (const TruncatedWALRecord&) {
                std::cout
                    << "Status: INCOMPLETE_TAIL\n"
                    << "Valid records: "
                    << record_count << '\n'
                    << "Last valid offset: "
                    << last_valid_offset << '\n'
                    << "Unverified bytes: "
                    << file_size - last_valid_offset
                    << '\n'
                    << "File unchanged\n";

                return 2;
            }
        }

        std::cout
            << "Valid records: "
            << record_count << '\n'
            << "Last valid offset: "
            << last_valid_offset << '\n';

        return 0;

    } catch (const std::exception& error) {
        std::cerr
            << "Status: REJECTED\n"
            << error.what() << '\n';

        return 1;
    }
}
