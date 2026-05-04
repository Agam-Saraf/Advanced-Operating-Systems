#include "threadpool.h"

#include <cstdlib>
#include <iostream>
#include <string>
#include <fstream>
#include <vector>
#include <mutex>
#include <memory>

#include <grpc++/grpc++.h>

#include "store.grpc.pb.h"
#include "vendor.grpc.pb.h"

using grpc::Server;
using grpc::ServerBuilder;
using grpc::ServerContext;
using grpc::ServerCompletionQueue;
using grpc::ServerAsyncResponseWriter;
using grpc::Status;

using grpc::CompletionQueue;
using grpc::ClientContext;
using grpc::ClientAsyncResponseReader;

using store::Store;
using store::ProductQuery;
using store::ProductReply;
using store::ProductInfo;

using vendor::Vendor;
using vendor::BidQuery;
using vendor::BidReply;

struct VendorData {
	std::string name;
	std::vector<std::string> backend_addrs;
	std::vector<std::unique_ptr<Vendor::Stub>> stubs;
	int rr_counter;
};

std::vector<VendorData> g_vendors;
std::mutex g_rr_mutex;

class CallData {
public:
	CallData(Store::AsyncService* service, ServerCompletionQueue* cq, threadpool* pool)
		: service_(service), cq_(cq), responder_(&ctx_), status_(CREATE), pool_(pool) {
		Proceed();
	}

	void Proceed() {
		if (status_ == CREATE) {
			status_ = PROCESS;
			service_->RequestgetProducts(&ctx_, &request_, &responder_, cq_, cq_, this);
		} else if (status_ == PROCESS) {
			new CallData(service_, cq_, pool_);
			pool_->enqueue([this]() {
				HandleRequest();
			});
		} else {
			delete this;
		}
	}

private:
	void HandleRequest() {
		std::string product_name = request_.product_name();

		CompletionQueue vendor_cq;

		struct AsyncClientCall {
			BidReply reply;
			ClientContext context;
			Status status;
			std::unique_ptr<ClientAsyncResponseReader<BidReply>> reader;
		};

		std::vector<AsyncClientCall*> calls;

		for (size_t i = 0; i < g_vendors.size(); ++i) {
			int backend_idx;
			Vendor::Stub* stub;
			{
				std::lock_guard<std::mutex> lock(g_rr_mutex);
				backend_idx = g_vendors[i].rr_counter % g_vendors[i].stubs.size();
				g_vendors[i].rr_counter++;
				stub = g_vendors[i].stubs[backend_idx].get();
			}

			BidQuery query;
			query.set_product_name(product_name);

			AsyncClientCall* call = new AsyncClientCall;
			call->reader = stub->AsyncgetProductBid(&call->context, query, &vendor_cq);
			call->reader->Finish(&call->reply, &call->status, (void*)call);
			calls.push_back(call);
		}

		for (size_t i = 0; i < calls.size(); ++i) {
			void* got_tag;
			bool ok = false;
			vendor_cq.Next(&got_tag, &ok);
			AsyncClientCall* call = static_cast<AsyncClientCall*>(got_tag);
			if (ok && call->status.ok()) {
				ProductInfo* info = reply_.add_products();
				info->set_price(call->reply.price());
				info->set_vendor_id(call->reply.vendor_id());
			}
		}

		for (size_t i = 0; i < calls.size(); ++i) {
			delete calls[i];
		}

		status_ = FINISH;
		responder_.Finish(reply_, Status::OK, this);
	}

	Store::AsyncService* service_;
	ServerCompletionQueue* cq_;
	ServerContext ctx_;
	ProductQuery request_;
	ProductReply reply_;
	ServerAsyncResponseWriter<ProductReply> responder_;
	threadpool* pool_;

	enum CallStatus { CREATE, PROCESS, FINISH };
	CallStatus status_;
};

class StoreServer {
public:
	StoreServer(const std::string& server_address, int num_threads)
		: pool_(num_threads) {
		ServerBuilder builder;
		builder.AddListeningPort(server_address, grpc::InsecureServerCredentials());
		builder.RegisterService(&service_);
		cq_ = builder.AddCompletionQueue();
		server_ = builder.BuildAndStart();
	}

	void Run() {
		new CallData(&service_, cq_.get(), &pool_);
		void* tag;
		bool ok;
		while (cq_->Next(&tag, &ok)) {
			static_cast<CallData*>(tag)->Proceed();
		}
	}

	~StoreServer() {
		server_->Shutdown();
		cq_->Shutdown();
	}

private:
	threadpool pool_;
	Store::AsyncService service_;
	std::unique_ptr<ServerCompletionQueue> cq_;
	std::unique_ptr<Server> server_;
};

bool parseVendorFile(const std::string& filename) {
	std::ifstream file(filename);
	if (!file.is_open()) return false;

	std::string line;
	int current_idx = -1;
	while (std::getline(file, line)) {
		size_t start = line.find_first_not_of(" \t\r\n");
		if (start == std::string::npos) continue;
		size_t end = line.find_last_not_of(" \t\r\n");
		line = line.substr(start, end - start + 1);
		if (line.empty()) continue;

		if (line[0] != '-') {
			g_vendors.emplace_back();
			current_idx = g_vendors.size() - 1;
			g_vendors[current_idx].name = line;
			g_vendors[current_idx].rr_counter = 0;
		} else {
			if (current_idx < 0) return false;
			std::string addr = line.substr(1);
			size_t as = addr.find_first_not_of(" \t");
			if (as != std::string::npos) {
				size_t ae = addr.find_last_not_of(" \t\r\n");
				addr = addr.substr(as, ae - as + 1);
			}
			g_vendors[current_idx].backend_addrs.push_back(addr);
			g_vendors[current_idx].stubs.push_back(
				Vendor::NewStub(grpc::CreateChannel(addr, grpc::InsecureChannelCredentials()))
			);
		}
	}
	return true;
}

int main(int argc, char** argv) {
	if (argc < 4) {
		std::cerr << "Usage: ./store <vendor_addresses_file> <listen_address> <num_threads>" << std::endl;
		return EXIT_FAILURE;
	}

	std::string vendor_file = argv[1];
	std::string server_address = argv[2];
	int num_threads = atoi(argv[3]);

	if (!parseVendorFile(vendor_file)) {
		std::cerr << "Failed to parse vendor addresses file." << std::endl;
		return EXIT_FAILURE;
	}

	StoreServer s(server_address, num_threads);
	s.Run();

	return EXIT_SUCCESS;
}
