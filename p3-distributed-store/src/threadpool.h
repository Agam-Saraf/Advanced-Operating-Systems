#pragma once

#include <vector>
#include <queue>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <functional>

class threadpool {
public:
	threadpool(int num_threads) : stop_(false) {
		for (int i = 0; i < num_threads; ++i) {
			workers_.emplace_back([this] {
				while (true) {
					std::function<void()> task;
					{
						std::unique_lock<std::mutex> lock(mutex_);
						cv_.wait(lock, [this] { return stop_ || !tasks_.empty(); });
						if (stop_ && tasks_.empty()) return;
						task = std::move(tasks_.front());
						tasks_.pop();
					}
					task();
				}
			});
		}
	}

	void enqueue(std::function<void()> task) {
		{
			std::unique_lock<std::mutex> lock(mutex_);
			tasks_.push(std::move(task));
		}
		cv_.notify_one();
	}

	~threadpool() {
		{
			std::unique_lock<std::mutex> lock(mutex_);
			stop_ = true;
		}
		cv_.notify_all();
		for (auto& worker : workers_) {
			worker.join();
		}
	}

private:
	std::vector<std::thread> workers_;
	std::queue<std::function<void()>> tasks_;
	std::mutex mutex_;
	std::condition_variable cv_;
	bool stop_;
};
