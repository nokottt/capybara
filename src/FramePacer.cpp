#include "FramePacer.hpp"
#include "Benchmark.hpp"
#include "Config.hpp"

#include <thread>

#ifdef GEODE_IS_WINDOWS
#include <windows.h>
#if defined(_MSC_VER) && (defined(_M_X64) || defined(_M_IX86))
#include <immintrin.h>
#define CAPYBARA_SPIN_PAUSE() _mm_pause()
#else
#define CAPYBARA_SPIN_PAUSE() YieldProcessor()
#endif
#elif defined(__aarch64__)
#define CAPYBARA_SPIN_PAUSE() asm volatile("yield" ::: "memory")
#else
#define CAPYBARA_SPIN_PAUSE() std::this_thread::yield()
#endif

namespace capybara {

namespace {
#ifdef GEODE_IS_WINDOWS
using PFN_timeBeginPeriod = UINT (WINAPI*)(UINT);
using PFN_timeEndPeriod = UINT (WINAPI*)(UINT);
HMODULE g_winmm = nullptr;
PFN_timeBeginPeriod g_timeBeginPeriod = nullptr;
PFN_timeEndPeriod g_timeEndPeriod = nullptr;
#endif
} // namespace

FramePacer& FramePacer::get() {
	static FramePacer instance;
	return instance;
}

FramePacer::~FramePacer() {
	shutdown();
}

void FramePacer::init() {
	if (m_initialized) {
		return;
	}
	m_initialized = true;

#ifdef GEODE_IS_WINDOWS
	g_winmm = LoadLibraryA("winmm.dll");
	if (g_winmm) {
		g_timeBeginPeriod = reinterpret_cast<PFN_timeBeginPeriod>(GetProcAddress(g_winmm, "timeBeginPeriod"));
		g_timeEndPeriod = reinterpret_cast<PFN_timeEndPeriod>(GetProcAddress(g_winmm, "timeEndPeriod"));
		if (g_timeBeginPeriod && g_timeBeginPeriod(1) == 0) {
			m_timerRaised = true;
		}
	}
#endif
}

void FramePacer::shutdown() {
#ifdef GEODE_IS_WINDOWS
	if (m_timerRaised && g_timeEndPeriod) {
		g_timeEndPeriod(1);
		m_timerRaised = false;
	}
#endif
}

bool FramePacer::isGameWindowFocused() {
#ifdef GEODE_IS_WINDOWS
	// Check focus every 15 frames to avoid Win32 syscall overhead
	if ((++m_focusCheckCounter % 15u) != 0u) {
		return m_cachedFocused;
	}
	HWND fg = GetForegroundWindow();
	if (!fg) {
		m_cachedFocused = false;
		return false;
	}
	DWORD fgPid = 0;
	GetWindowThreadProcessId(fg, &fgPid);
	m_cachedFocused = (fgPid == GetCurrentProcessId());
	return m_cachedFocused;
#else
	return true;
#endif
}

void FramePacer::paceFrame() {
	if (!m_initialized) {
		init();
	}

	auto now = std::chrono::steady_clock::now();
	if (!m_hasLastFrame) {
		m_hasLastFrame = true;
		m_lastFrameEnd = now;
		return;
	}

	// Never throttle during active A/B or real-level benchmarks!
	const bool benchmarking = BenchmarkManager::get().isBusy();

	int targetFps = Settings::effectivePacerFps();
#ifdef GEODE_IS_ANDROID
	// On Android (typically 60/90/120Hz VSync), pacing above 115 FPS sleeps right before VSync and causes missed frames!
	if (targetFps >= 120) {
		targetFps = 0;
	}
#endif
	m_bgThrottled = false;

	if (!benchmarking && Settings::useBgDynamicFps() && !isGameWindowFocused()) {
		targetFps = 30;
		m_bgThrottled = true;
	}

	if (targetFps <= 0 || benchmarking) {
		m_lastFrameEnd = now;
		return;
	}

	const double targetNs = 1'000'000'000.0 / static_cast<double>(targetFps);
	auto targetTime = m_lastFrameEnd + std::chrono::nanoseconds(static_cast<int64_t>(targetNs));

	if (now < targetTime) {
		auto remaining = std::chrono::duration_cast<std::chrono::microseconds>(targetTime - now).count();
#ifdef GEODE_IS_ANDROID
		// On mobile, use pure sleep without busy spin-wait to prevent CPU overheating & thermal throttling!
		if (remaining > 500) {
			std::this_thread::sleep_for(std::chrono::microseconds(remaining - 200));
		}
		m_lastFrameEnd = std::chrono::steady_clock::now();
#else
		// On desktop, coarse sleep + short spin-wait gives ±0.05ms rock-solid OBS frame pacing!
		if (remaining > 1800) {
			std::this_thread::sleep_for(std::chrono::microseconds(remaining - 1500));
		}
		while (std::chrono::steady_clock::now() < targetTime) {
			CAPYBARA_SPIN_PAUSE();
		}
		m_lastFrameEnd = targetTime;
#endif
	} else {
		m_lastFrameEnd = now;
	}
}

} // namespace capybara
