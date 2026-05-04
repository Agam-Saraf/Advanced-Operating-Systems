#pragma once

#include <vector>
#include <string>
#include <fstream>
#include <cmath>
#include <sys/stat.h>
#include "mapreduce_spec.h"


/* CS6210_TASK: Create your own data structure here, where you can hold information about file splits,
     that your master would use for its own bookkeeping and to convey the tasks to the workers for mapping */
struct ShardPiece {
	std::string filename;
	size_t start_offset;
	size_t end_offset;
};

struct FileShard {
	std::vector<ShardPiece> pieces;
};


/* CS6210_TASK: Create fileshards from the list of input files, map_kilobytes etc. using mr_spec you populated  */ 
inline bool shard_files(const MapReduceSpec& mr_spec, std::vector<FileShard>& fileShards) {
	size_t total_size = 0;
	for (auto& f : mr_spec.input_files) {
		struct stat buf;
		if (stat(f.c_str(), &buf) != 0) return false;
		total_size += buf.st_size;
	}

	size_t shard_size = mr_spec.map_kilobytes * 1024;
	int num_shards = std::ceil((double)total_size / shard_size);

	int file_idx = 0;
	size_t offset = 0;
	size_t remaining = shard_size;

	for (int i = 0; i < num_shards; i++) {
		FileShard shard;
		remaining = shard_size;

		while (remaining > 0 && file_idx < (int)mr_spec.input_files.size()) {
			struct stat buf;
			stat(mr_spec.input_files[file_idx].c_str(), &buf);
			size_t file_size = buf.st_size;

			size_t bytes_left_in_file = file_size - offset;
			size_t end;

			if (bytes_left_in_file <= remaining) {
				end = file_size;
				remaining -= bytes_left_in_file;
			} else {
				end = offset + remaining;
				remaining = 0;

				// align to next newline if not the last shard
				if (i < num_shards - 1) {
					std::ifstream ifs(mr_spec.input_files[file_idx]);
					ifs.seekg(end);
					std::string dummy;
					std::getline(ifs, dummy);
					end = ifs.tellg();
					if (end == (size_t)-1 || end > file_size) {
						end = file_size;
					}
					ifs.close();
				}
			}

			ShardPiece piece;
			piece.filename = mr_spec.input_files[file_idx];
			piece.start_offset = offset;
			piece.end_offset = end;
			shard.pieces.push_back(piece);

			if (end >= file_size) {
				file_idx++;
				offset = 0;
			} else {
				offset = end;
			}
		}

		if (!shard.pieces.empty()) {
			fileShards.push_back(shard);
		}
	}

	return true;
}
