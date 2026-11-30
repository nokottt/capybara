#pragma once

#include <Geode/Geode.hpp>
#include <cstdint>
#include <string>

namespace capybara {

enum class HardwareTier {
	Unknown,
	DesktopDiscrete,
	DesktopIntegrated,
	MobileGLES3,
	MobileLegacy
};

struct CpuSample {
	int core = -1;
	int curMhz = 0;
	int primeMhz = 0;
};

class HardwareRouter {
public:
	static HardwareRouter& get();

	// Call once from an active OpenGL context
	void detectGL();

	// Lightweight diagnostic sample (call once per 5s bucket or report, never per frame)
	CpuSample sampleCpuClock() const;
	std::string currentCpuStatus() const;

	HardwareTier tier() const { return m_tier; }
	const char* tierName() const;

	uint32_t cpuThreads() const { return m_cpuThreads; }
	bool hasGL44Persistent() const { return m_hasGL44Persistent; }
	bool isDiscreteGpu() const { return m_isDiscreteGpu; }
	int glMajor() const { return m_glMajor; }
	int glMinor() const { return m_glMinor; }

	std::string const& gpuRenderer() const { return m_gpuRenderer; }
	std::string const& gpuVendor() const { return m_gpuVendor; }
	std::string const& glVersion() const { return m_glVersion; }

private:
	HardwareRouter() = default;

	bool m_detected = false;
	HardwareTier m_tier = HardwareTier::Unknown;

	uint32_t m_cpuThreads = 1;
	int m_primeCoreIndex = -1;
	bool m_hasGL44Persistent = false;
	bool m_isDiscreteGpu = false;
	int m_glMajor = 2;
	int m_glMinor = 1;

	std::string m_gpuRenderer = "Detecting...";
	std::string m_gpuVendor = "Unknown";
	std::string m_glVersion = "OpenGL";
};

} // namespace capybara
