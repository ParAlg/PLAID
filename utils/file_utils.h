//
// Created by peter on 3/2/24.
//

#ifndef SORTING_FILE_UTILS_H
#define SORTING_FILE_UTILS_H

#include <vector>
#include <string>
#include "plaidio/disks.h"
#include "utils/file_info.h"
#include "configs.h"

/**
 * The files of the striped set `prefix` on plaidio::Disks(), sorted by file index. Only file_size is filled in;
 * call GetFileInfo for true_size and before_size.
 */
std::vector<FileInfo> FindFiles(const std::string &prefix);

/**
 * The same files in plaidio's form, e.g. for plaidio::ChunkReader.
 */
std::vector<plaidio::FileInfo> ToPlaidioFiles(const std::vector<FileInfo> &files);

inline size_t GetFileSize(const std::string &file_name);

void GetFileInfo(std::vector<FileInfo> &info, bool eof_marker = false, bool compute_before_size = true);

void ComputeBeforeSize(std::vector<FileInfo> &files);

inline size_t AlignDown(size_t original, size_t alignment) {
    return original / alignment * alignment;
}

inline size_t AlignUp(size_t original, size_t alignment) {
    return (original + alignment - 1) / alignment * alignment;
}

/**
 * Ensure that a byte offset conforms to disk alignment requirements by rounding down.
 * For example, 4098 would become 4096 if O_DIRECT_MULTIPLE is set to 4096.
 *
 * @param original
 * @return
 */
constexpr size_t AlignDown(size_t original) {
    return original / O_DIRECT_MULTIPLE * O_DIRECT_MULTIPLE;
}
/**
 * Ensure that a byte offset conforms to disk alignment requirements by rounding up.
 * For example, 4098 would become 8192 if O_DIRECT_MULTIPLE is set to 4096.
 *
 * @param original
 * @return
 */
constexpr size_t AlignUp(size_t original) {
    return (original + O_DIRECT_MULTIPLE - 1) / O_DIRECT_MULTIPLE * O_DIRECT_MULTIPLE;
}

void ReadFileOnce(const std::string &file_name, void* buffer, size_t offset);
void ReadFileOnce(const std::string &file_name, void *buffer, size_t start, size_t read_size);

void* ReadEntireFile(const std::string &file_name, size_t read_size);

void MakeFileEndMarker(unsigned char *buffer, size_t size, size_t real_size);

double GetThroughput(size_t size, double time);
double GetThroughput(const std::vector<FileInfo> &files, double time);

#endif //SORTING_FILE_UTILS_H
