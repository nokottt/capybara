#pragma once

#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>

namespace capybara {

class WorkerPool {
public:
	static WorkerPool& get();

	void ensureStarted();
	void shutdown();

	uint32_t workerCount() const { return static_cast<uint32_t>(m_workers.size()); }

	// Executes fn(begin, end, workerIndex) across [0, totalCount).
	// Falls back to single-threaded execution when totalCount < minChunk or MT is disabled.
	void parallelFor(size_t totalCount, size_t minChunk, std::function<void(size_t, size_t, uint32_t)> const& fn);

private:
	WorkerPool() = default;
	~WorkerPool();

	void workerLoop(uint32_t workerIdx);

	std::vector<std::thread> m_workers;
	std::mutex m_mutex;
	std::condition_variable m_cvStart;
	std::atomic<bool> m_started{ false };
	std::atomic<bool> m_stop{ false };

	// Active job state (main thread waits until m_activeWorkers == 0)
	std::atomic<uint64_t> m_generation{ 0 };
	std::function<void(size_t, size_t, uint32_t)> const* m_currentFn = nullptr;
	size_t m_totalCount = 0;
	size_t m_chunkSize = 0;
	std::atomic<size_t> m_nextChunk{ 0 };
	std::atomic<uint32_t> m_activeWorkers{ 0 };
	std::atomic<uint32_t> m_sleepingWorkers{ 0 };
};

} // namespace capybara
