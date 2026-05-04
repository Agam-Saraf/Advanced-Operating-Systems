#pragma once

#include "mapreduce_spec.h"
#include "file_shard.h"
#include <grpcpp/grpcpp.h>
#include "masterworker.grpc.pb.h"
#include <vector>
#include <string>
#include <thread>
#include <mutex>
#include <future>
#include <chrono>
#include <iostream>
#include <cstdio>


/* CS6210_TASK: Handle all the bookkeeping that Master is supposed to do.
	This is probably the biggest task for this project, will test your understanding of map reduce */
class Master {

	public:
		/* DON'T change the function signature of this constructor */
		Master(const MapReduceSpec&, const std::vector<FileShard>&);

		/* DON'T change this function's signature */
		bool run();

	private:
		/* NOW you can add below, data members and member functions as per the need of your implementation*/
		MapReduceSpec spec_;
		std::vector<FileShard> shards_;
		std::vector<bool> worker_available_;

		bool assign_map_task(int shard_id, const std::string& addr,
			masterworker::TaskReply& reply);
		bool assign_reduce_task(int partition_id, const std::vector<std::string>& files,
			const std::string& addr, masterworker::TaskReply& reply);
};


/* CS6210_TASK: This is all the information your master will get from the framework.
	You can populate your other class data members here if you want */
Master::Master(const MapReduceSpec& mr_spec, const std::vector<FileShard>& file_shards) {
	spec_ = mr_spec;
	shards_ = file_shards;
	worker_available_.resize(spec_.worker_addrs.size(), true);
}


bool Master::assign_map_task(int shard_id, const std::string& addr,
	masterworker::TaskReply& reply) {

	auto channel = grpc::CreateChannel(addr, grpc::InsecureChannelCredentials());
	auto stub = masterworker::MasterWorker::NewStub(channel);

	masterworker::TaskRequest request;
	request.set_task_type(masterworker::TaskRequest::MAP);
	request.set_task_id(shard_id);
	request.set_user_id(spec_.user_id);
	request.set_n_output(spec_.n_output_files);
	request.set_output_dir(spec_.output_dir);

	for (auto& piece : shards_[shard_id].pieces) {
		auto* sp = request.add_shard_pieces();
		sp->set_filename(piece.filename);
		sp->set_start_offset(piece.start_offset);
		sp->set_end_offset(piece.end_offset);
	}

	grpc::ClientContext context;
	auto deadline = std::chrono::system_clock::now() + std::chrono::seconds(60);
	context.set_deadline(deadline);

	auto status = stub->AssignTask(&context, request, &reply);
	return status.ok() && reply.success();
}


bool Master::assign_reduce_task(int partition_id, const std::vector<std::string>& files,
	const std::string& addr, masterworker::TaskReply& reply) {

	auto channel = grpc::CreateChannel(addr, grpc::InsecureChannelCredentials());
	auto stub = masterworker::MasterWorker::NewStub(channel);

	masterworker::TaskRequest request;
	request.set_task_type(masterworker::TaskRequest::REDUCE);
	request.set_task_id(partition_id);
	request.set_user_id(spec_.user_id);
	request.set_n_output(spec_.n_output_files);
	request.set_output_dir(spec_.output_dir);

	for (auto& f : files) {
		request.add_intermediate_files(f);
	}

	grpc::ClientContext context;
	auto deadline = std::chrono::system_clock::now() + std::chrono::seconds(60);
	context.set_deadline(deadline);

	auto status = stub->AssignTask(&context, request, &reply);
	return status.ok() && reply.success();
}


/* CS6210_TASK: Here you go. once this function is called you will complete whole map reduce task and return true if succeeded */
bool Master::run() {
	// Map phase
	int n_shards = shards_.size();
	int n_workers = spec_.worker_addrs.size();
	std::vector<std::vector<std::string>> all_intermediate_files(n_shards);
	std::vector<bool> map_done(n_shards, false);

	while (true) {
		bool all_done = true;
		std::vector<std::future<bool>> futures;
		std::vector<int> task_ids;
		std::vector<int> worker_ids;

		for (int i = 0; i < n_shards; i++) {
			if (map_done[i]) continue;
			all_done = false;

			int wid = -1;
			for (int w = 0; w < n_workers; w++) {
				if (worker_available_[w]) {
					wid = w;
					worker_available_[w] = false;
					break;
				}
			}
			if (wid == -1) break;

			task_ids.push_back(i);
			worker_ids.push_back(wid);

			int sid = i;
			std::string addr = spec_.worker_addrs[wid];
			futures.push_back(std::async(std::launch::async, [this, sid, addr, &all_intermediate_files]() {
				masterworker::TaskReply reply;
				bool ok = assign_map_task(sid, addr, reply);
				if (ok) {
					for (int j = 0; j < reply.output_files_size(); j++) {
						all_intermediate_files[sid].push_back(reply.output_files(j));
					}
				}
				return ok;
			}));
		}

		if (all_done) break;

		for (size_t f = 0; f < futures.size(); f++) {
			bool ok = futures[f].get();
			worker_available_[worker_ids[f]] = true;
			if (ok) {
				map_done[task_ids[f]] = true;
			} else {
				worker_available_[worker_ids[f]] = false;
				std::cerr << "Map task " << task_ids[f] << " failed on worker "
					<< spec_.worker_addrs[worker_ids[f]] << std::endl;
			}
		}
	}

	// Group intermediate files by partition
	std::vector<std::vector<std::string>> partition_files(spec_.n_output_files);
	for (int i = 0; i < n_shards; i++) {
		for (size_t j = 0; j < all_intermediate_files[i].size(); j++) {
			int partition = j % spec_.n_output_files;
			partition_files[partition].push_back(all_intermediate_files[i][j]);
		}
	}

	// Reduce phase
	std::vector<bool> reduce_done(spec_.n_output_files, false);
	std::fill(worker_available_.begin(), worker_available_.end(), true);

	while (true) {
		bool all_done = true;
		std::vector<std::future<bool>> futures;
		std::vector<int> task_ids;
		std::vector<int> worker_ids;

		for (int i = 0; i < spec_.n_output_files; i++) {
			if (reduce_done[i]) continue;
			all_done = false;

			int wid = -1;
			for (int w = 0; w < n_workers; w++) {
				if (worker_available_[w]) {
					wid = w;
					worker_available_[w] = false;
					break;
				}
			}
			if (wid == -1) break;

			task_ids.push_back(i);
			worker_ids.push_back(wid);

			int pid = i;
			std::string addr = spec_.worker_addrs[wid];
			auto& pf = partition_files[pid];
			futures.push_back(std::async(std::launch::async, [this, pid, addr, &pf]() {
				masterworker::TaskReply reply;
				return assign_reduce_task(pid, pf, addr, reply);
			}));
		}

		if (all_done) break;

		for (size_t f = 0; f < futures.size(); f++) {
			bool ok = futures[f].get();
			worker_available_[worker_ids[f]] = true;
			if (ok) {
				reduce_done[task_ids[f]] = true;
			} else {
				worker_available_[worker_ids[f]] = false;
				std::cerr << "Reduce task " << task_ids[f] << " failed on worker "
					<< spec_.worker_addrs[worker_ids[f]] << std::endl;
			}
		}
	}

	// Clean up intermediate files
	for (auto& shard_files : all_intermediate_files) {
		for (auto& f : shard_files) {
			std::remove(f.c_str());
		}
	}

	return true;
}