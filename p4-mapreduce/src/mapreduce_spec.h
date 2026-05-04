#pragma once

#include <string>
#include <vector>
#include <fstream>
#include <sstream>
#include <iostream>
#include <sys/stat.h>


/* CS6210_TASK: Create your data structure here for storing spec from the config file */
struct MapReduceSpec {
	int n_workers;
	std::vector<std::string> worker_addrs;
	std::vector<std::string> input_files;
	std::string output_dir;
	int n_output_files;
	int map_kilobytes;
	std::string user_id;
};


/* CS6210_TASK: Populate MapReduceSpec data structure with the specification from the config file */
inline bool read_mr_spec_from_config_file(const std::string& config_filename, MapReduceSpec& mr_spec) {
	std::ifstream file(config_filename);
	if (!file.is_open()) {
		std::cerr << "Cannot open config file: " << config_filename << std::endl;
		return false;
	}

	std::string line;
	while (std::getline(file, line)) {
		if (line.empty()) continue;
		auto pos = line.find('=');
		if (pos == std::string::npos) continue;

		std::string key = line.substr(0, pos);
		std::string val = line.substr(pos + 1);

		if (key == "n_workers") {
			mr_spec.n_workers = std::stoi(val);
		} else if (key == "worker_ipaddr_ports") {
			std::stringstream ss(val);
			std::string addr;
			while (std::getline(ss, addr, ',')) {
				mr_spec.worker_addrs.push_back(addr);
			}
		} else if (key == "input_files") {
			std::stringstream ss(val);
			std::string fname;
			while (std::getline(ss, fname, ',')) {
				mr_spec.input_files.push_back(fname);
			}
		} else if (key == "output_dir") {
			mr_spec.output_dir = val;
		} else if (key == "n_output_files") {
			mr_spec.n_output_files = std::stoi(val);
		} else if (key == "map_kilobytes") {
			mr_spec.map_kilobytes = std::stoi(val);
		} else if (key == "user_id") {
			mr_spec.user_id = val;
		}
	}

	file.close();
	return true;
}


/* CS6210_TASK: validate the specification read from the config file */
inline bool validate_mr_spec(const MapReduceSpec& mr_spec) {
	if (mr_spec.input_files.empty()) return false;
	if (mr_spec.worker_addrs.empty()) return false;
	if (mr_spec.n_output_files <= 0) return false;
	if (mr_spec.map_kilobytes <= 0) return false;
	if (mr_spec.user_id.empty()) return false;

	for (auto& f : mr_spec.input_files) {
		struct stat buf;
		if (stat(f.c_str(), &buf) != 0) {
			std::cerr << "Input file not found: " << f << std::endl;
			return false;
		}
	}

	return true;
}
