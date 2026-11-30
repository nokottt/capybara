#include "WorkerPool.hpp"
#include "Config.hpp"
#include "HardwareRouter.hpp"
#include "Profiler.hpp"

#include <algorithm>

#if defined(_MSC_VER) && (defined(_M_X64) || defined(_M_IX86))
#include <immintrin.h>
#define CAPYBARA_CPU_PAUSE() _mm_pause()
#elif defined(__aarch64__)
#define CAPYBARA_CPU_PAUSE() asm volatile("yield" ::: "memory")
#else
#define CAPYBARA_CPU_PAUSE() std::this_thread::yield()
#endif

namespace capybara {

WorkerPool& WorkerPool::get() {
	static WorkerPool instance;
	return instance;
}

WorkerPool::~WorkerPool() {
	shutdown();
}

void WorkerPool::ensureStarted() {
	if (m_started.load(std::memory_order_acquire)) {
		return;
	}

	std::lock_guard<std::mutex> lock(m_mutex);
	if (m_started.load(std::memory_order_relaxed)) {
		return;
	}

	uint32_t target = HardwareRouter::get().recommendedWorkers();
	if (target < 2u) {
		target = 2u;
	}
	if (target > 6u) {
		target = 6u;
	}

	m_stop.store(false, std::memory_order_relaxed);
	m_workers.reserve(target);
	for (uint32_t i = 0; i < target; ++i) {
		m_workers.emplace_back([this, i]() {
			workerLoop(i + 1u);
		});
	}
	m_started.store(true, std::memory_order_release);
}

void WorkerPool::shutdown() {
	if (!m_started.load(std::memory_order_acquire)) {
		return;
	}

	{
		std::lock_guard<std::mutex> lock(m_mutex);
		m_stop.store(true, std::memory_order_release);
		m_generation.fetch_add(1u, std::memory_order_release);
	}
	m_cvStart.notify_all();

	for (auto& t : m_workers) {
		if (t.joinable()) {
			t.join();
		}
	}
	m_workers.clear();
	m_started.store(false, std::memory_order_release);
}

void WorkerPool::workerLoop(uint32_t workerIdx) {
	uint64_t seenGen = 0;
	for (;;) {
		// Fast lock-free spin phase (~20-40us) so back-to-back jobs inside a frame wake in ~50ns with 0 OS syscalls!
		uint64_t curGen = m_generation.load(std::memory_order_acquire);
		if (curGen == seenGen && !m_stop.load(std::memory_order_acquire)) {
			for (int spin = 0; spin < 2000; ++spin) {
				CAPYBARA_CPU_PAUSE();
				curGen = m_generation.load(std::memory_order_acquire);
				if (curGen != seenGen || m_stop.load(std::memory_order_acquire)) {
					break;
				}
			}
		}

		if (curGen == seenGen && !m_stop.load(std::memory_order_acquire)) {
			std::unique_lock<std::mutex> lock(m_mutex);
			m_sleepingWorkers.fetch_add(1u, std::memory_order_seq_cst);
			m_cvStart.wait(lock, [this, seenGen]() {
				return m_generation.load(std::memory_order_seq_cst) != seenGen || m_stop.load(std::memory_order_acquire);
			});
			m_sleepingWorkers.fetch_sub(1u, std::memory_order_seq_cst);
			curGen = m_generation.load(std::memory_order_acquire);
		}

		if (m_stop.load(std::memory_order_acquire)) {
			return;
		}
		seenGen = curGen;

		// Execute dynamic work chunks until exhausted
		auto const* fn = m_currentFn;
		const size_t total = m_totalCount;
		const size_t chunk = m_chunkSize;
		if (fn && chunk > 0) {
			for (;;) {
				size_t start = m_nextChunk.fetch_add(chunk, std::memory_order_relaxed);
				if (start >= total) {
					break;
				}
				size_t end = std::min(start + chunk, total);
				(*fn)(start, end, workerIdx);
			}
		}

		m_activeWorkers.fetch_sub(1u, std::memory_order_release);
	}
}

void WorkerPool::parallelFor(size_t totalCount, size_t minChunk, std::function<void(size_t, size_t, uint32_t)> const& fn) {
	if (totalCount == 0) {
		return;
	}
	if (!Settings::useCpuMultiThread() || totalCount < minChunk * 2u) {
		fn(0, totalCount, 0u);
		return;
	}

	ensureStarted();
	const uint32_t numWorkers = static_cast<uint32_t>(m_workers.size());
	if (numWorkers == 0) {
		fn(0, totalCount, 0u);
		return;
	}

	const size_t totalThreads = static_cast<size_t>(numWorkers) + 1u;
	size_t chunk = (totalCount + totalThreads * 2u - 1u) / (totalThreads * 2u);
	if (chunk < minChunk) {
		chunk = minChunk;
	}

	m_currentFn = &fn;
	m_totalCount = totalCount;
	m_chunkSize = chunk;
	m_nextChunk.store(0, std::memory_order_relaxed);
	m_activeWorkers.store(numWorkers, std::memory_order_release);
	m_generation.fetch_add(1u, std::memory_order_seq_cst);

	// Dekker seq_cst guarantees zero lost wakeups while avoiding OS mutex/CV syscalls when spinning!
	if (m_sleepingWorkers.load(std::memory_order_seq_cst) > 0u) {
		std::lock_guard<std::mutex> lock(m_mutex);
		m_cvStart.notify_all();
	}

	// Main thread participates (workerIdx == 0) so it never sits idle!
	for (;;) {
		size_t start = m_nextChunk.fetch_add(chunk, std::memory_order_relaxed);
		if (start >= totalCount) {
			break;
		}
		size_t end = std::min(start + chunk, totalCount);
		fn(start, end, 0u);
	}

	// Ultra-low-latency spin wait for workers to finish remaining micro-chunks
	while (m_activeWorkers.load(std::memory_order_acquire) != 0u) {
		CAPYBARA_CPU_PAUSE();
	}

	m_currentFn = nullptr;
	Profiler::get().incMtJob();
}

} // namespace capybara
