#include "core/worker.hpp"

#include <cassert>
#include <utility>

#include <visage/ui.h>

namespace harmonyrl::standalone {

Worker::~Worker() {
	if (thread_.joinable())
		thread_.join();
}

void Worker::run(std::function<void()> job, std::function<void()> done) {
	assert(!busy_);
	if (thread_.joinable())
		thread_.join();

	busy_ = true;
	thread_ = std::thread{[this, job = std::move(job), done = std::move(done), alive = std::weak_ptr{alive_}] {
		job();
		visage::runOnEventThread([this, done, alive] {
			if (alive.expired())
				return;

			busy_ = false;
			done();
		});
	}};
}

void Worker::post(std::function<void()> update) {
	visage::runOnEventThread([update = std::move(update), alive = std::weak_ptr{alive_}] {
		if (!alive.expired())
			update();
	});
}

} // namespace harmonyrl::standalone
