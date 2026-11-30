#include "HardwareRouter.hpp"
#include "Config.hpp"
#include "SimdMath.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <fmt/format.h>
#include <fstream>
#include <thread>
#include <vector>

#ifdef GEODE_IS_ANDROID
#include <EGL/egl.h>
#include <chrono>
#include <dlfcn.h>
#include <sched.h>
#include <sys/syscall.h>
#include <unistd.h>
#elif defined(GEODE_IS_WINDOWS)
#include <windows.h>
#endif

using namespace geode::prelude;

namespace capybara {

namespace {
std::string toLowerCopy(std::string const& s) {
	std::string out = s;
	for (char& c : out) {
		c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
	}
	return out;
}

#ifdef GEODE_IS_ANDROID
// Android 12+ ADPF (APerformanceHintManager / APerformanceHintSession) dynamically loaded from libandroid.so
using PFN_APerformanceHint_getManager = void* (*)();
using PFN_APerformanceHint_createSession = void* (*)(void* manager, const int32_t* threadIds, size_t size, int64_t initialTargetWorkDurationNanos);
using PFN_APerformanceHint_reportActualWorkDuration = int (*)(void* session, int64_t actualDurationNanos);
using PFN_APerformanceHint_sendHint = int (*)(void* session, int32_t hint);
using PFN_APerformanceHint_notifyWorkloadIncrease = int (*)(void* session, bool cpu, bool gpu, const char* debugName);

PFN_APerformanceHint_getManager fnAdpfGetManager = nullptr;
PFN_APerformanceHint_createSession fnAdpfCreateSession = nullptr;
PFN_APerformanceHint_reportActualWorkDuration fnAdpfReportActual = nullptr;
PFN_APerformanceHint_sendHint fnAdpfSendHint = nullptr;
PFN_APerformanceHint_notifyWorkloadIncrease fnAdpfNotifyIncrease = nullptr;

// SessionHint::CPU_LOAD_UP = 0 in Android NDK performance_hint.h
constexpr int32_t kAdpfHintCpuLoadUp = 0;
constexpr int64_t kAdpfTargetNs = 7'500'000ll; // 7.5 ms tight 120 FPS target -> keeps Snapdragon boosted!
#endif
} // namespace

HardwareRouter& HardwareRouter::get() {
	static HardwareRouter instance;
	return instance;
}

const char* HardwareRouter::tierName() const {
	switch (m_tier) {
		case HardwareTier::UltraHybrid:   return "Ultra Hybrid";
		case HardwareTier::Balanced:      return "Balanced";
		case HardwareTier::MobileHybrid:  return "Mobile Hybrid";
		case HardwareTier::EcoIntegrated: return "Eco / iGPU";
		default:                          return "Detecting";
	}
}

void HardwareRouter::detectGL() {
	if (m_detected) {
		return;
	}
	m_detected = true;

	unsigned int hw = std::thread::hardware_concurrency();
	m_cpuThreads = (hw > 0) ? hw : 4u;

#ifdef GEODE_IS_ANDROID
	// On Android big.LITTLE SoCs (e.g. Snapdragon 8s Gen 3), cap at 4 workers to avoid thermal throttling
	if (m_cpuThreads >= 6u) {
		m_recommendedWorkers = 4u;
	} else if (m_cpuThreads >= 4u) {
		m_recommendedWorkers = 2u;
	} else {
		m_recommendedWorkers = 1u;
	}
#else
	// Leave 2 threads free for GD main thread + FMOD audio + OS/OBS
	if (m_cpuThreads >= 4u) {
		m_recommendedWorkers = std::clamp(m_cpuThreads - 2u, 2u, 6u);
	} else {
		m_recommendedWorkers = 1u;
	}
#endif

	if (auto* r = reinterpret_cast<const char*>(glGetString(GL_RENDERER))) {
		m_gpuRenderer = r;
	}
	if (auto* v = reinterpret_cast<const char*>(glGetString(GL_VENDOR))) {
		m_gpuVendor = v;
	}
	if (auto* ver = reinterpret_cast<const char*>(glGetString(GL_VERSION))) {
		m_glVersion = ver;
		// Works for BOTH desktop ("4.6.0 NVIDIA...") and mobile ("OpenGL ES 3.2 V@0762...")
		const char* p = ver;
		while (*p && !std::isdigit(static_cast<unsigned char>(*p))) {
			++p;
		}
		int maj = 0, min = 0;
		if (*p && std::sscanf(p, "%d.%d", &maj, &min) == 2) {
			m_glMajor = maj;
			m_glMinor = min;
		}
	}

#ifdef GEODE_IS_WINDOWS
	bool hasStorage = wglGetProcAddress("glBufferStorage") != nullptr || wglGetProcAddress("glBufferStorageARB") != nullptr;
	bool hasMapRange = wglGetProcAddress("glMapBufferRange") != nullptr;
	bool hasSync = wglGetProcAddress("glFenceSync") != nullptr && wglGetProcAddress("glClientWaitSync") != nullptr;
	m_hasGL44Persistent = hasStorage && hasMapRange && hasSync;

	bool hasDrawInst = wglGetProcAddress("glDrawArraysInstanced") != nullptr;
	bool hasDivisor = wglGetProcAddress("glVertexAttribDivisor") != nullptr;
	m_hasGL33Instancing = hasDrawInst && hasDivisor && (m_glMajor > 3 || (m_glMajor == 3 && m_glMinor >= 3));
#elif defined(GEODE_IS_ANDROID)
	m_hasGL44Persistent = false;
	bool hasDrawInst = eglGetProcAddress("glDrawArraysInstanced") != nullptr;
	bool hasDivisor = eglGetProcAddress("glVertexAttribDivisor") != nullptr;
	m_hasGL33Instancing = hasDrawInst && hasDivisor && (m_glMajor >= 3);
#else
	m_hasGL44Persistent = false;
	m_hasGL33Instancing = false;
#endif

#ifdef GEODE_IS_ANDROID
	m_isDiscreteGpu = false;
	if (m_hasGL33Instancing && m_cpuThreads >= 6u) {
		m_tier = HardwareTier::MobileHybrid;
	} else {
		m_tier = HardwareTier::EcoIntegrated;
	}
#else
	std::string lowVendor = toLowerCopy(m_gpuVendor);
	std::string lowRend = toLowerCopy(m_gpuRenderer);

	const bool isNvidia = lowVendor.find("nvidia") != std::string::npos || lowRend.find("geforce") != std::string::npos || lowRend.find("rtx") != std::string::npos || lowRend.find("gtx") != std::string::npos;
	const bool isAmdDiscrete = (lowVendor.find("ati") != std::string::npos || lowVendor.find("amd") != std::string::npos) &&
	                           (lowRend.find("rx ") != std::string::npos || lowRend.find("radeon") != std::string::npos) &&
	                           (lowRend.find("vega 8") == std::string::npos && lowRend.find("vega 3") == std::string::npos && lowRend.find("tm) graphics") == std::string::npos);
	const bool isIntelArc = lowRend.find("arc(") != std::string::npos || lowRend.find("arc ") != std::string::npos;
	const bool isSoftware = lowRend.find("microsoft basic") != std::string::npos || lowRend.find("llvmpipe") != std::string::npos;

	m_isDiscreteGpu = !isSoftware && (isNvidia || isAmdDiscrete || isIntelArc);

	if (m_isDiscreteGpu && m_hasGL44Persistent && m_hasGL33Instancing && m_cpuThreads >= 6u) {
		m_tier = HardwareTier::UltraHybrid;
	} else if (!isSoftware && (m_hasGL33Instancing || m_hasGL44Persistent) && m_cpuThreads >= 4u) {
		m_tier = HardwareTier::Balanced;
	} else {
		m_tier = HardwareTier::EcoIntegrated;
	}
#endif

	log::info(
		"[Capybara] HardwareRouter: {} | Vendor: {} | GL {}.{} | {} CPU threads ({} workers) | SIMD: {} | Tier: {}",
		m_gpuRenderer, m_gpuVendor, m_glMajor, m_glMinor, m_cpuThreads, m_recommendedWorkers, SimdMath::simdName(), tierName()
	);

	pinMainThreadToBigCores();
	ensureAdpfSession();
}

void HardwareRouter::ensureAdpfSession() {
#ifdef GEODE_IS_ANDROID
	if (m_adpfInitialized) {
		return;
	}
	m_adpfInitialized = true;

	void* lib = dlopen("libandroid.so", RTLD_NOW);
	if (!lib) {
		return;
	}
	fnAdpfGetManager = reinterpret_cast<PFN_APerformanceHint_getManager>(dlsym(lib, "APerformanceHint_getManager"));
	fnAdpfCreateSession = reinterpret_cast<PFN_APerformanceHint_createSession>(dlsym(lib, "APerformanceHint_createSession"));
	fnAdpfReportActual = reinterpret_cast<PFN_APerformanceHint_reportActualWorkDuration>(dlsym(lib, "APerformanceHint_reportActualWorkDuration"));
	fnAdpfSendHint = reinterpret_cast<PFN_APerformanceHint_sendHint>(dlsym(lib, "APerformanceHint_sendHint"));
	fnAdpfNotifyIncrease = reinterpret_cast<PFN_APerformanceHint_notifyWorkloadIncrease>(dlsym(lib, "APerformanceHint_notifyWorkloadIncrease"));

	if (!fnAdpfGetManager || !fnAdpfCreateSession || !fnAdpfReportActual) {
		return;
	}

	void* mgr = fnAdpfGetManager();
	if (!mgr) {
		return;
	}

	int32_t tid = static_cast<int32_t>(syscall(SYS_gettid));
	m_adpfSession = fnAdpfCreateSession(mgr, &tid, 1, kAdpfTargetNs);
	if (m_adpfSession) {
		m_adpfActive = true;
		log::info(
			"[Capybara] Android ADPF PerformanceHintSession ACTIVE (tid: {}, target: {:.2f}ms, workloadNotify: {})",
			tid, static_cast<double>(kAdpfTargetNs) / 1e6, fnAdpfNotifyIncrease ? "YES" : "NO"
		);
	}
#endif
}

void HardwareRouter::reportAdpfFrameWork(int64_t actualWorkNanos) {
#ifdef GEODE_IS_ANDROID
	if (!Settings::useBigCorePin()) {
		return;
	}
	if (!m_adpfInitialized) {
		ensureAdpfSession();
	}
	if (!m_adpfActive || !m_adpfSession || !fnAdpfReportActual) {
		return;
	}
	// Clamp to sensible ADPF bounds (0.5ms .. 100ms)
	int64_t clamped = std::clamp<int64_t>(actualWorkNanos, 500'000ll, 100'000'000ll);
	fnAdpfReportActual(m_adpfSession, clamped);

	// On heavy frames (> 6.0 ms CPU work), fire an immediate CPU boost hint (throttled to once per 250ms)
	if (clamped >= 6'000'000ll) {
		auto nowNs = std::chrono::duration_cast<std::chrono::nanoseconds>(
			std::chrono::steady_clock::now().time_since_epoch()
		).count();
		if (nowNs - m_adpfLastBoostNs >= 250'000'000ll) {
			m_adpfLastBoostNs = nowNs;
			if (fnAdpfNotifyIncrease) {
				fnAdpfNotifyIncrease(m_adpfSession, true, false, "CapybaraHeavyFrame");
			} else if (fnAdpfSendHint) {
				fnAdpfSendHint(m_adpfSession, kAdpfHintCpuLoadUp);
			}
		}
	}
#else
	(void)actualWorkNanos;
#endif
}

void HardwareRouter::pinMainThreadToBigCores() {
	if (!Settings::useBigCorePin()) {
#ifdef GEODE_IS_ANDROID
		if (m_bigCoresPinned) {
			long nCpus = sysconf(_SC_NPROCESSORS_CONF);
			if (nCpus > 1 && nCpus <= 64) {
				cpu_set_t allMask;
				CPU_ZERO(&allMask);
				for (long i = 0; i < nCpus; ++i) CPU_SET(static_cast<int>(i), &allMask);
				sched_setaffinity(0, sizeof(cpu_set_t), &allMask);
			}
		}
#elif defined(GEODE_IS_WINDOWS)
		if (m_bigCoresPinned) {
			SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_NORMAL);
		}
#endif
		m_bigCoresPinned = false;
		m_bigCoresDesc = "disabled";
		return;
	}

#ifdef GEODE_IS_ANDROID
	long nCpus = sysconf(_SC_NPROCESSORS_CONF);
	if (nCpus <= 1 || nCpus > 64) {
		return;
	}

	std::vector<long> maxFreqs(static_cast<size_t>(nCpus), 0);
	long globalMax = 0;
	for (long i = 0; i < nCpus; ++i) {
		char path[128];
		std::snprintf(path, sizeof(path), "/sys/devices/system/cpu/cpu%ld/cpufreq/cpuinfo_max_freq", i);
		std::ifstream f(path);
		long khz = 0;
		if (f.is_open() && (f >> khz) && khz > 0) {
			maxFreqs[static_cast<size_t>(i)] = khz;
			if (khz > globalMax) globalMax = khz;
		}
	}

	if (globalMax <= 0) {
		return;
	}

	// Keep ALL BIG + PRIME performance cores (>= 75% of max clock), banning tiny LITTLE cores (e.g. A520 2.0GHz)!
	// On Snapdragon 8s Gen 3 (POCO F6): selects cpu3..cpu7 (4x A720 2.8GHz + 1x X4 3.0GHz), bans cpu0..cpu2!
	const long threshold = (globalMax * 75) / 100;
	cpu_set_t mask;
	CPU_ZERO(&mask);
	std::string list;
	int selected = 0;
	for (long i = 0; i < nCpus; ++i) {
		if (maxFreqs[static_cast<size_t>(i)] >= threshold) {
			CPU_SET(static_cast<int>(i), &mask);
			if (!list.empty()) list += ",";
			list += std::to_string(i);
			selected++;
		}
	}

	// Only pin if this really is a heterogeneous big.LITTLE SoC (selected < total) and we have at least 1 BIG core
	if (selected > 0 && selected < nCpus) {
		if (sched_setaffinity(0, sizeof(cpu_set_t), &mask) == 0) {
			bool wasPinned = m_bigCoresPinned;
			m_bigCoresPinned = true;
			m_bigCoresDesc = list;
			if (!wasPinned) {
				log::info(
					"[Capybara] Android BIG/PRIME Core Pinning ACTIVE: pinned GD render thread to cores [{}] (banned LITTLE cores < {} MHz)",
					list, threshold / 1000
				);
			}
		} else {
			m_bigCoresDesc = "setaffinity-denied";
		}
	} else {
		m_bigCoresDesc = "homogeneous";
	}
#elif defined(GEODE_IS_WINDOWS)
	SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);
	m_bigCoresPinned = true;
	m_bigCoresDesc = "ABOVE_NORMAL";
#endif
}

