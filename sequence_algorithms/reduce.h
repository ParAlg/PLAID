//
// Created by peter on 6/4/24.
//

#ifndef SORTING_REDUCE_H
#define SORTING_REDUCE_H

#include <vector>
#include <queue>

#include "parlay/primitives.h"
#include "absl/log/log.h"
#include "absl/log/check.h"

#include "plaidio/chunk_reader.h"
#include "utils/file_info.h"
#include "utils/file_utils.h"

template <typename T, typename R = T, typename Monoid>
R Reduce(std::vector<FileInfo> files, Monoid monoid) {
    plaidio::ChunkReader reader(ToPlaidioFiles(files));
    // Use more IO threads to maximize bandwidth since this is the bottleneck, not the CPU
    plaidio::ReadOptions options;
    options.num_threads = 10;
    options.max_requests = 4;
    options.queue_depth = 8;
    reader.StartPass(options);
    return parlay::reduce(parlay::tabulate(parlay::num_workers(), [&](size_t worker_index) {
        R result = monoid.identity;
        while (auto chunk = reader.Next()) {
            auto *ptr = reinterpret_cast<const T *>(chunk->data());
            size_t n = chunk->size() / sizeof(T);
            for (size_t i = 0; i < n; i++) {
                result = monoid(result, ptr[i]);
            }
        }
        return result;
    }, 1), monoid);
}

#endif //SORTING_REDUCE_H
