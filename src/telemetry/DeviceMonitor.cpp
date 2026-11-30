#include "telemetry/DeviceMonitor.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <fmt/format.h>
#include <fstream>
#include <map>

#ifdef GEODE_IS_ANDROID
#include <dlfcn.h>
#include <sched.h>
#include <time.h>
#include <unistd.h>
#elif defined(GEODE_IS_WINDOWS)
#include <windows.h>
#include <psapi.h>
#endif

namespace capybara {

namespace {

#ifdef GEODE_IS_ANDROID
using PFN_AThermal_acquireManager = void* (*)();
using PFN_AThermal_releaseManager = void (*)(void*);
using PFN_AThermal_getCurrentThermalStatus = int (*)(void*);
using PFN_AThermal_getThermalHeadroom = float (*)(void*, int);

PFN_AThermal_acquireManager fnThermalAcquire = nullptr;
PFN_AThermal_releaseManager fnThermalRelease = nullptr;
PFN_AThermal_getCurrentThermalStatus fnThermalStatus = nullptr;
PFN_AThermal_getThermalHeadroom fnThermalHeadroom = nullptr;

std::string toLower(std::string s) {
	for (char& c : s) {
		c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
	}
	return s;
}

std::string readTrimmedLine(std::string const& path) {
	std::ifstream f(path);
	std::string line;
	if (f.is_open() && std::getline(f, line)) {
		while (!line.empty() && (line.back() == '\r' || line.back() == '\n' || line.back() == ' ')) {
			line.pop_back();
		}
		return line;
	}
	return {};
}

long readLongFile(std::string const& path) {
	std::ifstream f(path);
	long v = -1;
	if (f.is_open() && (f >> v)) {
		return v;
	}
	return -1;
}

float readTempCelsius(std::string const& path) {
	if (path.empty()) return -1.0f;
	long raw = readLongFile(path);
	if (raw <= 0) return -1.0f;
	// Linux thermal zones report either millidegrees (58600) or decicelsius (458) or degrees (58)
	if (raw > 1000) return static_cast<float>(raw) / 1000.0f;
	if (raw > 150) return static_cast<float>(raw) / 10.0f;
	return static_cast<float>(raw);
}
#endif

} // namespace

DeviceMonitor& DeviceMonitor::get() {
	static DeviceMonitor instance;
	return instance;
}

DeviceMonitor::~DeviceMonitor() {
	{
		std::lock_guard<std::mutex> lock(m_workerMtx);
		m_stopThread = true;
		m_samplingActive = false;
	}
	m_workerCv.notify_all();
	if (m_worker.joinable()) {
		m_worker.join();
	}
#ifdef GEODE_IS_ANDROID
	if (m_thermalMgr && fnThermalRelease) {
		fnThermalRelease(m_thermalMgr);
		m_thermalMgr = nullptr;
	}
#endif
}

double DeviceMonitor::readCurrentThreadCpuMs() {
#ifdef GEODE_IS_ANDROID
	struct timespec ts{};
	if (clock_gettime(CLOCK_THREAD_CPUTIME_ID, &ts) == 0) {
		return static_cast<double>(ts.tv_sec) * 1000.0 + static_cast<double>(ts.tv_nsec) * 1e-6;
	}
	return 0.0;
#elif defined(GEODE_IS_WINDOWS)
	FILETIME createT{}, exitT{}, kernelT{}, userT{};
	if (GetThreadTimes(GetCurrentThread(), &createT, &exitT, &kernelT, &userT)) {
		ULARGE_INTEGER k{}, u{};
		k.LowPart = kernelT.dwLowDateTime;
		k.HighPart = kernelT.dwHighDateTime;
		u.LowPart = userT.dwLowDateTime;
		u.HighPart = userT.dwHighDateTime;
		return static_cast<double>(k.QuadPart + u.QuadPart) * 0.0001; // 100ns -> ms
	}
	return 0.0;
#else
	return 0.0;
#endif
}

int DeviceMonitor::readCurrentCpuCore() {
#ifdef GEODE_IS_ANDROID
	return sched_getcpu();
#else
	return -1;
#endif
}

void DeviceMonitor::discoverSensorsOnce() {
	if (m_discovered) {
		return;
	}
	m_discovered = true;

#ifdef GEODE_IS_ANDROID
	// 1. Discover CPU clusters by grouping cores with the same cpuinfo_max_freq
	long nCpus = sysconf(_SC_NPROCESSORS_CONF);
	if (nCpus > 0 && nCpus <= 64) {
		struct CoreRange {
			int first = 999;
			int last = -1;
		};
		std::map<long, CoreRange> byMaxKhz;
		for (long i = 0; i < nCpus; ++i) {
			std::string maxInfoPath = fmt::format("/sys/devices/system/cpu/cpu{}/cpufreq/cpuinfo_max_freq", i);
			long khz = readLongFile(maxInfoPath);
			if (khz > 0) {
				auto& r = byMaxKhz[khz];
				if (static_cast<int>(i) < r.first) r.first = static_cast<int>(i);
				if (static_cast<int>(i) > r.last) r.last = static_cast<int>(i);
			}
		}

		size_t idx = 0;
		size_t totalClusters = byMaxKhz.size();
		for (auto const& [khz, r] : byMaxKhz) {
			if (m_clusters.size() >= 4) break;
			ClusterInfo ci;
			ci.firstCore = r.first;
			ci.lastCore = r.last;
			ci.hwMaxMhz = static_cast<int>(khz / 1000);
			ci.curFreqPath = fmt::format("/sys/devices/system/cpu/cpu{}/cpufreq/scaling_cur_freq", r.first);
			ci.maxFreqPath = fmt::format("/sys/devices/system/cpu/cpu{}/cpufreq/scaling_max_freq", r.first);
			if (totalClusters == 1) ci.label = 'C';
			else if (totalClusters == 2) ci.label = (idx == 0) ? 'L' : 'B';
			else ci.label = (idx == 0) ? 'L' : (idx + 1 == totalClusters ? 'P' : 'B');
			m_clusters.push_back(std::move(ci));
			idx++;
		}
	}

	// 2. Discover world-readable thermal zones (CPU, GPU, Skin/Board, Battery)
	for (int z = 0; z < 96; ++z) {
		std::string base = fmt::format("/sys/class/thermal/thermal_zone{}", z);
		std::string tempPath = base + "/temp";
		if (readLongFile(tempPath) <= 0) {
			continue;
		}
		std::string type = toLower(readTrimmedLine(base + "/type"));
		if (type.empty()) continue;

		if (m_cpuTempPath.empty() &&
		    (type == "cpuss-0" || type == "cpu-0-0-0" || type.find("cpuss") != std::string::npos ||
		     type.find("soc_thermal") != std::string::npos || type.find("cpu_big") != std::string::npos)) {
			m_cpuTempPath = tempPath;
		} else if (m_gpuTempPath.empty() &&
		           (type == "gpuss-0" || type.find("gpuss") != std::string::npos || type.find("gpu") != std::string::npos)) {
			m_gpuTempPath = tempPath;
		} else if (m_skinTempPath.empty() &&
		           (type == "quiet_therm" || type == "xo-therm" || type.find("skin") != std::string::npos ||
		            type.find("board") != std::string::npos)) {
			m_skinTempPath = tempPath;
		} else if (m_batTempPath.empty() && (type == "battery" || type == "bms")) {
			m_batTempPath = tempPath;
		}
	}

	// 3. Check Adreno KGSL gpubusy readability
	{
		std::ifstream f("/sys/class/kgsl/kgsl-3d0/gpubusy");
		long a = 0, b = 0;
		if (f.is_open() && (f >> a >> b)) {
			m_hasKgslBusy = true;
		}
	}

	// 4. Dynamically load Android 11+ NDK AThermalManager from libandroid.so
	if (void* lib = dlopen("libandroid.so", RTLD_NOW)) {
		fnThermalAcquire = reinterpret_cast<PFN_AThermal_acquireManager>(dlsym(lib, "AThermal_acquireManager"));
		fnThermalRelease = reinterpret_cast<PFN_AThermal_releaseManager>(dlsym(lib, "AThermal_releaseManager"));
		fnThermalStatus = reinterpret_cast<PFN_AThermal_getCurrentThermalStatus>(dlsym(lib, "AThermal_getCurrentThermalStatus"));
		fnThermalHeadroom = reinterpret_cast<PFN_AThermal_getThermalHeadroom>(dlsym(lib, "AThermal_getThermalHeadroom"));
		if (fnThermalAcquire) {
			m_thermalMgr = fnThermalAcquire();
		}
	}
#endif
}

void DeviceMonitor::sampleOnce() {
	discoverSensorsOnce();

	DeviceSnapshot snap{};
	snap.valid = true;

#ifdef GEODE_IS_ANDROID
	snap.clusterCount = static_cast<uint32_t>(std::min<size_t>(m_clusters.size(), 4));
	for (uint32_t i = 0; i < snap.clusterCount; ++i) {
		auto const& ci = m_clusters[i];
		auto& out = snap.clusters[i];
		out.label = ci.label;
		out.firstCore = ci.firstCore;
		out.lastCore = ci.lastCore;
		out.hwMaxMhz = ci.hwMaxMhz;
		long curKhz = readLongFile(ci.curFreqPath);
		long capKhz = readLongFile(ci.maxFreqPath);
		out.curMhz = curKhz > 0 ? static_cast<int>(curKhz / 1000) : 0;
		out.capMhz = capKhz > 0 ? static_cast<int>(capKhz / 1000) : ci.hwMaxMhz;
	}

	snap.cpuTempC = readTempCelsius(m_cpuTempPath);
	snap.gpuTempC = readTempCelsius(m_gpuTempPath);
	snap.skinTempC = readTempCelsius(m_skinTempPath);
	snap.batTempC = readTempCelsius(m_batTempPath);

	if (m_thermalMgr) {
		if (fnThermalStatus) {
			snap.thermalStatus = fnThermalStatus(m_thermalMgr);
		}
		if (fnThermalHeadroom) {
			float hr = fnThermalHeadroom(m_thermalMgr, 10);
			if (std::isfinite(hr) && hr >= 0.0f) {
				m_lastValidHeadroom = hr;
			}
			snap.thermalHeadroom = m_lastValidHeadroom;
		}
	}

	if (m_hasKgslBusy) {
		std::ifstream f("/sys/class/kgsl/kgsl-3d0/gpubusy");
		double busy = 0.0, total = 0.0;
		if (f.is_open() && (f >> busy >> total) && total > 1.0) {
			snap.gpuBusyPct = static_cast<float>(std::clamp((busy / total) * 100.0, 0.0, 100.0));
		}
	}

	// Read process memory & scheduler context switches from /proc/self/status
	{
		std::ifstream f("/proc/self/status");
		std::string line;
		uint64_t vol = 0, nonVol = 0;
		bool gotVol = false, gotNonVol = false;
		while (f.is_open() && std::getline(f, line)) {
			if (line.rfind("VmRSS:", 0) == 0) {
				unsigned long kb = 0;
				if (std::sscanf(line.c_str() + 6, "%lu", &kb) == 1) {
					snap.rssMb = static_cast<uint32_t>(kb / 1024ul);
				}
			} else if (line.rfind("Threads:", 0) == 0) {
				unsigned int th = 0;
				if (std::sscanf(line.c_str() + 8, "%u", &th) == 1) {
					snap.threadCount = th;
				}
			} else if (line.rfind("voluntary_ctxt_switches:", 0) == 0) {
				unsigned long long v = 0;
				if (std::sscanf(line.c_str() + 24, "%llu", &v) == 1) {
					vol = static_cast<uint64_t>(v);
					gotVol = true;
				}
			} else if (line.rfind("nonvoluntary_ctxt_switches:", 0) == 0) {
				unsigned long long v = 0;
				if (std::sscanf(line.c_str() + 27, "%llu", &v) == 1) {
					nonVol = static_cast<uint64_t>(v);
					gotNonVol = true;
				}
			}
		}
		if (gotVol && gotNonVol) {
			if (m_hasPrevCtxt) {
				snap.volCtxtDelta = (vol >= m_prevVolCtxt) ? (vol - m_prevVolCtxt) : 0;
				snap.nonVolCtxtDelta = (nonVol >= m_prevNonVolCtxt) ? (nonVol - m_prevNonVolCtxt) : 0;
			}
			m_prevVolCtxt = vol;
			m_prevNonVolCtxt = nonVol;
			m_hasPrevCtxt = true;
		}
	}
#elif defined(GEODE_IS_WINDOWS)
	PROCESS_MEMORY_COUNTERS pmc{};
	if (GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof(pmc))) {
		snap.rssMb = static_cast<uint32_t>(pmc.WorkingSetSize / (1024ull * 1024ull));
	}
#endif

