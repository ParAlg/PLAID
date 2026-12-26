//
// Created by peter on 8/29/24.
//

#ifndef SORTING_FILTER_H
#define SORTING_FILTER_H

#include <cstring>
#include <map>

#include "plaidio/chunk_reader.h"
#include "plaidio/disks.h"
#include "plaidio/fd_io.h"
#include "plaidio/file_writer.h"
#include "utils/file_info.h"
#include "utils/file_utils.h"

#include "parlay/primitives.h"

template<typename T>
FileInfo FilterFile(const FileInfo &in_file, const std::string &out_file, const std::function<bool(const T)> predicate) {
    plaidio::ChunkReader reader(ToPlaidioFiles({in_file}));
    reader.StartPass();
    plaidio::FileWriter writer({out_file});
    // Chunks arrive in any order. Hold back the ones that arrive early so the output keeps the input order.
    std::map<size_t, plaidio::ChunkReader::Chunk> pending;
    constexpr size_t buffer_size_bytes = 4 << 20, buffer_size = buffer_size_bytes / sizeof(T);
    size_t buffer_index = 0;
    auto buffer = plaidio::AllocateAligned(buffer_size_bytes);
    size_t write_count = 0;
    size_t next_offset = 0;
    while (auto chunk = reader.Next()) {
        pending.emplace(chunk->offset(), std::move(*chunk));
        for (auto it = pending.begin(); it != pending.end() && it->first == next_offset; it = pending.erase(it)) {
            const auto *ptr = reinterpret_cast<const T *>(it->second.data());
            const size_t size = it->second.size() / sizeof(T);
            next_offset += it->second.size();
            for (size_t i = 0; i < size; i++) {
                if (predicate(ptr[i])) {
                    reinterpret_cast<T *>(buffer.get())[buffer_index++] = ptr[i];
                }
                if (buffer_size == buffer_index) {
                    writer.Write(0, write_count * buffer_size_bytes, std::move(buffer), buffer_size_bytes);
                    write_count++;
                    buffer = plaidio::AllocateAligned(buffer_size_bytes);
                    buffer_index = 0;
                }
            }
        }
    }
    CHECK(pending.empty());
    size_t end_size = AlignUp(buffer_index * sizeof(T) + METADATA_SIZE);
    if (end_size > buffer_size_bytes) {
        // rare situation where the size of the metadata exceeds sizeof(T), resulting
        // in insufficient buffer size
        auto bigger = plaidio::AllocateAligned(end_size);
        memcpy(bigger.get(), buffer.get(), buffer_index * sizeof(T));
        buffer = std::move(bigger);
    }
    MakeFileEndMarker(buffer.get(), end_size, buffer_index * sizeof(T));
    writer.Write(0, write_count * buffer_size_bytes, std::move(buffer), end_size);
    writer.Finish();
    size_t file_size = write_count * buffer_size_bytes + end_size;
    size_t true_size = write_count * buffer_size_bytes + buffer_index * sizeof(T);
    return {out_file, in_file.file_index, true_size, file_size};
}

template<typename T>
std::vector<FileInfo> Filter(const std::vector<FileInfo> &files,
                             const std::string &prefix,
                             const std::function<bool(const T)> predicate) {
    auto result = parlay::map(parlay::iota(files.size()), [&](size_t i) {
        return FilterFile(files[i], plaidio::Disks().PathFor(prefix, i), predicate);
    }, 1);
    return {result.begin(), result.end()};
}

#endif //SORTING_FILTER_H
