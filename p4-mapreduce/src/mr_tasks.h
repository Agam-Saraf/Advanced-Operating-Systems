#pragma once

#include <string>
#include <iostream>
#include <vector>
#include <fstream>
#include <functional>

/* CS6210_TASK Implement this data structureas per your implementation.
		You will need this when your worker is running the map task*/
struct BaseMapperInternal {

		/* DON'T change this function's signature */
		BaseMapperInternal();

		/* DON'T change this function's signature */
		void emit(const std::string& key, const std::string& val);

		/* NOW you can add below, data members and member functions as per the need of your implementation*/
		int n_partitions;
		int mapper_id;
		std::string output_dir;
		std::vector<std::vector<std::pair<std::string, std::string>>> partitioned_kvs;

		void init(const std::string& dir, int n_parts, int id);
		std::vector<std::string> write_intermediates();
};


/* CS6210_TASK Implement this function */
inline BaseMapperInternal::BaseMapperInternal() {
	n_partitions = 0;
	mapper_id = 0;
}


/* CS6210_TASK Implement this function */
inline void BaseMapperInternal::emit(const std::string& key, const std::string& val) {
	size_t h = std::hash<std::string>{}(key) % n_partitions;
	partitioned_kvs[h].push_back({key, val});
}

inline void BaseMapperInternal::init(const std::string& dir, int n_parts, int id) {
	output_dir = dir;
	n_partitions = n_parts;
	mapper_id = id;
	partitioned_kvs.clear();
	partitioned_kvs.resize(n_partitions);
}

inline std::vector<std::string> BaseMapperInternal::write_intermediates() {
	std::vector<std::string> files;
	for (int i = 0; i < n_partitions; i++) {
		std::string fname = "intermediate_" + std::to_string(mapper_id) + "_" + std::to_string(i);
		std::ofstream out(fname);
		for (auto& kv : partitioned_kvs[i]) {
			out << kv.first << " " << kv.second << "\n";
		}
		out.close();
		files.push_back(fname);
	}
	return files;
}


/*-----------------------------------------------------------------------------------------------*/


/* CS6210_TASK Implement this data structureas per your implementation.
		You will need this when your worker is running the reduce task*/
struct BaseReducerInternal {

		/* DON'T change this function's signature */
		BaseReducerInternal();

		/* DON'T change this function's signature */
		void emit(const std::string& key, const std::string& val);

		/* NOW you can add below, data members and member functions as per the need of your implementation*/
		std::string output_file;
		std::ofstream ofs;

		void init(const std::string& outfile);
		void finish();
};


/* CS6210_TASK Implement this function */
inline BaseReducerInternal::BaseReducerInternal() {

}


/* CS6210_TASK Implement this function */
inline void BaseReducerInternal::emit(const std::string& key, const std::string& val) {
	ofs << key << " " << val << "\n";
}

inline void BaseReducerInternal::init(const std::string& outfile) {
	output_file = outfile;
	ofs.open(outfile);
}

inline void BaseReducerInternal::finish() {
	if (ofs.is_open()) ofs.close();
}
