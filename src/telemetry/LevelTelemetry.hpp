#pragma once

#include "telemetry/DeviceMonitor.hpp"
#include "telemetry/Profiler.hpp"

#include <Geode/Geode.hpp>
#include <array>
#include <chrono>
#include <cstdint>
#include <string>
#include <vector>

namespace capybara {

struct TelemetryFrame {
	double frameMs = 0.0;
	double drawSceneMs = 0.0;
	double threadCpuMs = 0.0;
	double postProcessMs = 0.0;
	double swapBuffersMs = 0.0;
	double pacerMs = 0.0;

	double gameUpdateMs = 0.0;
	std::array<double, kUpdatePhaseCount> phaseMs{};
	uint32_t commandSubsteps = 0;

	// Substep visibility split (visibleFrame=true vs intermediate false)
	double moveVisMs = 0.0;
	double moveInterMs = 0.0;
	double rotVisMs = 0.0;
	double rotInterMs = 0.0;
	double xformVisMs = 0.0;
	double xformInterMs = 0.0;
	uint32_t visMoveSteps = 0;
	uint32_t interMoveSteps = 0;

	double batchDrawMs = 0.0;
	double particleUpdateMs = 0.0;
	double particleDrawMs = 0.0;
	double shadersMs = 0.0;

	uint32_t drawCalls = 0;
	uint32_t quadsDrawn = 0;
	uint32_t culledBatches = 0;
	uint32_t culledParticles = 0;
	uint32_t gpuRingUploads = 0;

	// Native GD per-frame workload counters
	int gdMovedCount = 0;
	int gdAreaMovedCount = 0;
	int gdActiveObjects = 0;
	int gdSpawnCount = 0;
	int gdParticleCount = 0;

	// Phone state at the moment of this frame (from lock-free/background DeviceMonitor snapshot)
	int cpuCore = -1;
	int primeCapMhz = 0;
	int primeCapPct = 100;
	float cpuTempC = -1.0f;
	float batTempC = -1.0f;
	int thermalStatus = -1;

	double totalMoveMs() const {
		return phaseMs[static_cast<size_t>(UpdatePhase::MoveStepOther)] +
		       phaseMs[static_cast<size_t>(UpdatePhase::MoveActions)] +
		       phaseMs[static_cast<size_t>(UpdatePhase::RotateActions)] +
		       phaseMs[static_cast<size_t>(UpdatePhase::TransformActions)] +
		       phaseMs[static_cast<size_t>(UpdatePhase::DynamicActions)] +
		       phaseMs[static_cast<size_t>(UpdatePhase::FollowActions)];
	}
};

class LevelTelemetry {
public:
	static LevelTelemetry& get();

	void beginLevel(PlayLayer* pl);
	void markCompleted();
	void endLevel(char const* reason = "quit");

	void recordFrame(TelemetryFrame f);

	bool isActive() const { return m_active; }
	std::string const& lastLogPath() const { return m_lastLogPath; }

private:
	LevelTelemetry() = default;

	struct TimeBucket {
		uint32_t startSec = 0;
		uint32_t frames = 0;
		float maxPercent = 0.0f;
		DeviceSnapshot hw{};
		double sumFrameMs = 0.0;
		double maxFrameMs = 0.0;
		double sumDrawSceneMs = 0.0;
		double sumThreadCpuMs = 0.0;
		double sumGameUpdateMs = 0.0;
		double sumMoveMs = 0.0;
		double sumVisMs = 0.0;
		double sumBatchMs = 0.0;
		double sumShadersMs = 0.0;
		double sumPartMs = 0.0;
		uint64_t sumSubsteps = 0;
		uint64_t sumDraws = 0;
		uint64_t sumQuads = 0;
		uint32_t hitch17 = 0;
		uint32_t hitch33 = 0;
		std::vector<float> frameSamples;
	};

	struct SpikeRecord {
		double elapsedSec = 0.0;
		float percent = 0.0f;
		TelemetryFrame frame{};
	};

	void writeReport(char const* status, bool appendCsv);
	std::string buildSettingsSummary() const;
	static std::string sanitizeFilename(std::string const& s);
	static char const* phaseName(UpdatePhase p);

	using Clock = std::chrono::steady_clock;

	bool m_active = false;
	bool m_completed = false;
	Clock::time_point m_startTime{};
	double m_nextCheckpointSec = 15.0;

	// Level metadata
	std::string m_levelName;
	int m_levelId = 0;
	int m_reportedObjects = 0;
	int m_loadedObjects = 0;
	bool m_loadedWithForceLdm = false;
	bool m_levelHasLdm = false;
	bool m_levelLdmEnabled = false;

