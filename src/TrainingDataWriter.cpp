#include "TrainingDataWriter.h"

#include <zlib.h>

#include <cstdio>
#include <filesystem>
#include <stdexcept>
#include <utility>

TrainingDataWriter::TrainingDataWriter(size_t max_files_per_directory,
                                       size_t chunks_per_file,
                                       std::string dir_prefix)
    : files_written(0),
      max_files_per_directory(max_files_per_directory),
      chunks_per_file(chunks_per_file),
      dir_prefix(std::move(dir_prefix)){};

void TrainingDataWriter::EnqueueChunks(
    const std::vector<lczero::V6TrainingData> &chunks) {
  for (auto &chunk : chunks) {
    chunks_queue.push(chunk);
  }
  WriteQueuedChunks(chunks_per_file);
}

void TrainingDataWriter::EnqueueChunks(
    const std::unordered_map<lczero::V6TrainingData, size_t> &chunks) {
  for (auto chunk : chunks) {
    chunks_queue.push(chunk.first);
    WriteQueuedChunks(chunks_per_file);
  }
}

void TrainingDataWriter::WriteQueuedChunks(size_t min_chunks) {
  while (chunks_queue.size() > min_chunks) {
    // Same layout as before: <dir_prefix><n>/game_<id>.gz in the working
    // directory.
    const std::string directory =
        dir_prefix + std::to_string(files_written / max_files_per_directory);
    std::filesystem::create_directories(directory);
    char file_name[32];
    std::snprintf(file_name, sizeof(file_name), "game_%06zu.gz", files_written);
    const std::string path = directory + "/" + file_name;

    gzFile out = gzopen(path.c_str(), "wb");
    if (!out) throw std::runtime_error("Cannot create gzip file " + path);
    for (size_t i = 0; i < chunks_per_file && !chunks_queue.empty(); ++i) {
      const lczero::V6TrainingData& chunk = chunks_queue.front();
      if (gzwrite(out, &chunk, sizeof(chunk)) !=
          static_cast<int>(sizeof(chunk))) {
        gzclose(out);
        throw std::runtime_error("Unable to write into " + path);
      }
      chunks_queue.pop();
    }
    gzclose(out);
    files_written++;
  }
}

void TrainingDataWriter::Finalize() { WriteQueuedChunks(0); }
