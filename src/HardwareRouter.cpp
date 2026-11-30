#include "HardwareRouter.hpp"
#include "SimdMath.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <fmt/format.h>
#include <fstream>
#include <thread>

#ifdef GEODE_IS_ANDROID
#include <sched.h>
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
int readSysfsKhzAsMhz(char const* path) {
	std::ifstream f(path);
	long khz = 0;
	if (f.is_open() && (f >> khz) && khz > 0) {
		return static_cast<int>(khz / 1000);
	}
	return 0;
}
#endif
} // namespace

HardwareRouter& HardwareRouter::get() {
	static HardwareRouter instance;
	return instance;
}

const char* HardwareRouter::tierName() const {
	switch (m_tier) {
		case HardwareTier::DesktopDiscrete:   return "Desktop GPU";
		case HardwareTier::DesktopIntegrated: return "Desktop iGPU";
		case HardwareTier::MobileGLES3:       return "Android GLES3";
		case HardwareTier::MobileLegacy:      return "Android GLES2";
		default:                              return "Detecting";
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
	// Identify the highest-clocked prime core purely for thermal/throttling telemetry
	long nCpus = sysconf(_SC_NPROCESSORS_CONF);
	long bestMaxKhz = 0;
	if (nCpus > 0 && nCpus <= 64) {
		for (long i = 0; i < nCpus; ++i) {
			char path[128];
			std::snprintf(path, sizeof(path), "/sys/devices/system/cpu/cpu%ld/cpufreq/cpuinfo_max_freq", i);
			std::ifstream f(path);
			long khz = 0;
			if (f.is_open() && (f >> khz) && khz >= bestMaxKhz) {
				bestMaxKhz = khz;
				m_primeCoreIndex = static_cast<int>(i);
			}
		}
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

	std::string lowVendor = toLowerCopy(m_gpuVendor);
	std::string lowRend = toLowerCopy(m_gpuRenderer);
	const bool isNvidia = lowVendor.find("nvidia") != std::string::npos || lowRend.find("geforce") != std::string::npos ||
	                      lowRend.find("rtx") != std::string::npos || lowRend.find("gtx") != std::string::npos;
	const bool isAmdDiscrete = (lowVendor.find("ati") != std::string::npos || lowVendor.find("amd") != std::string::npos) &&
	                           (lowRend.find("rx ") != std::string::npos || lowRend.find("radeon") != std::string::npos) &&
	                           (lowRend.find("vega 8") == std::string::npos && lowRend.find("vega 3") == std::string::npos && lowRend.find("tm) graphics") == std::string::npos);
	const bool isIntelArc = lowRend.find("arc(") != std::string::npos || lowRend.find("arc ") != std::string::npos;
	const bool isSoftware = lowRend.find("microsoft basic") != std::string::npos || lowRend.find("llvmpipe") != std::string::npos;

	m_isDiscreteGpu = !isSoftware && (isNvidia || isAmdDiscrete || isIntelArc);
	m_tier = m_isDiscreteGpu ? HardwareTier::DesktopDiscrete : HardwareTier::DesktopIntegrated;
#elif defined(GEODE_IS_ANDROID)
	m_hasGL44Persistent = false;
	m_isDiscreteGpu = false;
	m_tier = (m_glMajor >= 3) ? HardwareTier::MobileGLES3 : HardwareTier::MobileLegacy;
#else
	m_hasGL44Persistent = false;
	m_isDiscreteGpu = false;
	m_tier = HardwareTier::DesktopIntegrated;
#endif

	log::info(
		"[Capybara] Hardware: {} | GL {}.{} | {} threads | SIMD: {} | Tier: {}",
		m_gpuRenderer, m_glMajor, m_glMinor, m_cpuThreads, SimdMath::simdName(), tierName()
	);
}

CpuSample HardwareRouter::sampleCpuClock() const {
	CpuSample s;
#ifdef GEODE_IS_ANDROID
	s.core = sched_getcpu();
	if (s.core >= 0) {
		char path[128];
		std::snprintf(path, sizeof(path), "/sys/devices/system/cpu/cpu%d/cpufreq/scaling_cur_freq", s.core);
		s.curMhz = readSysfsKhzAsMhz(path);
	}
	if (m_primeCoreIndex >= 0) {
		char path[128];
		std::snprintf(path, sizeof(path), "/sys/devices/system/cpu/cpu%d/cpufreq/scaling_cur_freq", m_primeCoreIndex);
		s.primeMhz = readSysfsKhzAsMhz(path);
	}
#endif
	return s;
}

std::string HardwareRouter::currentCpuStatus() const {
#ifdef GEODE_IS_ANDROID
	auto s = sampleCpuClock();
	if (m_primeCoreIndex >= 0 && m_primeCoreIndex != s.core && s.primeMhz > 0) {
		return fmt::format("Core #{} @ {}MHz (Prime #{} @ {}MHz)", s.core, s.curMhz, m_primeCoreIndex, s.primeMhz);
	}
	return fmt::format("Core #{} @ {}MHz", s.core, s.curMhz);
#else
	return fmt::format("{} CPU threads ({})", m_cpuThreads, SimdMath::simdName());
#endif
}

} // namespace capybara
