#pragma once

#include <Geode/Geode.hpp>
#include <array>
#include <chrono>
#include <cstdint>
#include <string>

namespace capybara {

struct FrameMetrics {
	double frameMs = 0.0;
	double drawSceneMs = 0.0;
	double postProcessMs = 0.0;
	double swapBuffersMs = 0.0;
	double pacerMs = 0.0;
	double gameUpdateMs = 0.0;
	double moveActionsMs = 0.0;
	double areaActionsMs = 0.0;
	double visibilityMs = 0.0;
	double batchDrawMs = 0.0;
	double particleUpdateMs = 0.0;
	double particleDrawMs = 0.0;
	double shadersMs = 0.0;

	uint32_t drawCalls = 0;
	uint32_t quadsDrawn = 0;
	uint32_t culledBatches = 0;
	uint32_t culledParticles = 0;
	uint32_t gpuRingUploads = 0;
	uint32_t gpuOrphanUploads = 0;
	uint32_t dirtyRangeUploads = 0;
	uint32_t gpuInstanced = 0;
	uint32_t skippedVirt = 0;
	uint32_t fastTransforms = 0;
	uint32_t fallbackTransforms = 0;
	uint32_t hsvHits = 0;
	uint32_t hsvMisses = 0;
	uint32_t mtJobs = 0;
};

class Profiler {
public:
	using Clock = std::chrono::steady_clock;

	static Profiler& get();

	void beginFrame();
	void endFrame();

	void addDrawScene(double ms) { m_cur.drawSceneMs += ms; }
	void addPostProcess(double ms) { m_cur.postProcessMs += ms; }
	void addSwapBuffers(double ms) { m_cur.swapBuffersMs += ms; }
	void addPacer(double ms) { m_cur.pacerMs += ms; }
	void addGameUpdate(double ms) { m_cur.gameUpdateMs += ms; }
	void addMoveActions(double ms) { m_cur.moveActionsMs += ms; }
	void addAreaActions(double ms) { m_cur.areaActionsMs += ms; }
	void addVisibility(double ms) { m_cur.visibilityMs += ms; }
	void addBatchDraw(double ms) { m_cur.batchDrawMs += ms; }
	void addParticleUpdate(double ms) { m_cur.particleUpdateMs += ms; }
	void addParticleDraw(double ms) { m_cur.particleDrawMs += ms; }
	void addShaders(double ms) { m_cur.shadersMs += ms; }

	void incDrawCall(uint32_t quads) {
		m_cur.drawCalls++;
		m_cur.quadsDrawn += quads;
	}
	void incCulledBatch() { m_cur.culledBatches++; }
	void incCulledParticle() { m_cur.culledParticles++; }
	void incGpuRingUpload() { m_cur.gpuRingUploads++; }
	void incGpuOrphanUpload() { m_cur.gpuOrphanUploads++; }
	void incDirtyRangeUpload() { m_cur.dirtyRangeUploads++; }
	void incGpuInstanced(uint32_t count) {
		m_cur.drawCalls++;
		m_cur.quadsDrawn += count;
		m_cur.gpuInstanced += count;
	}
	void addSkippedVirt(uint32_t n) { m_cur.skippedVirt += n; }
	void addFastTransforms(uint32_t n) { m_cur.fastTransforms += n; }
	void addFallbackTransforms(uint32_t n) { m_cur.fallbackTransforms += n; }
	void incHsvHit() { m_cur.hsvHits++; }
	void incHsvMiss() { m_cur.hsvMisses++; }
	void incMtJob() { m_cur.mtJobs++; }

	void attachOverlay(cocos2d::CCNode* parent);
	void detachOverlay();
	void toggleOverlay();
	void updateOverlayText();

private:
	Profiler() = default;
	void redrawFrametimeGraph();

	Clock::time_point m_frameStart{};
	Clock::time_point m_lastHudUpdate{};
	bool m_hasFrameStart = false;

	FrameMetrics m_cur{};
	FrameMetrics m_smooth{};

	static constexpr size_t HISTORY_SIZE = 120;
	std::array<double, HISTORY_SIZE> m_frameHistory{};
	size_t m_historyPos = 0;
	size_t m_historyCount = 0;

	cocos2d::CCLayerColor* m_overlayBg = nullptr;
	cocos2d::CCLabelBMFont* m_overlayLabel = nullptr;
	cocos2d::CCDrawNode* m_graphNode = nullptr;
};

struct ScopedTimer {
	Profiler::Clock::time_point start;
	void (Profiler::*setter)(double);

	explicit ScopedTimer(void (Profiler::*fn)(double))
		: start(Profiler::Clock::now()), setter(fn) {}

	~ScopedTimer() {
		auto end = Profiler::Clock::now();
		double ms = std::chrono::duration<double, std::milli>(end - start).count();
		(Profiler::get().*setter)(ms);
	}
};

} // namespace capybara