std::string HardwareRouter::currentCpuStatus() const {
#ifdef GEODE_IS_ANDROID
	int cpu = sched_getcpu();
	long curKhz = 0;
	if (cpu >= 0) {
		char path[128];
		std::snprintf(path, sizeof(path), "/sys/devices/system/cpu/cpu%d/cpufreq/scaling_cur_freq", cpu);
		std::ifstream f(path);
		if (f.is_open()) {
			f >> curKhz;
		}
	}
	return fmt::format(
		"Core #{} @ {}MHz (Pin: {} [{}], ADPF: {})",
		cpu, curKhz / 1000, m_bigCoresPinned ? "ON" : "OFF", m_bigCoresDesc,
		m_adpfActive ? "ON" : "OFF"
	);
#else
	return fmt::format("Priority: {}", m_bigCoresDesc);
#endif
}

void HardwareRouter::applyAutoTune() {
	detectGL();

	auto* mod = Mod::get();
	if (!mod) {
		return;
	}

	if (m_tier == HardwareTier::UltraHybrid) {
		mod->setSettingValue<bool>("gpu-ring-buffer", true);
		mod->setSettingValue<bool>("dirty-range-upload", true);
		mod->setSettingValue<bool>("gpu-instancing", true);
		mod->setSettingValue<bool>("cpu-multithread", true);
		mod->setSettingValue<bool>("batch-fastdraw", true);
		mod->setSettingValue<bool>("hsv-color-cache", true);
		mod->setSettingValue<bool>("fast-z-sort", true);
		mod->setSettingValue<bool>("particle-cull", true);
		mod->setSettingValue<bool>("simd-particles", true);
		mod->setSettingValue<bool>("bg-dynamic-fps", true);
		mod->setSettingValue<int64_t>("shader-res-scale", 100);
		mod->setSettingValue<int64_t>("anisotropy-level", 16);
	} else if (m_tier == HardwareTier::MobileHybrid) {
		// Tuned for flagship Android ARM64 SoCs (Snapdragon 8s Gen 3 / Adreno 735):
		// Keep cpu-multithread OFF on big.LITTLE to avoid slow-core spin-wait stutters & thermal throttling!
		mod->setSettingValue<bool>("gpu-ring-buffer", true);
		mod->setSettingValue<bool>("dirty-range-upload", true);
		mod->setSettingValue<bool>("gpu-instancing", m_hasGL33Instancing);
		mod->setSettingValue<bool>("cpu-multithread", false);
		mod->setSettingValue<bool>("batch-fastdraw", true);
		mod->setSettingValue<bool>("hsv-color-cache", true);
		mod->setSettingValue<bool>("fast-z-sort", true);
		mod->setSettingValue<bool>("particle-cull", true);
		mod->setSettingValue<bool>("simd-particles", true);
		mod->setSettingValue<bool>("bg-dynamic-fps", false);
		mod->setSettingValue<int64_t>("shader-res-scale", 75);
		mod->setSettingValue<int64_t>("anisotropy-level", 4);
	} else if (m_tier == HardwareTier::Balanced) {
		mod->setSettingValue<bool>("gpu-ring-buffer", m_hasGL44Persistent);
		mod->setSettingValue<bool>("dirty-range-upload", true);
		mod->setSettingValue<bool>("gpu-instancing", m_hasGL33Instancing);
		mod->setSettingValue<bool>("cpu-multithread", m_cpuThreads >= 4u);
		mod->setSettingValue<bool>("batch-fastdraw", true);
		mod->setSettingValue<bool>("hsv-color-cache", true);
		mod->setSettingValue<bool>("fast-z-sort", true);
		mod->setSettingValue<bool>("particle-cull", true);
		mod->setSettingValue<bool>("simd-particles", true);
		mod->setSettingValue<bool>("bg-dynamic-fps", true);
		mod->setSettingValue<int64_t>("shader-res-scale", 100);
		mod->setSettingValue<int64_t>("anisotropy-level", 8);
	} else {
		mod->setSettingValue<bool>("gpu-ring-buffer", false);
		mod->setSettingValue<bool>("dirty-range-upload", true);
		mod->setSettingValue<bool>("gpu-instancing", false);
		mod->setSettingValue<bool>("cpu-multithread", m_cpuThreads >= 4u);
		mod->setSettingValue<bool>("batch-fastdraw", true);
		mod->setSettingValue<bool>("hsv-color-cache", true);
		mod->setSettingValue<bool>("fast-z-sort", true);
		mod->setSettingValue<bool>("particle-cull", true);
		mod->setSettingValue<bool>("simd-particles", true);
		mod->setSettingValue<bool>("bg-dynamic-fps", true);
		mod->setSettingValue<int64_t>("shader-res-scale", 50);
		mod->setSettingValue<int64_t>("anisotropy-level", 0);
	}

	Settings::reload();
}

} // namespace capybara
