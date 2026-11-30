#include "LevelTelemetry.hpp"
#include "Config.hpp"
#include "GLAccelerator.hpp"
#include "HardwareRouter.hpp"
#include "SimdMath.hpp"

#include <algorithm>
#include <cctype>
#include <condition_variable>
#include <ctime>
#include <deque>
#include <fmt/format.h>
#include <fstream>
#include <mutex>
#include <thread>

using namespace geode::prelude;

namespace capybara {

namespace {
constexpr size_t kMaxFrameSamples = 120000;
constexpr size_t kMaxBuckets = 240; // 20 minutes of 5-sec buckets

// Dedicated background writer so /sdcard/ FUSE I/O NEVER stalls the main render thread (0.00ms stutter!)
struct AsyncWriteJob {
	std::string dirStr;
	std::string fileName;
	std::string reportText;
	std::string csvLine;
};

class AsyncLogWriter {
public:
	static AsyncLogWriter& get() {
		static AsyncLogWriter instance;
		return instance;
	}

	void enqueue(AsyncWriteJob job) {
		{
			std::lock_guard<std::mutex> lock(m_mtx);
			if (!m_started) {
				m_started = true;
				std::thread([this]() { run(); }).detach();
			}
			if (m_queue.size() >= 8 && job.csvLine.empty()) {
				return;
			}
			m_queue.push_back(std::move(job));
		}
		m_cv.notify_one();
	}

private:
	void run() {
		for (;;) {
			AsyncWriteJob job;
			{
				std::unique_lock<std::mutex> lock(m_mtx);
				m_cv.wait(lock, [this]() { return !m_queue.empty(); });
				job = std::move(m_queue.front());
				m_queue.pop_front();
			}
			try {
				std::string fullPath = job.dirStr + "/" + job.fileName;
				std::string latestPath = job.dirStr + "/latest_level.log";
				{
					std::ofstream ofs(fullPath, std::ios::trunc);
					if (ofs.is_open()) ofs << job.reportText;
				}
				{
					std::ofstream ofs(latestPath, std::ios::trunc);
					if (ofs.is_open()) ofs << job.reportText;
				}
				if (!job.csvLine.empty()) {
					std::string csvStr = job.dirStr + "/history.csv";
					bool needHeader = true;
					{
						std::ifstream check(csvStr, std::ios::binary | std::ios::ate);
						if (check.is_open() && check.tellg() > 0) {
							needHeader = false;
						}
					}
					std::ofstream csv(csvStr, std::ios::app);
					if (csv.is_open()) {
						if (needHeader) {
							csv << "timestamp,level_name,level_id,objects,mode,render_scale,no_glow,no_add,shaders_cfg,particles_cfg,"
							       "duration_s,max_pct,frames,avg_fps,low1_fps,low01_fps,max_ms,drawscene_ms,upd_ms,vis_ms,batch_ms,shdr_ms,part_ms,post_ms,swap_ms,draws,quads,status\n";
						}
						csv << job.csvLine;
					}
				}
			} catch (...) {
			}
		}
	}

