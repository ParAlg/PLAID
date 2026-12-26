#ifndef SORTING_MAP_H
#define SORTING_MAP_H

#include <vector>

#include "parlay/primitives.h"
#include "absl/log/log.h"

#include "plaidio/chunk_reader.h"
#include "plaidio/disks.h"
#include "plaidio/fd_io.h"
#include "plaidio/file_writer.h"
#include "utils/file_info.h"
#include "utils/file_utils.h"

template <typename T, typename R = T>
void Map(std::vector<FileInfo> files, std::string result_prefix, std::function<R(T)> f) {
    plaidio::ChunkReader reader(ToPlaidioFiles(files));
    plaidio::ReadOptions read_options;
    read_options.num_threads = 5;
    read_options.max_requests = 16;
    read_options.queue_depth = 8;
    reader.StartPass(read_options);
    plaidio::WriteOptions write_options;
    write_options.io_uring_entries = 8;
    write_options.num_threads = 5;
    // Result file i holds the image of input file i, at the same element offsets.
    plaidio::FileWriter writer(plaidio::Disks().PathsFor(result_prefix, files.size()), write_options);
    parlay::parallel_for(0, parlay::num_workers(), [&](size_t _) {
        while (auto chunk = reader.Next()) {
            auto *ptr = reinterpret_cast<const T *>(chunk->data());
            size_t n = chunk->size() / sizeof(T);
            // The chunk's buffer goes back to the reader, so the result always needs its own buffer.
            auto result = plaidio::AllocateAligned(n * sizeof(R));
            auto *out = reinterpret_cast<R *>(result.get());
            for (size_t i = 0; i < n; i++) {
                out[i] = f(ptr[i]);
            }
            writer.Write(chunk->file_index(), chunk->offset() / sizeof(T) * sizeof(R), std::move(result),
                         n * sizeof(R));
        }
    }, 1);
    writer.Finish();
}

#endif //SORTING_MAP_H
