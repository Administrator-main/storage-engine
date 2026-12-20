#include "compaction.hpp"
#include "sstable.hpp"
#include "flush.hpp"

#include <fstream>
#include <queue>
#include <stdexcept>
#include <utility>

namespace {

struct Cursor {
    std::size_t table;
    std::size_t position;
};

}

CompactionStats compact_sstables(
    const std::vector<std::filesystem::path>& inputs,
    const std::filesystem::path& output
) {
    if (inputs.empty()) {
        throw std::runtime_error(
            "Compaction requires input SSTables"
        );
    }

    CompactionStats stats;

    std::vector<
        std::vector<SSTableEntry>
    > tables;

    for (const auto& path : inputs) {
        std::ifstream input(
            path,
            std::ios::binary
        );

        if (!input) {
            throw std::runtime_error(
                "Cannot open compaction input"
            );
        }

        auto entries = read_sstable(input);

        stats.input_entries += entries.size();

        tables.push_back(std::move(entries));
    }

    auto compare = [&tables](
        const Cursor& a,
        const Cursor& b
    ) {
        return tables[a.table][a.position].key >
               tables[b.table][b.position].key;
    };

    std::priority_queue<
        Cursor,
        std::vector<Cursor>,
        decltype(compare)
    > heap(compare);

    for (std::size_t i = 0; i < tables.size(); ++i) {
        if (!tables[i].empty()) {
            heap.push({i, 0});
        }
    }

    std::vector<SSTableEntry> merged;

    while (!heap.empty()) {
        const auto first = heap.top();

        const auto key =
            tables[first.table][first.position].key;

        Cursor newest = first;

        while (!heap.empty()) {
            const auto current = heap.top();

            const auto& entry =
                tables[current.table][current.position];

            if (entry.key != key) {
                break;
            }

            heap.pop();

            if (current.table > newest.table) {
                newest = current;
            }

            const auto next = current.position + 1;

            if (next < tables[current.table].size()) {
                heap.push({
                    current.table,
                    next
                });
            }
        }

        merged.push_back(
            tables[newest.table][newest.position]
        );
    }

    stats.output_entries = merged.size();

    stats.duplicates_removed =
        stats.input_entries - stats.output_entries;

    publish_sstable(
        std::move(merged),
        output
    );

    return stats;
}
