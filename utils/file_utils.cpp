//
// Created by peter on 3/2/24.
//

#include <sys/stat.h>
#include <fcntl.h>

#include "parlay/parallel.h"

#include "file_utils.h"
#include "plaidio/syscall.h"
#include "utils/logger.h"

std::vector<FileInfo> FindFiles(const std::string &prefix) {
    std::vector<FileInfo> result;
    for (const auto &f: plaidio::Disks().Find(prefix)) {
        result.emplace_back(f.path, f.index, 0, f.size);
    }
    return result;
}

std::vector<plaidio::FileInfo> ToPlaidioFiles(const std::vector<FileInfo> &files) {
    std::vector<plaidio::FileInfo> result;
    result.reserve(files.size());
    for (const auto &f: files) {
        result.push_back({f.file_name, f.file_index, f.file_size});
    }
    return result;
}

/**
 * @brief Retrieve information about the file if not available.
 *   Specifically, the size of the file on the file system and the true size of the file
 *   (excluding the garbage data at the end, which is used to pad spaces
 *   so that the file size is a multiple of O_DIRECT_MULTIPLE)
 *
 * @param info A list of files
 */
void GetFileInfo(std::vector<FileInfo> &info, bool eof_marker, bool compute_before_size) {
    parlay::parallel_for(0, info.size(), [&](size_t i) {
        if (info[i].file_size == 0) {
            info[i].file_size = GetFileSize(info[i].file_name);
        }
        if (eof_marker) {
            if (info[i].true_size == 0 && info[i].file_size > 0) {
                unsigned char buffer[O_DIRECT_MULTIPLE];
                ReadFileOnce(info[i].file_name, buffer, info[i].file_size - O_DIRECT_MULTIPLE);
                info[i].true_size = info[i].file_size - *(uint16_t *) (buffer + O_DIRECT_MULTIPLE - METADATA_SIZE);
            }
        } else {
            info[i].true_size = info[i].file_size;
        }
    }, 1);
    if (compute_before_size) {
        ComputeBeforeSize(info);
    }
}

/**
 * Read O_DIRECT_MULTIPLE bytes starting from the specified offset of the file
 *
 * @param file_name
 * @param buffer Buffer to which the result will be written. Its size must be at least O_DIRECT_MULTIPLE
 * @param offset The byte at which we want to start reading
 */
void ReadFileOnce(const std::string &file_name, void *buffer, size_t offset) {
    int fd = open(file_name.c_str(), O_RDONLY | O_DIRECT);
    PLAIDIO_SYSCALL(fd);
    CHECK(offset % O_DIRECT_MULTIPLE == 0)
                << "File read offset is " << offset << ", which is not a multiple of " << O_DIRECT_MULTIPLE;
    auto res = lseek64(fd, (long) offset, SEEK_SET);
    CHECK(res != off64_t(-1)) << std::strerror(errno) << " " << file_name << " at offset " << offset;
    PLAIDIO_SYSCALL(read(fd, buffer, O_DIRECT_MULTIPLE));
    PLAIDIO_SYSCALL(close(fd));
}

/**
 * Read read_size bytes from a file and store the result in a buffer. The read starts at <code>start</code> bytes.
 * This version is slightly slower since it copies memory twice. However, it is easier to use since no alignment
 * assumptions are made about start and read_size.
 *
 * @param file_name
 * @param buffer
 * @param start
 * @param read_size Must be much smaller than stack size limit (i.e. 8MB by default)
 * since the read buffer for this function is allocated on the stack.
 */
void ReadFileOnce(const std::string &file_name, void *buffer, size_t start, size_t read_size) {
    int fd = open(file_name.c_str(), O_RDONLY | O_DIRECT);
    PLAIDIO_SYSCALL(fd);
    size_t start_aligned = AlignDown(start);
    size_t end = start + read_size;
    // compute the nearest aligned byte
    size_t end_aligned = AlignUp(end);
    size_t aligned_read_size = end_aligned - start_aligned;
    auto res = lseek64(fd, (long) start_aligned, SEEK_SET);
    PLAIDIO_SYSCALL(res);
    // read everything into a temporary buffer and then copy the data to the original buffer
    unsigned char temp_buffer[aligned_read_size];
    PLAIDIO_SYSCALL(read(fd, temp_buffer, O_DIRECT_MULTIPLE));
    memcpy(buffer, temp_buffer + (start - start_aligned), read_size);
    PLAIDIO_SYSCALL(close(fd));
}

/**
 * Read an entire file into memory and store the result in a buffer
 *
 * @param file_name
 * @param read_size Number of bytes to be read
 * @return A pointer to the content of the file (needs to be freed by the caller using Free)
 */
void *ReadEntireFile(const std::string &file_name, size_t read_size) {
    // align the read for O_DIRECT
    read_size = AlignUp(read_size);
    void *buffer = std::aligned_alloc(O_DIRECT_MEMORY_ALIGNMENT, read_size);
    int fd = open(file_name.c_str(), O_RDONLY | O_DIRECT);
    PLAIDIO_SYSCALL(fd);
    // reads cannot exceed 2147479552 bytes on Linux, so we need this loop to perform multiple reads
    size_t result_size = 0;
    while (result_size < read_size) {
        size_t cur_size = read(fd, (char*)buffer + result_size, read_size - result_size);
        PLAIDIO_SYSCALL(cur_size);
        result_size += cur_size;
    }
    return buffer;
}

void ComputeBeforeSize(std::vector<FileInfo> &files) {
    size_t total_size = 0;
    for (auto &f: files) {
        f.before_size = total_size;
        total_size += f.true_size;
    }
}

void MakeFileEndMarker(unsigned char *buffer, size_t size, size_t real_size) {
    constexpr size_t capacity = 1 << (8 * METADATA_SIZE);
    size_t byte_diff = size - real_size;
    CHECK(byte_diff < capacity);
    *(uint16_t*)(&buffer[size - METADATA_SIZE]) = (uint16_t)byte_diff;
}

double GetThroughput(size_t size, double time) {
    return ((double) size / 1e9) / time;
}

double GetThroughput(const std::vector<FileInfo> &files, double time) {
    size_t size = 0;
    for (const auto &f : files) {
        size += f.true_size == 0 ? f.file_size : f.true_size;
    }
    return GetThroughput(size, time);
}

inline size_t GetFileSize(const std::string &file_name) {
    struct stat stat_buf;
    PLAIDIO_SYSCALL(stat(file_name.c_str(), &stat_buf));
    return stat_buf.st_size;
}
