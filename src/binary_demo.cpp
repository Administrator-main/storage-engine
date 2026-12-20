#include "binary_record.hpp"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>

int main(int argc, char* argv[]) {
    try {
        if (argc != 2) {
            std::cerr << "Usage: binary_demo write|read\n";
            return 1;
        }

        const std::string mode = argv[1];
        const std::string path = "data/records.bin";

        if (mode == "write") {
            std::filesystem::create_directories("data");

            std::ofstream output(
                path,
                std::ios::binary | std::ios::trunc
            );

            if (!output) {
                throw std::runtime_error(
                    "Cannot open output file"
                );
            }

            write_record(output, {"language", "C++20"});
            write_record(output, {"project", "StorageCore"});
            write_record(output, {"empty", ""});

            output.close();

            if (!output) {
                throw std::runtime_error("File close failed");
            }

            std::cout << "3 records written\n";

            std::cout << "File size: "
                      << std::filesystem::file_size(path)
                      << " bytes\n";

        } else if (mode == "read") {
            std::ifstream input(
                path,
                std::ios::binary
            );

            if (!input) {
                throw std::runtime_error(
                    "Cannot open input file"
                );
            }

            while (const auto record = read_record(input)) {
                std::cout << record->key
                          << " = "
                          << record->value
                          << '\n';
            }

        } else {
            throw std::runtime_error("Unknown mode");
        }

        return 0;

    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
