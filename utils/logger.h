//
// Created by peter on 3/2/24.
//

#ifndef SORTING_LOGGER_H
#define SORTING_LOGGER_H

#include "absl/log/log.h"
#include "absl/log/check.h"

#define ASSERT(expr, msg) do { \
    if (__builtin_expect(!(expr), 0)) LOG(ERROR) << msg;\
} while(0)

void InitLogger();

inline size_t GetFileOffset(int fd) {
    return lseek(fd, 0, SEEK_CUR);
}

#endif //SORTING_LOGGER_H
