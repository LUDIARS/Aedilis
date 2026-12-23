// Work in the background at an interval.
#include "runtime/periodic_worker.hpp"

#include <atomic>
#include <chrono>

#include "support/test.hpp"
#include "support/wait.hpp"

using aedilis::runtime::PeriodicWorker;

AEDILIS_TEST(periodic_work_is_repeated_until_it_is_stopped) {
	std::atomic<int> runs = 0;
	PeriodicWorker worker(std::chrono::milliseconds(1), [&runs] { ++runs; });
	CHECK(aedilis::testing::wait_until([&runs] { return runs.load() >= 3; }));
	worker.stop();
	const int runs_at_stop = runs.load();
	worker.stop();
	CHECK(runs.load() == runs_at_stop);
}

AEDILIS_TEST(periodic_work_does_not_start_before_the_first_interval) {
	std::atomic<int> runs = 0;
	{
		PeriodicWorker worker(std::chrono::hours(1), [&runs] { ++runs; });
	}	// the destructor does not wait for the interval
	CHECK(runs.load() == 0);
}
