#include "HardwareRouter.hpp"
#include "Config.hpp"
#include "SimdMath.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <thread>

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

HardwareRouter& HardwareRouter::get() {
	static HardwareRouter instance;
	return instance;
}

const char* HardwareRouter::tierName() const {
	switch (m_tier) {
		case HardwareTier::UltraHybrid:   return "Ultra Hybrid";
		case HardwareTier::Balanced:      return "Balanced";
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
	// Leave 2 threads free for GD main thread + FMOD audio + OS/OBS
	if (m_cpuThreads >= 4u) {
		m_recommendedWorkers = std::clamp(m_cpuThreads - 2u, 2u, 6u);
	} else {
		m_recommendedWorkers = 1u;
	}

	if (auto* r = reinterpret_cast<const char*>(glGetString(GL_RENDERER))) {
		m_gpuRenderer = r;
	}
	if (auto* v = reinterpret_cast<const char*>(glGetString(GL_VENDOR))) {
		m_gpuVendor = v;
	}
	if (auto* ver = reinterpret_cast<const char*>(glGetString(GL_VERSION))) {
		m_glVersion = ver;
		int maj = 0, min = 0;
		if (std::sscanf(ver, "%d.%d", &maj, &min) == 2) {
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
#else
	m_hasGL44Persistent = false;
	m_hasGL33Instancing = false;
#endif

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

	log::info(
		"[Capybara] HardwareRouter: {} | Vendor: {} | GL {}.{} | {} CPU threads ({} workers) | SIMD: {} | Tier: {}",
		m_gpuRenderer, m_gpuVendor, m_glMajor, m_glMinor, m_cpuThreads, m_recommendedWorkers, SimdMath::simdName(), tierName()
	);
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
		mod->setSettingValue<int64_t>("shader-res-scale", 75);
		mod->setSettingValue<int64_t>("anisotropy-level", 4);
	}

	Settings::reload();
}

} // namespace capybara
