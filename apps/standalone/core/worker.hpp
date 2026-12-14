#pragma once

#include <functional>
#include <memory>
#include <thread>

namespace harmonyrl::standalone {

/// Runs 1 job at a time off the event thread, as the library's calls block.
class Worker {
public:
	Worker() = default;
	Worker(const Worker&) = delete;
	Worker& operator=(const Worker&) = delete;
	/// Waits for the job it runs.
	~Worker();

	/// Runs `job` on a thread of its own, then `done` on the event thread unless the worker is gone by then.
	void run(std::function<void()> job, std::function<void()> done);
	/// Runs `update` on the event thread unless the worker is gone by then, for a job to show how it goes.
	void post(std::function<void()> update);
	bool busy() const { return busy_; }

private:
	std::thread thread_;
	bool busy_ = false;
	/// Lets `done` find out on the event thread whether the worker is gone.
	std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
};

} // namespace harmonyrl::standalone
