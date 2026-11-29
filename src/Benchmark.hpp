#pragma once

#include <Geode/Geode.hpp>
#include <cstdint>
#include <string>
#include <vector>

namespace capybara {

struct BenchSummary {
	std::string label;
	uint32_t frameCount = 0;
	double avgFps = 0.0;
	double onePercentLow = 0.0;
	double zeroPointOneLow = 0.0;
	double avgFrameMs = 0.0;
	double avgUpdateMs = 0.0;
	double avgMoveMs = 0.0;
	double avgAreaMs = 0.0;
	double avgVisMs = 0.0;
	double avgBatchMs = 0.0;
	double avgParticleMs = 0.0;
	double avgShadersMs = 0.0;
	double avgDrawCalls = 0.0;
	double avgQuads = 0.0;
};

struct FrameSample {
	double frameMs;
	double updateMs;
	double moveMs;
	double areaMs;
	double visMs;
	double batchMs;
	double particleMs;
	double shadersMs;
	uint32_t drawCalls;
	uint32_t quads;
};

class BenchmarkManager {
public:
	static BenchmarkManager& get();

	// Launch built-in A/B stress scene (Stock vs Capybara)
	void startStressBenchmark();

	// Start/stop 15-second real-level benchmark inside PlayLayer (F10)
	void toggleLevelBenchmark();
	bool isLevelBenchActive() const { return m_levelBenchActive; }
	bool isBusy() const;
	double levelBenchRemainingSec() const;

	// Called once per frame from Profiler::beginFrame
	void recordFrameSample(FrameSample const& sample);

	// Called when PlayLayer quits mid-benchmark
	void abortLevelBenchmark();

	std::string const& lastReportShort() const { return m_lastReportShort; }
	std::string const& lastReportFull() const { return m_lastReportFull; }
	void copyLastReportToClipboard();

	// Helper used by stress scene
	static BenchSummary summarize(std::string const& label, std::vector<FrameSample> const& samples);
	void publishReport(std::string const& shortSummary, std::string const& fullReport, bool showAlert);

private:
	BenchmarkManager() = default;
	void finishLevelBenchmark();

	bool m_levelBenchActive = false;
	double m_levelBenchElapsed = 0.0;
	static constexpr double LEVEL_BENCH_DURATION = 15.0;

	std::string m_levelName;
	int m_levelId = 0;
	int m_levelObjects = 0;
	std::vector<FrameSample> m_levelSamples;

	std::string m_lastReportShort = "No benchmark run yet.\nPress F10 in a level or run Quick Stress Bench!";
	std::string m_lastReportFull;
};

} // namespace capybara
