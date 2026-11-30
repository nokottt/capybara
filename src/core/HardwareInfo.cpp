#include "core/HardwareInfo.hpp"
#include "core/SimdMath.hpp"

#include <cctype>
#include <cstdio>
#include <thread>

#ifdef GEODE_IS_WINDOWS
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
} // namespace

HardwareInfo& HardwareInfo::get() {
	static HardwareInfo instance;
	return instance;
}

const char* HardwareInfo::tierName() const {
	switch (m_tier) {
		case HardwareTier::DesktopDiscrete:   return "Desktop GPU";
		case HardwareTier::DesktopIntegrated: return "Desktop iGPU";
		case HardwareTier::MobileGLES3:       return "Android GLES3";
		case HardwareTier::MobileLegacy:      return "Android GLES2";
		default:                              return "Detecting";
	}
}

void HardwareInfo::detectGL() {
	if (m_detected) {
		return;
	}
	m_detected = true;

	unsigned int hw = std::thread::hardware_concurrency();
	m_cpuThreads = (hw > 0) ? hw : 4u;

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

} // namespace capybara