	std::mutex m_mtx;
	std::condition_variable m_cv;
	std::deque<AsyncWriteJob> m_queue;
	bool m_started = false;
};

std::string formatWallTimeNow(bool forFileName) {
	std::time_t t = std::time(nullptr);
	std::tm tmBuf{};
#ifdef _WIN32
	localtime_s(&tmBuf, &t);
#else
	localtime_r(&t, &tmBuf);
#endif
	char buf[64];
	if (forFileName) {
		std::strftime(buf, sizeof(buf), "%Y-%m-%d_%H-%M-%S", &tmBuf);
	} else {
		std::strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", &tmBuf);
	}
	return std::string(buf);
}

double computeLowPercentFps(std::vector<float> const& samples, double tailFraction) {
	if (samples.empty()) {
		return 0.0;
	}
	std::vector<float> sorted = samples;
	std::sort(sorted.begin(), sorted.end(), std::greater<float>());
	size_t n = std::max<size_t>(1, static_cast<size_t>(static_cast<double>(sorted.size()) * tailFraction));
	double sum = 0.0;
	for (size_t i = 0; i < n; ++i) {
		sum += sorted[i];
	}
	double avgSlowMs = sum / static_cast<double>(n);
	return avgSlowMs > 0.001 ? (1000.0 / avgSlowMs) : 0.0;
}

double computeMedianFps(std::vector<float> const& samples) {
	if (samples.empty()) {
		return 0.0;
	}
	std::vector<float> sorted = samples;
	size_t mid = sorted.size() / 2;
	std::nth_element(sorted.begin(), sorted.begin() + mid, sorted.end());
	double medMs = sorted[mid];
	return medMs > 0.001 ? (1000.0 / medMs) : 0.0;
}
} // namespace

LevelTelemetry& LevelTelemetry::get() {
	static LevelTelemetry instance;
	return instance;
}

std::string LevelTelemetry::sanitizeFilename(std::string const& s) {
	std::string out;
	out.reserve(std::min<size_t>(s.size(), 32));
	for (unsigned char c : s) {
		if (std::isalnum(c) || c == '-' || c == '_') {
			out.push_back(static_cast<char>(c));
		} else if (c == ' ') {
			out.push_back('_');
		}
		if (out.size() >= 32) {
			break;
		}
	}
	return out.empty() ? "Level" : out;
}

std::string LevelTelemetry::buildSettingsSummary() const {
	bool stock = Settings::isStockBypass();
	return fmt::format(
		"Mode: {} | RenderScale: {}% | RCAS: {}% | Shaders2.2: {} | Particles: {}% | "
		"ForceLDM: {} | NoGlow: {} | BatchFast: {} | PartCull: {} | Ring: {} | Pacer: {}fps",
		stock ? "STOCK_BYPASS" : "CAPYBARA_ON",
		Settings::effectiveRenderScale(),
		Settings::effectiveRcasSharpening(),
		Settings::effectiveShaderResScale(),
		Settings::effectiveParticleScale(),
		Settings::useTurboForceLdm() ? "ON" : "OFF",
		Settings::useTurboNoGlow() ? "ON" : "OFF",
		Settings::useBatchFastPath() ? "ON" : "OFF",
		Settings::useParticleCull() ? "ON" : "OFF",
		Settings::useGpuRing() ? "ON" : "OFF",
		Settings::effectivePacerFps()
	);
}

void LevelTelemetry::beginLevel(PlayLayer* pl) {
	if (m_active) {
		endLevel("switch");
	}
	if (!pl) {
		return;
	}

	m_active = true;
	m_completed = false;
	m_startTime = Clock::now();
	m_nextCheckpointSec = 15.0;

	m_levelName = "Unknown";
	m_levelId = 0;
	m_reportedObjects = 0;
	m_loadedObjects = pl->m_objects ? static_cast<int>(pl->m_objects->count()) : 0;
	m_levelHasLdm = false;
	m_levelLdmEnabled = false;
	m_practiceMode = pl->m_isPracticeMode;
	m_startAttempts = pl->m_attempts;
	m_lastAttempts = pl->m_attempts;
	m_maxPercent = 0.0f;

	if (pl->m_level) {
		if (!pl->m_level->m_levelName.empty()) {
			m_levelName = pl->m_level->m_levelName;
		}
		m_levelId = pl->m_level->m_levelID.value();
		m_reportedObjects = pl->m_level->m_objectCount.value();
		m_levelHasLdm = pl->m_level->m_lowDetailMode;
		m_levelLdmEnabled = pl->m_level->m_lowDetailModeToggled;
	}

	m_frames = 0;
	m_pausedFrames = 0;
	m_frameTimes.clear();
	m_frameTimes.reserve(8192);

	m_histUnder9 = m_hist9to17 = m_hist17to33 = m_hist33to50 = m_hist50to100 = m_histOver100 = 0;

	m_sumFrameMs = m_maxFrameMs = 0.0;
	m_sumDrawSceneMs = m_maxDrawSceneMs = 0.0;
	m_sumPostMs = m_maxPostMs = 0.0;
	m_sumSwapMs = m_maxSwapMs = 0.0;
	m_sumPacerMs = m_maxPacerMs = 0.0;
	m_sumGameUpdateMs = m_maxGameUpdateMs = 0.0;
	m_sumPhaseMs.fill(0.0);
	m_maxPhaseMs.fill(0.0);
	m_sumBatchMs = m_maxBatchMs = 0.0;
	m_sumPartUpdMs = m_maxPartUpdMs = 0.0;
	m_sumPartDrawMs = m_maxPartDrawMs = 0.0;
	m_sumShadersMs = m_maxShadersMs = 0.0;

	m_sumSubsteps = 0; m_maxSubsteps = 0;
	m_sumDraws = 0; m_maxDraws = 0;
	m_sumQuads = 0; m_maxQuads = 0;
	m_sumCulledBatches = 0;
	m_sumCulledParticles = 0;
	m_sumGpuRing = 0;
	m_sumMoved = 0; m_maxMoved = 0;
	m_sumAreaMoved = 0; m_maxAreaMoved = 0;
	m_sumActiveObjs = 0; m_maxActiveObjs = 0;
	m_sumSpawns = 0; m_maxSpawns = 0;

	m_buckets.clear();
	m_worstSpikes.clear();

	m_startTimestampStr = formatWallTimeNow(false);
	std::string fileStamp = formatWallTimeNow(true);
	std::string safeName = sanitizeFilename(m_levelName);

	auto dirPath = Mod::get()->getConfigDir() / "level_logs";
	(void)geode::utils::file::createDirectoryAll(dirPath);
	m_logDir = dirPath.string();
	m_logFileName = fmt::format("{}_{}_id{}.log", fileStamp, safeName, m_levelId);
	m_logPath = (dirPath / m_logFileName).string();

	log::info(
		"[Capybara] Telemetry started: '{}' (ID: {}, Objs: {}/{}, {}) -> {}",
		m_levelName, m_levelId, m_loadedObjects, m_reportedObjects,
		Settings::isStockBypass() ? "STOCK" : "CAPYBARA",
		m_logFileName
	);
}

void LevelTelemetry::markCompleted() {
	if (!m_active) {
		return;
	}
	m_completed = true;
	m_maxPercent = 100.0f;
	writeReport("completed", false);
}

void LevelTelemetry::endLevel(char const* reason) {
	if (!m_active) {
		return;
	}
	m_active = false;

	if (m_frames < 20) {
		return;
	}

	char const* finalStatus = m_completed ? "completed" : (reason ? reason : "quit");
	writeReport(finalStatus, true);
}

void LevelTelemetry::recordFrame(TelemetryFrame f) {
	if (!m_active || f.frameMs <= 0.0 || f.frameMs >= 2000.0) {
		return;
	}

	auto* pl = PlayLayer::get();
	if (!pl) {
		endLevel("detached");
		return;
	}

	m_practiceMode = m_practiceMode || pl->m_isPracticeMode;
	m_lastAttempts = pl->m_attempts;

	if (pl->m_isPaused) {
		m_pausedFrames++;
		return;
	}

	// Sample native GD workload counters (zero overhead: plain integer field reads)
	f.gdMovedCount = pl->m_movedCount;
	f.gdAreaMovedCount = pl->m_areaMovedCount + pl->m_areaScaledCount + pl->m_areaRotatedCount + pl->m_areaColorCount;
	f.gdActiveObjects = pl->m_activeObjectsCount;
	f.gdSpawnCount = pl->m_spawnCount;
	f.gdParticleCount = pl->m_particleCount;

	float pct = std::clamp(pl->getCurrentPercent(), 0.0f, 100.0f);
	if (pct > m_maxPercent) {
		m_maxPercent = pct;
	}

	double elapsedSec = std::chrono::duration<double>(Clock::now() - m_startTime).count();

	m_frames++;
	if (m_frameTimes.size() < kMaxFrameSamples) {
		m_frameTimes.push_back(static_cast<float>(f.frameMs));
	}

	if (f.frameMs < 9.0) m_histUnder9++;
	else if (f.frameMs < 17.2) m_hist9to17++;
	else if (f.frameMs < 33.5) m_hist17to33++;
	else if (f.frameMs < 50.0) m_hist33to50++;
	else if (f.frameMs < 100.0) m_hist50to100++;
	else m_histOver100++;

	auto acc = [](double& sum, double& mx, double v) {
		sum += v;
		if (v > mx) mx = v;
	};
	acc(m_sumFrameMs, m_maxFrameMs, f.frameMs);
	acc(m_sumDrawSceneMs, m_maxDrawSceneMs, f.drawSceneMs);
	acc(m_sumPostMs, m_maxPostMs, f.postProcessMs);
	acc(m_sumSwapMs, m_maxSwapMs, f.swapBuffersMs);
	acc(m_sumPacerMs, m_maxPacerMs, f.pacerMs);
	acc(m_sumGameUpdateMs, m_maxGameUpdateMs, f.gameUpdateMs);
	for (size_t i = 0; i < kUpdatePhaseCount; ++i) {
		acc(m_sumPhaseMs[i], m_maxPhaseMs[i], f.phaseMs[i]);
	}
	acc(m_sumBatchMs, m_maxBatchMs, f.batchDrawMs);
	acc(m_sumPartUpdMs, m_maxPartUpdMs, f.particleUpdateMs);
	acc(m_sumPartDrawMs, m_maxPartDrawMs, f.particleDrawMs);
	acc(m_sumShadersMs, m_maxShadersMs, f.shadersMs);

	m_sumSubsteps += f.commandSubsteps;
	if (f.commandSubsteps > m_maxSubsteps) m_maxSubsteps = f.commandSubsteps;
	m_sumDraws += f.drawCalls;
	if (f.drawCalls > m_maxDraws) m_maxDraws = f.drawCalls;
	m_sumQuads += f.quadsDrawn;
	if (f.quadsDrawn > m_maxQuads) m_maxQuads = f.quadsDrawn;
	m_sumCulledBatches += f.culledBatches;
	m_sumCulledParticles += f.culledParticles;
	m_sumGpuRing += f.gpuRingUploads;

	if (f.gdMovedCount > 0) {
		m_sumMoved += static_cast<uint64_t>(f.gdMovedCount);
		if (f.gdMovedCount > m_maxMoved) m_maxMoved = f.gdMovedCount;
	}
	if (f.gdAreaMovedCount > 0) {
		m_sumAreaMoved += static_cast<uint64_t>(f.gdAreaMovedCount);
		if (f.gdAreaMovedCount > m_maxAreaMoved) m_maxAreaMoved = f.gdAreaMovedCount;
	}
	if (f.gdActiveObjects > 0) {
		m_sumActiveObjs += static_cast<uint64_t>(f.gdActiveObjects);
		if (f.gdActiveObjects > m_maxActiveObjs) m_maxActiveObjs = f.gdActiveObjects;
	}
	if (f.gdSpawnCount > 0) {
		m_sumSpawns += static_cast<uint64_t>(f.gdSpawnCount);
		if (f.gdSpawnCount > m_maxSpawns) m_maxSpawns = f.gdSpawnCount;
	}

	// 5-second timeline bucket (samples CPU clock ONCE per 5s bucket!)
	uint32_t bIdx = static_cast<uint32_t>(elapsedSec / 5.0);
	if (bIdx < kMaxBuckets) {
		if (m_buckets.size() <= bIdx) {
			size_t oldSz = m_buckets.size();
			m_buckets.resize(bIdx + 1);
			auto cpu = HardwareRouter::get().sampleCpuClock();
			for (size_t k = oldSz; k < m_buckets.size(); ++k) {
				m_buckets[k].startSec = static_cast<uint32_t>(k * 5);
				m_buckets[k].cpuCore = cpu.core;
				m_buckets[k].cpuMhz = cpu.curMhz;
				m_buckets[k].primeMhz = cpu.primeMhz;
			}
		}
		auto& b = m_buckets[bIdx];
		b.frames++;
		if (pct > b.maxPercent) b.maxPercent = pct;
		b.sumFrameMs += f.frameMs;
		if (f.frameMs > b.maxFrameMs) b.maxFrameMs = f.frameMs;
		b.sumDrawSceneMs += f.drawSceneMs;
		b.sumGameUpdateMs += f.gameUpdateMs;
		b.sumMoveMs += f.totalMoveMs();
		b.sumVisMs += f.phaseMs[static_cast<size_t>(UpdatePhase::Visibility)];
		b.sumBatchMs += f.batchDrawMs;
		b.sumShadersMs += f.shadersMs;
		b.sumPartMs += (f.particleUpdateMs + f.particleDrawMs);
		b.sumSubsteps += f.commandSubsteps;
		b.sumDraws += f.drawCalls;
		b.sumQuads += f.quadsDrawn;
		if (f.frameMs >= 17.2) b.hitch17++;
		if (f.frameMs >= 33.5) b.hitch33++;
		if (b.frameSamples.size() < 1200) {
			b.frameSamples.push_back(static_cast<float>(f.frameMs));
		}
	}

	// Track top 12 worst spikes (ignore the first 10 warm-up frames)
	if (m_frames > 10 && f.frameMs >= 16.0) {
		if (m_worstSpikes.size() < MAX_SPIKES) {
			m_worstSpikes.push_back(SpikeRecord{ elapsedSec, pct, f });
		} else {
			auto minIt = std::min_element(
				m_worstSpikes.begin(), m_worstSpikes.end(),
				[](SpikeRecord const& a, SpikeRecord const& b) { return a.frame.frameMs < b.frame.frameMs; }
			);
			if (f.frameMs > minIt->frame.frameMs) {
				*minIt = SpikeRecord{ elapsedSec, pct, f };
			}
		}
	}

	if (elapsedSec >= m_nextCheckpointSec) {
		m_nextCheckpointSec = elapsedSec + 15.0;
		writeReport("in_progress", false);
	}
}

void LevelTelemetry::writeReport(char const* status, bool appendCsv) {
	if (m_frames == 0) {
		return;
	}

	const double dFrames = static_cast<double>(m_frames);
	const double durationSec = std::chrono::duration<double>(Clock::now() - m_startTime).count();
	const double avgMs = m_sumFrameMs / dFrames;
	const double avgFps = avgMs > 0.001 ? (1000.0 / avgMs) : 0.0;
	const double medFps = computeMedianFps(m_frameTimes);
	const double low5Fps = computeLowPercentFps(m_frameTimes, 0.05);
	const double low1Fps = computeLowPercentFps(m_frameTimes, 0.01);
	const double low01Fps = computeLowPercentFps(m_frameTimes, 0.001);

	const double avgDrawScene = m_sumDrawSceneMs / dFrames;
	const double avgPost = m_sumPostMs / dFrames;
	const double avgSwap = m_sumSwapMs / dFrames;
	const double avgPacer = m_sumPacerMs / dFrames;
	const double avgUpd = m_sumGameUpdateMs / dFrames;
	const double avgBatch = m_sumBatchMs / dFrames;
	const double avgPartUpd = m_sumPartUpdMs / dFrames;
	const double avgPartDraw = m_sumPartDrawMs / dFrames;
	const double avgShaders = m_sumShadersMs / dFrames;

	auto avgP = [&](UpdatePhase p) { return m_sumPhaseMs[static_cast<size_t>(p)] / dFrames; };
	auto maxP = [&](UpdatePhase p) { return m_maxPhaseMs[static_cast<size_t>(p)]; };

	const double avgVis = avgP(UpdatePhase::Visibility);
	const double avgOtherRender = std::max(0.0, avgDrawScene - (avgUpd + avgBatch + avgPartDraw + avgShaders));
	const double avgWaitOs = std::max(0.0, avgMs - (avgDrawScene + avgPost + avgSwap + avgPacer));
	auto pctOf = [&](uint64_t c) { return (100.0 * static_cast<double>(c)) / dFrames; };

	auto& hw = HardwareRouter::get();
	int attemptsUsed = std::max(1, m_lastAttempts - m_startAttempts + 1);
	bool gdSmoothFix = false;
	bool gdForceSmoothFix = false;
	if (auto* gm = GameManager::sharedState()) {
		gdSmoothFix = gm->getGameVariable("0023");
		gdForceSmoothFix = gm->getGameVariable("0101");
	}

	std::string out;
	out.reserve(10240);

	out += fmt::format(
		"=== Capybara v1.0.0 X-Ray Level Telemetry ===\n"
		"Timestamp: {} | Status: {} | Duration: {:.1f}s\n"
		"Level: \"{}\" (ID: {}) | Objects: {} loaded ({} reported) | LDM: {}/{}\n"
		"Session: MaxProgress: {:.1f}% | Attempts: {} | Practice: {} | Frames: {} (+{} paused)\n"
		"Device: {} | {} | {} threads | SIMD: {} | Tier: {} | Backend: {}\n"
		"CPU & Timing: {} | GD SmoothFix: {}/{}\n"
		"Settings: {}\n\n",
		m_startTimestampStr, status, durationSec,
		m_levelName, m_levelId, m_loadedObjects, m_reportedObjects,
		m_levelHasLdm ? "avail" : "no", m_levelLdmEnabled ? "ON" : "OFF",
		m_maxPercent, attemptsUsed, m_practiceMode ? "YES" : "NO", m_frames, m_pausedFrames,
		hw.gpuRenderer(), hw.glVersion(), hw.cpuThreads(), SimdMath::simdName(), hw.tierName(),
		GLAccelerator::get().backendName(),
		hw.currentCpuStatus(),
		gdSmoothFix ? "ON" : "OFF", gdForceSmoothFix ? "ForceON" : "ForceOFF",
		buildSettingsSummary()
	);

	out += fmt::format(
		"--- 1. FPS & STUTTER SUMMARY ---\n"
		"Avg FPS: {:.1f} ({:.2f} ms) | Median: {:.1f} | 5% Low: {:.1f} | 1% Low: {:.1f} | 0.1% Low: {:.1f} | Worst Frame: {:.2f} ms\n"
		"Frametime Distribution:\n"
		"  < 9ms  (111+ FPS): {:6} ({:5.1f}%)\n"
		"  9-17ms (59-111)  : {:6} ({:5.1f}%)\n"
		"  17-33ms (30-59)  : {:6} ({:5.1f}%)\n"
		"  33-50ms (20-30)  : {:6} ({:5.1f}%)\n"
		"  50-100ms (hitch) : {:6} ({:5.1f}%)\n"
		"  > 100ms (FREEZE) : {:6} ({:5.1f}%)\n\n",
		avgFps, avgMs, medFps, low5Fps, low1Fps, low01Fps, m_maxFrameMs,
		m_histUnder9, pctOf(m_histUnder9),
		m_hist9to17, pctOf(m_hist9to17),
		m_hist17to33, pctOf(m_hist17to33),
		m_hist33to50, pctOf(m_hist33to50),
		m_hist50to100, pctOf(m_hist50to100),
		m_histOver100, pctOf(m_histOver100)
	);

	out += fmt::format(
		"--- 2. EXACT EXCLUSIVE FRAME BUDGET (Avg / Peak ms, 0% double-count) ---\n"
		"  Total Frame-to-Frame   : {:6.2f} ms / {:6.2f} ms\n"
		"  DrawScene (CPU+GL)     : {:6.2f} ms / {:6.2f} ms\n"
		"    |- GameUpdate (100%) : {:6.2f} ms / {:6.2f} ms  (Substeps avg {:.2f}, peak {})\n"
		"    |   |- MoveActions   : {:6.2f} ms / {:6.2f} ms\n"
		"    |   |- RotateActions : {:6.2f} ms / {:6.2f} ms\n"
		"    |   |- TransformAct  : {:6.2f} ms / {:6.2f} ms\n"
		"    |   |- DynamicAct    : {:6.2f} ms / {:6.2f} ms\n"
		"    |   |- FollowAct     : {:6.2f} ms / {:6.2f} ms\n"
		"    |   |- MoveStepOther : {:6.2f} ms / {:6.2f} ms\n"
		"    |   |- AreaActions   : {:6.2f} ms / {:6.2f} ms\n"
		"    |   |- Effects (Mgr) : {:6.2f} ms / {:6.2f} ms\n"
		"    |   |- SpawnTriggers : {:6.2f} ms / {:6.2f} ms\n"
		"    |   |- Collisions    : {:6.2f} ms / {:6.2f} ms\n"
		"    |   |- Visibility    : {:6.2f} ms / {:6.2f} ms\n"
		"    |   |- PostUpdate    : {:6.2f} ms / {:6.2f} ms\n"
		"    |   |- Camera        : {:6.2f} ms / {:6.2f} ms\n"
		"    |   |- GameParticles : {:6.2f} ms / {:6.2f} ms\n"
		"    |   |- ShaderUpdate  : {:6.2f} ms / {:6.2f} ms\n"
		"    |   |- CommandsOther : {:6.2f} ms / {:6.2f} ms\n"
		"    |   |- UpdateOther   : {:6.2f} ms / {:6.2f} ms\n"
		"    |- BatchDraw         : {:6.2f} ms / {:6.2f} ms\n"
		"    |- Shaders (2.2)     : {:6.2f} ms / {:6.2f} ms\n"
		"    |- ParticleUpdate    : {:6.2f} ms / {:6.2f} ms\n"
		"    |- ParticleDraw      : {:6.2f} ms / {:6.2f} ms\n"
		"    |- OtherRender       : {:6.2f} ms (UI/CCDrawNode/clipping/glClear/visit)\n"
		"  PostProcess (FSR/RCAS) : {:6.2f} ms / {:6.2f} ms\n"
		"  SwapBuffers (GL sync)  : {:6.2f} ms / {:6.2f} ms\n"
		"  FramePacer Sleep       : {:6.2f} ms / {:6.2f} ms\n"
		"  VSync / OS / GPU Wait  : {:6.2f} ms\n\n",
		avgMs, m_maxFrameMs,
		avgDrawScene, m_maxDrawSceneMs,
		avgUpd, m_maxGameUpdateMs, static_cast<double>(m_sumSubsteps) / dFrames, m_maxSubsteps,
		avgP(UpdatePhase::MoveActions), maxP(UpdatePhase::MoveActions),
		avgP(UpdatePhase::RotateActions), maxP(UpdatePhase::RotateActions),
		avgP(UpdatePhase::TransformActions), maxP(UpdatePhase::TransformActions),
		avgP(UpdatePhase::DynamicActions), maxP(UpdatePhase::DynamicActions),
		avgP(UpdatePhase::FollowActions), maxP(UpdatePhase::FollowActions),
		avgP(UpdatePhase::MoveStepOther), maxP(UpdatePhase::MoveStepOther),
		avgP(UpdatePhase::AreaActions), maxP(UpdatePhase::AreaActions),
		avgP(UpdatePhase::Effects), maxP(UpdatePhase::Effects),
		avgP(UpdatePhase::SpawnTriggers), maxP(UpdatePhase::SpawnTriggers),
		avgP(UpdatePhase::Collisions), maxP(UpdatePhase::Collisions),
		avgP(UpdatePhase::Visibility), maxP(UpdatePhase::Visibility),
		avgP(UpdatePhase::PostUpdate), maxP(UpdatePhase::PostUpdate),
		avgP(UpdatePhase::Camera), maxP(UpdatePhase::Camera),
		avgP(UpdatePhase::GameParticles), maxP(UpdatePhase::GameParticles),
		avgP(UpdatePhase::ShaderUpdate), maxP(UpdatePhase::ShaderUpdate),
		avgP(UpdatePhase::CommandsOther), maxP(UpdatePhase::CommandsOther),
		avgP(UpdatePhase::UpdateOther), maxP(UpdatePhase::UpdateOther),
		avgBatch, m_maxBatchMs,
		avgShaders, m_maxShadersMs,
		avgPartUpd, m_maxPartUpdMs,
		avgPartDraw, m_maxPartDrawMs,
		avgOtherRender,
		avgPost, m_maxPostMs,
		avgSwap, m_maxSwapMs,
		avgPacer, m_maxPacerMs,
		avgWaitOs
	);

	out += fmt::format(
		"--- 3. ENGINE WORKLOAD COUNTERS (Avg / Peak per frame) ---\n"
		"  Draws: {:.1f} (peak {}) | Quads: {:.0f} (peak {})\n"
		"  GD MovedObjs: {:.0f} (peak {}) | AreaObjs: {:.0f} (peak {}) | ActiveObjs: {:.0f} (peak {}) | Spawns: {:.1f} (peak {})\n"
		"  CulledBatches: {:.1f} | CulledParticles: {:.1f} | GpuRingUploads: {:.1f}\n\n",
		static_cast<double>(m_sumDraws) / dFrames, m_maxDraws,
		static_cast<double>(m_sumQuads) / dFrames, m_maxQuads,
		static_cast<double>(m_sumMoved) / dFrames, m_maxMoved,
		static_cast<double>(m_sumAreaMoved) / dFrames, m_maxAreaMoved,
		static_cast<double>(m_sumActiveObjs) / dFrames, m_maxActiveObjs,
		static_cast<double>(m_sumSpawns) / dFrames, m_maxSpawns,
		static_cast<double>(m_sumCulledBatches) / dFrames,
		static_cast<double>(m_sumCulledParticles) / dFrames,
		static_cast<double>(m_sumGpuRing) / dFrames
	);

	out += "--- 4. 5-SECOND TIMELINE (with CPU Clock) ---\n";
	out += "Time    | Prog | AvgFPS | 1%Low | MaxMs | Upd  | Move | Vis  | Batch | Shdr | Part | Sub | Draws | Quads | CPU(cur/X4) | >17/>33\n";
	for (auto const& b : m_buckets) {
		if (b.frames == 0) continue;
		double bf = static_cast<double>(b.frames);
		double bAvgMs = b.sumFrameMs / bf;
		double bAvgFps = bAvgMs > 0.001 ? (1000.0 / bAvgMs) : 0.0;
		double bLow1 = computeLowPercentFps(b.frameSamples, 0.01);
		std::string cpuStr = (b.cpuMhz > 0)
			? fmt::format("{}/{}", b.cpuMhz, b.primeMhz > 0 ? b.primeMhz : b.cpuMhz)
			: "n/a";
		out += fmt::format(
			"{:3}-{:3}s | {:3.0f}% | {:6.1f} | {:5.1f} | {:5.1f} | {:4.2f} | {:4.2f} | {:4.2f} | {:5.2f} | {:4.2f} | {:4.2f} | {:3.1f} | {:5.0f} | {:5.0f} | {:>11} | {}/{}\n",
			b.startSec, b.startSec + 5, b.maxPercent,
			bAvgFps, bLow1, b.maxFrameMs,
			b.sumGameUpdateMs / bf, b.sumMoveMs / bf, b.sumVisMs / bf,
			b.sumBatchMs / bf, b.sumShadersMs / bf, b.sumPartMs / bf,
			static_cast<double>(b.sumSubsteps) / bf,
			static_cast<double>(b.sumDraws) / bf, static_cast<double>(b.sumQuads) / bf,
			cpuStr,
			b.hitch17, b.hitch33
		);
	}

	if (!m_worstSpikes.empty()) {
		std::vector<SpikeRecord> sortedSpikes = m_worstSpikes;
		std::sort(sortedSpikes.begin(), sortedSpikes.end(), [](SpikeRecord const& a, SpikeRecord const& b) {
			return a.frame.frameMs > b.frame.frameMs;
		});
		out += "\n--- 5. TOP WORST SPIKE / FREEZE FRAMES (X-Ray Breakdown) ---\n";
		out += "  #  |  Time | Prog | TotMs  | Upd   | Sub | Move  | RotXf | Area | Eff  | Spwn | Coll | Vis   | Post | CmdOt | UpdOt | Batch | Moved | ActObj\n";
		for (size_t i = 0; i < sortedSpikes.size(); ++i) {
			auto const& s = sortedSpikes[i];
			auto const& fr = s.frame;
			auto fp = [&](UpdatePhase p) { return fr.phaseMs[static_cast<size_t>(p)]; };
			double rotXf = fp(UpdatePhase::RotateActions) + fp(UpdatePhase::TransformActions) +
			               fp(UpdatePhase::DynamicActions) + fp(UpdatePhase::FollowActions) +
			               fp(UpdatePhase::MoveStepOther);
			double updOt = fp(UpdatePhase::UpdateOther) + fp(UpdatePhase::Camera) +
			               fp(UpdatePhase::GameParticles) + fp(UpdatePhase::ShaderUpdate);
			out += fmt::format(
				" #{:2} | {:4.1f}s | {:3.0f}% | {:6.2f} | {:5.2f} | {:3} | {:5.2f} | {:5.2f} | {:4.2f} | {:4.2f} | {:4.2f} | {:4.2f} | {:5.2f} | {:4.2f} | {:5.2f} | {:5.2f} | {:5.2f} | {:5} | {:6}\n",
				i + 1, s.elapsedSec, s.percent, fr.frameMs,
				fr.gameUpdateMs, fr.commandSubsteps,
				fp(UpdatePhase::MoveActions), rotXf,
				fp(UpdatePhase::AreaActions), fp(UpdatePhase::Effects),
				fp(UpdatePhase::SpawnTriggers), fp(UpdatePhase::Collisions),
				fp(UpdatePhase::Visibility), fp(UpdatePhase::PostUpdate),
				fp(UpdatePhase::CommandsOther), updOt,
				fr.batchDrawMs, fr.gdMovedCount, fr.gdActiveObjects
			);
		}
	}

	m_lastLogPath = m_logPath;
	std::string csvLine;
	if (appendCsv) {
		csvLine = fmt::format(
			"\"{}\",\"{}\",{},{},{},{},{},{},{},{},{:.1f},{:.1f},{},{:.1f},{:.1f},{:.1f},{:.2f},{:.2f},{:.2f},{:.2f},{:.2f},{:.2f},{:.2f},{:.2f},{:.2f},{:.1f},{:.0f},{}\n",
			m_startTimestampStr, sanitizeFilename(m_levelName), m_levelId, m_loadedObjects,
			Settings::isStockBypass() ? "STOCK" : "CAPYBARA",
			Settings::effectiveRenderScale(),
			Settings::useTurboNoGlow() ? 1 : 0,
			0,
			Settings::effectiveShaderResScale(),
			Settings::effectiveParticleScale(),
			durationSec, m_maxPercent, m_frames,
			avgFps, low1Fps, low01Fps, m_maxFrameMs,
			avgDrawScene, avgUpd, avgVis, avgBatch, avgShaders, avgPartUpd + avgPartDraw, avgPost, avgSwap,
			static_cast<double>(m_sumDraws) / dFrames,
			static_cast<double>(m_sumQuads) / dFrames,
			status
		);

		log::info(
			"[Capybara] Level Log SAVED ({}): '{}' {:.1f}s | Avg {:.1f} FPS | 1%Low {:.1f} | Max {:.1f}ms | Upd {:.2f} Vis {:.2f} Batch {:.2f} | -> {}",
			status, m_levelName, durationSec, avgFps, low1Fps, m_maxFrameMs,
			avgUpd, avgVis, avgBatch, m_logFileName
		);
	}

	AsyncLogWriter::get().enqueue(AsyncWriteJob{
		m_logDir,
		m_logFileName,
		std::move(out),
		std::move(csvLine)
	});
}

} // namespace capybara