	std::lock_guard<std::mutex> lock(m_snapMtx);
	snap.sampleIndex = m_snapshot.sampleIndex + 1;
	m_snapshot = snap;
}

void DeviceMonitor::workerLoop() {
	for (;;) {
		{
			std::unique_lock<std::mutex> lock(m_workerMtx);
			m_workerCv.wait(lock, [this]() { return m_stopThread || m_samplingActive; });
			if (m_stopThread) {
				return;
			}
		}

		sampleOnce();

		std::unique_lock<std::mutex> lock(m_workerMtx);
		m_workerCv.wait_for(lock, std::chrono::seconds(2), [this]() {
			return m_stopThread || !m_samplingActive;
		});
	}
}

void DeviceMonitor::startSampling() {
	std::lock_guard<std::mutex> lock(m_workerMtx);
	m_samplingActive = true;
	if (!m_threadStarted) {
		m_threadStarted = true;
		m_worker = std::thread([this]() { workerLoop(); });
	}
	m_workerCv.notify_all();
}

void DeviceMonitor::stopSampling() {
	std::lock_guard<std::mutex> lock(m_workerMtx);
	m_samplingActive = false;
	m_workerCv.notify_all();
}

DeviceSnapshot DeviceMonitor::latest() const {
	std::lock_guard<std::mutex> lock(m_snapMtx);
	return m_snapshot;
}

