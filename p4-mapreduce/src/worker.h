#pragma once

#include <mr_task_factory.h>
#include "mr_tasks.h"
#include <grpcpp/grpcpp.h>
#include "masterworker.grpc.pb.h"
#include <fstream>
#include <sstream>
#include <map>
#include <algorithm>


/* CS6210_TASK: Handle all the task a Worker is supposed to do.
	This is a big task for this project, will test your understanding of map reduce */
class Worker {

	public:
		/* DON'T change the function signature of this constructor */
		Worker(std::string ip_addr_port);

		/* DON'T change this function's signature */
		bool run();

	private:
		/* NOW you can add below, data members and member functions as per the need of your implementation*/
		std::string addr_;

		class TaskServiceImpl final : public masterworker::MasterWorker::Service {
			grpc::Status AssignTask(grpc::ServerContext* context,
				const masterworker::TaskRequest* request,
				masterworker::TaskReply* reply) override;
		};
};


/* CS6210_TASK: ip_addr_port is the only information you get when started.
	You can populate your other class data members here if you want */
Worker::Worker(std::string ip_addr_port) {
	addr_ = ip_addr_port;
}

extern std::shared_ptr<BaseMapper> get_mapper_from_task_factory(const std::string& user_id);
extern std::shared_ptr<BaseReducer> get_reducer_from_task_factory(const std::string& user_id);

/* CS6210_TASK: Here you go. once this function is called your woker's job is to keep looking for new tasks 
	from Master, complete when given one and again keep looking for the next one.
	Note that you have the access to BaseMapper's member BaseMapperInternal impl_ and 
	BaseReduer's member BaseReducerInternal impl_ directly, 
	so you can manipulate them however you want when running map/reduce tasks*/
bool Worker::run() {
	TaskServiceImpl service;
	grpc::ServerBuilder builder;
	builder.AddListeningPort(addr_, grpc::InsecureServerCredentials());
	builder.RegisterService(&service);
	auto server = builder.BuildAndStart();
	std::cout << "Worker listening on " << addr_ << std::endl;
	server->Wait();
	return true;
}

grpc::Status Worker::TaskServiceImpl::AssignTask(
	grpc::ServerContext* context,
	const masterworker::TaskRequest* request,
	masterworker::TaskReply* reply) {

	if (request->task_type() == masterworker::TaskRequest::MAP) {
		auto mapper = get_mapper_from_task_factory(request->user_id());
		mapper->impl_->init(".", request->n_output(), request->task_id());

		for (int i = 0; i < request->shard_pieces_size(); i++) {
			auto& piece = request->shard_pieces(i);
			std::ifstream ifs(piece.filename());
			ifs.seekg(piece.start_offset());
			std::string line;
			while (ifs.tellg() < piece.end_offset() && std::getline(ifs, line)) {
				if (!line.empty()) {
					mapper->map(line);
				}
			}
			ifs.close();
		}

		auto files = mapper->impl_->write_intermediates();
		for (auto& f : files) {
			reply->add_output_files(f);
		}
		reply->set_success(true);

	} else if (request->task_type() == masterworker::TaskRequest::REDUCE) {
		auto reducer = get_reducer_from_task_factory(request->user_id());
		std::string outfile = request->output_dir() + "/output_" + std::to_string(request->task_id());
		reducer->impl_->init(outfile);

		std::map<std::string, std::vector<std::string>> grouped;

		for (int i = 0; i < request->intermediate_files_size(); i++) {
			std::ifstream ifs(request->intermediate_files(i));
			std::string line;
			while (std::getline(ifs, line)) {
				if (line.empty()) continue;
				auto pos = line.find(' ');
				if (pos == std::string::npos) continue;
				std::string key = line.substr(0, pos);
				std::string val = line.substr(pos + 1);
				grouped[key].push_back(val);
			}
			ifs.close();
		}

		for (auto& kv : grouped) {
			reducer->reduce(kv.first, kv.second);
		}

		reducer->impl_->finish();
		reply->add_output_files(outfile);
		reply->set_success(true);
	}

	return grpc::Status::OK;
}