	// One-time level group audit at setupHasCompleted() (0.00ms gameplay overhead!)
	uint32_t m_nonEmptyGroups = 0;
	uint32_t m_groupEntries = 0;
	uint32_t m_staticGroupEntries = 0;
	uint32_t m_staticPureDecoEntries = 0;
	uint32_t m_optimizedGroupEntries = 0;
	uint32_t m_optPureDecoEntries = 0;
	uint32_t m_pureDecoGroupEntries = 0;
	uint32_t m_noTouchGroupEntries = 0;
	bool m_startOptimizationFlag = false;
	bool m_practiceMode = false;
	int m_startAttempts = 0;
	int m_lastAttempts = 0;
	float m_maxPercent = 0.0f;
	std::string m_startTimestampStr;
	std::string m_logDir;
	std::string m_logFileName;
	std::string m_logPath;
	std::string m_lastLogPath;

	// Session totals (excluding paused frames)
	uint64_t m_frames = 0;
	uint64_t m_pausedFrames = 0;
	std::vector<float> m_frameTimes;

	// Frametime distribution histogram
	uint64_t m_histUnder9 = 0;
	uint64_t m_hist9to17 = 0;
	uint64_t m_hist17to33 = 0;
	uint64_t m_hist33to50 = 0;
	uint64_t m_hist50to100 = 0;
	uint64_t m_histOver100 = 0;

	// Sum & Peak timings
	double m_sumFrameMs = 0.0, m_maxFrameMs = 0.0;
	double m_sumDrawSceneMs = 0.0, m_maxDrawSceneMs = 0.0;
	double m_sumThreadCpuMs = 0.0, m_maxThreadCpuMs = 0.0;
	double m_sumPostMs = 0.0, m_maxPostMs = 0.0;
	double m_sumSwapMs = 0.0, m_maxSwapMs = 0.0;
	double m_sumPacerMs = 0.0, m_maxPacerMs = 0.0;
	double m_sumGameUpdateMs = 0.0, m_maxGameUpdateMs = 0.0;
	std::array<double, kUpdatePhaseCount> m_sumPhaseMs{};
	std::array<double, kUpdatePhaseCount> m_maxPhaseMs{};
	double m_sumBatchMs = 0.0, m_maxBatchMs = 0.0;
	double m_sumPartUpdMs = 0.0, m_maxPartUpdMs = 0.0;
	double m_sumPartDrawMs = 0.0, m_maxPartDrawMs = 0.0;
	double m_sumShadersMs = 0.0, m_maxShadersMs = 0.0;

	// Counters & Phone Hardware Session Extremes
	uint64_t m_sumSubsteps = 0; uint32_t m_maxSubsteps = 0;
	double m_sumMoveVisMs = 0.0, m_sumMoveInterMs = 0.0;
	double m_sumRotVisMs = 0.0, m_sumRotInterMs = 0.0;
	double m_sumXformVisMs = 0.0, m_sumXformInterMs = 0.0;
	uint64_t m_sumVisMoveSteps = 0, m_sumInterMoveSteps = 0;
	uint64_t m_sumDraws = 0; uint32_t m_maxDraws = 0;
	uint64_t m_sumQuads = 0; uint32_t m_maxQuads = 0;
	uint64_t m_sumCulledBatches = 0;
	uint64_t m_sumCulledParticles = 0;
	uint64_t m_sumGpuRing = 0;
	uint64_t m_sumMoved = 0; int m_maxMoved = 0;
	uint64_t m_sumAreaMoved = 0; int m_maxAreaMoved = 0;
	uint64_t m_sumActiveObjs = 0; int m_maxActiveObjs = 0;
	uint64_t m_sumSpawns = 0; int m_maxSpawns = 0;

	float m_peakCpuTempC = -1.0f;
	float m_peakGpuTempC = -1.0f;
	float m_peakSkinTempC = -1.0f;
	float m_peakBatTempC = -1.0f;
	int m_worstThermalStatus = -1;
	int m_minPrimeCapPct = 100;
	int m_minPrimeCapMhz = 0;
	int m_primeHwMaxMhz = 0;
	uint32_t m_peakRssMb = 0;
	uint64_t m_totalNonVolCtxt = 0;
	uint64_t m_lastTrackedHwSample = 0;

	// 5-second timeline buckets & top 12 worst spikes
	std::vector<TimeBucket> m_buckets;
	static constexpr size_t MAX_SPIKES = 12;
	std::vector<SpikeRecord> m_worstSpikes;
};

} // namespace capybara
