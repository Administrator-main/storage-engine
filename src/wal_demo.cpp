#include "wal.hpp"

#include <filesystem>
#include <iostream>

int main() {
    try {
        std::filesystem::create_directories("data");

        const std::string path = "data/demo.wal";

        if (std::filesystem::exists(path)) {
            std::cerr << "Demo WAL already exists.\n";
            return 1;
        }

        WriteAheadLog wal(path);

        wal.append_put("name", "Shuhei");
        wal.append_put("language", "C++20");
        wal.append_put("language", "Rust");
        wal.append_delete("name");
        wal.append_put("project", "StorageCore");

        std::cout << "5 WAL operations written\n";

        std::cout << "WAL size: "
                  << std::filesystem::file_size(path)
                  << " bytes\n";

        return 0;

    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
