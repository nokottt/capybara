#pragma once

#include <Geode/Geode.hpp>
#include <cstdint>
#include <string>

namespace capybara {

enum class HardwareTier {
	Unknown,
	UltraHybrid,   // Dedicated NVIDIA/AMD GL 4.4+ with >= 6 CPU threads (e.g. R5 5600 + RTX 3060)
	Balanced,      // GL 3.3+ capable GPU or mid-range CPU
	MobileHybrid,  // High-end Android ARM64 + GLES 3.0+ (e.g. Snapdragon 8s Gen 3 / Adreno 735)
	EcoIntegrated  // Integrated GPU (Intel UHD/Iris) or older GL / low-end mobile GPU
};

class HardwareRouter {
public:
	static HardwareRouter& get();

	// Call once from an active OpenGL context
	void detectGL();

	// Pins GD's main render/update thread to BIG/PRIME cores on Android (bans slow LITTLE A520 cores!)
	// or raises thread priority on Windows. Safe to re-call on PlayLayer entry.
	void pinMainThreadToBigCores();

	// Android 12+ ADPF (APerformanceHintSession): reports actual CPU work duration every frame
	// so Qualcomm/Android PowerHAL immediately boosts CPU frequency (2.8-3.0 GHz instead of 1.59 GHz)!
	void ensureAdpfSession();
	void reportAdpfFrameWork(int64_t actualWorkNanos);

	// Diagnostic helper for LevelTelemetry: e.g. "Core #7 @ 2803MHz (Pin: ON [3,4,5,6,7], ADPF: ON)"
	std::string currentCpuStatus() const;

	// Applies recommended defaults for the detected hardware tier
	void applyAutoTune();

	HardwareTier tier() const { return m_tier; }
	const char* tierName() const;

	uint32_t cpuThreads() const { return m_cpuThreads; }
	uint32_t recommendedWorkers() const { return m_recommendedWorkers; }

	bool hasGL44Persistent() const { return m_hasGL44Persistent; }
	bool hasGL33Instancing() const { return m_hasGL33Instancing; }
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
	uint32_t m_recommendedWorkers = 2;

	bool m_hasGL44Persistent = false;
	bool m_hasGL33Instancing = false;
	bool m_isDiscreteGpu = false;
	int m_glMajor = 2;
	int m_glMinor = 1;

	std::string m_gpuRenderer = "Detecting...";
	std::string m_gpuVendor = "Unknown";
	std::string m_glVersion = "OpenGL";
	std::string m_bigCoresDesc = "auto";
	bool m_bigCoresPinned = false;
	bool m_adpfInitialized = false;
	bool m_adpfActive = false;
	void* m_adpfSession = nullptr;
	int64_t m_adpfLastBoostNs = 0;
};

} // namespace capybara
