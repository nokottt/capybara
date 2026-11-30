#pragma once

#include <array>
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace capybara {

struct CpuClusterSample {
	char label = 'C';       // 'L' (LITTLE), 'B' (BIG), 'P' (PRIME)
	int firstCore = 0;
	int lastCore = 0;
	int curMhz = 0;
	int capMhz = 0;         // scaling_max_freq (drops when thermal-throttled!)
	int hwMaxMhz = 0;       // cpuinfo_max_freq (factory max)

	int capPercent() const {
		return (hwMaxMhz > 0 && capMhz > 0) ? (capMhz * 100) / hwMaxMhz : 100;
	}
	bool isThrottled() const {
		return hwMaxMhz > 0 && capMhz > 0 && capPercent() < 85;
	}
};

struct DeviceSnapshot {
	bool valid = false;
	uint64_t sampleIndex = 0;

	// CPU clusters (up to 4 clusters: e.g. LITTLE, BIG, PRIME)
	uint32_t clusterCount = 0;
	std::array<CpuClusterSample, 4> clusters{};
	int mainThreadCore = -1;

	// Temperatures in Celsius (-1.0f if sensor unavailable)
	float cpuTempC = -1.0f;
	float gpuTempC = -1.0f;
	float skinTempC = -1.0f;
	float batTempC = -1.0f;

	// Android NDK AThermalManager status
	int thermalStatus = -1;       // 0=NONE, 1=LIGHT, 2=MOD, 3=SEVERE, 4=CRIT, 5=EMERG
	float thermalHeadroom = -1.0f;

	// GPU utilization (Adreno KGSL gpubusy)
	float gpuBusyPct = -1.0f;

	// Process RAM & OS scheduler stats
	uint32_t rssMb = 0;
	uint32_t threadCount = 0;
	uint64_t volCtxtDelta = 0;
	uint64_t nonVolCtxtDelta = 0;

	bool anyClusterThrottled() const {
		for (uint32_t i = 0; i < clusterCount; ++i) {
			if (clusters[i].isThrottled()) return true;
		}
		return false;
	}

	int worstCapPercent() const {
		int worst = 100;
		for (uint32_t i = 0; i < clusterCount; ++i) {
			int p = clusters[i].capPercent();
			if (p < worst) worst = p;
		}
		return worst;
	}

	CpuClusterSample const* primeCluster() const {
		return clusterCount > 0 ? &clusters[clusterCount - 1] : nullptr;
	}

	char const* thermalStatusName() const {
		switch (thermalStatus) {
			case 0: return "NONE";
			case 1: return "LIGHT";
			case 2: return "MODERATE";
			case 3: return "SEVERE";
			case 4: return "CRITICAL";
			case 5: return "EMERGENCY";
			case 6: return "SHUTDOWN";
			default: return "n/a";
		}
	}
};

class DeviceMonitor {
public:
	static DeviceMonitor& get();
	~DeviceMonitor();

	void startSampling();
	void stopSampling();

	// Instant thread-safe copy of latest hardware snapshot (0 sysfs I/O on main thread!)
	DeviceSnapshot latest() const;

	// One-line human-readable status for HUD / report header
	std::string formatCompactHudLine() const;
	std::string formatDetailedHeader() const;

	// Ultra-fast per-thread CPU execution clock (for WallMs vs CpuMs spike diagnosis)
	static double readCurrentThreadCpuMs();
	static int readCurrentCpuCore();

private:
	DeviceMonitor() = default;
	void discoverSensorsOnce();
	void sampleOnce();
	void workerLoop();

	struct ClusterInfo {
		char label = 'C';
		int firstCore = 0;
		int lastCore = 0;
		int hwMaxMhz = 0;
		std::string curFreqPath;
		std::string maxFreqPath;
	};

	bool m_discovered = false;
	std::vector<ClusterInfo> m_clusters;
	std::string m_cpuTempPath;
	std::string m_gpuTempPath;
	std::string m_skinTempPath;
	std::string m_batTempPath;
	bool m_hasKgslBusy = false;

	// Android NDK AThermalManager handle
	void* m_thermalMgr = nullptr;

	// Previous counters for delta computation
	uint64_t m_prevVolCtxt = 0;
	uint64_t m_prevNonVolCtxt = 0;
	bool m_hasPrevCtxt = false;
	float m_lastValidHeadroom = -1.0f;

	mutable std::mutex m_snapMtx;
	DeviceSnapshot m_snapshot{};

	std::mutex m_workerMtx;
	std::condition_variable m_workerCv;
	std::thread m_worker;
	bool m_threadStarted = false;
	bool m_samplingActive = false;
	bool m_stopThread = false;
};

} // namespace capybara