std::string DeviceMonitor::formatCompactHudLine() const {
	auto s = latest();
	if (!s.valid) {
		return "HW: sampling...";
	}
#ifdef GEODE_IS_ANDROID
	std::string out;
	if (auto* p = s.primeCluster()) {
		out += fmt::format("{}:{}/{}M", p->label, p->curMhz, p->capMhz);
		if (p->isThrottled()) {
			out += fmt::format("[{}%!]", p->capPercent());
		}
	}
	if (s.cpuTempC > 0.f) {
		out += fmt::format(" | CPU:{:.0f}C", s.cpuTempC);
	}
	if (s.batTempC > 0.f) {
		out += fmt::format(" Bat:{:.0f}C", s.batTempC);
	}
	if (s.gpuBusyPct >= 0.f) {
		out += fmt::format(" | GPU:{:.0f}%", s.gpuBusyPct);
	}
	return out.empty() ? "HW: Android" : out;
#else
	return fmt::format("RAM: {}MB", s.rssMb);
#endif
}

std::string DeviceMonitor::formatDetailedHeader() const {
	auto s = latest();
	if (!s.valid) {
		return "No hardware sample yet";
	}
#ifdef GEODE_IS_ANDROID
	std::string clustersStr;
	for (uint32_t i = 0; i < s.clusterCount; ++i) {
		auto const& c = s.clusters[i];
		if (!clustersStr.empty()) clustersStr += " | ";
		clustersStr += fmt::format(
			"{}(c{}-{}): cur {}M / cap {}M / max {}M ({}%)",
			c.label, c.firstCore, c.lastCore, c.curMhz, c.capMhz, c.hwMaxMhz, c.capPercent()
		);
	}
	std::string thermStr = fmt::format(
		"CPU {:.1f}C | GPU {:.1f}C | Skin {:.1f}C | Bat {:.1f}C | AThermal: {} (headroom {:.2f}) | GPU Busy: {:.0f}% | RAM: {}MB ({} thr)",
		s.cpuTempC, s.gpuTempC, s.skinTempC, s.batTempC,
		s.thermalStatusName(), s.thermalHeadroom,
		s.gpuBusyPct, s.rssMb, s.threadCount
	);
	return clustersStr + "\nThermals & Load: " + thermStr;
#else
	return fmt::format("Desktop RAM: {}MB", s.rssMb);
#endif
}

} // namespace capybara
