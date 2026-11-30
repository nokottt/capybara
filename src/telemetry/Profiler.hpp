#pragma once

#include <Geode/Geode.hpp>
#include <array>
#include <chrono>
#include <cstdint>
#include <string>

namespace capybara {

// Exclusive hierarchical breakdown of GJBaseGameLayer::update() — guaranteed 0% double-counting!
enum class UpdatePhase : uint8_t {
	UpdateOther = 0,     // GJBaseGameLayer::update outside timed sub-hooks
	CommandsOther,       // processCommands loop/physics/input outside sub-hooks
	MoveStepOther,       // processMoveActionsStep overhead outside move/rot/xform/dyn/follow
	MoveActions,         // processMoveActions
	RotateActions,       // processRotationActions
	TransformActions,    // processTransformActions
	DynamicActions,      // processDynamicObjectActions
	FollowActions,       // processFollowActions / PlayerFollow / AdvancedFollow
	AreaActions,         // processAreaActions
	Effects,             // GJEffectManager::updateEffects (color/pulse/opacity/spawn/timers)
	SpawnTriggers,       // checkSpawnObjects
	Collisions,          // checkCollisions
	Visibility,          // PlayLayer::updateVisibility
	PostUpdate,          // PlayLayer::postUpdate
	Camera,              // updateCamera
	GameParticles,       // GJBaseGameLayer::updateParticles
	ShaderUpdate,        // updateShaderLayer
	Count
};

constexpr size_t kUpdatePhaseCount = static_cast<size_t>(UpdatePhase::Count);

struct FrameMetrics {
	double frameMs = 0.0;
	double drawSceneMs = 0.0;
	double threadCpuMs = 0.0;     // Exact main-thread CPU execution time (WallMs - CpuMs = OS preemption / GPU sync!)
	double postProcessMs = 0.0;
	double swapBuffersMs = 0.0;
	double pacerMs = 0.0;
	double gameUpdateMs = 0.0;
	double batchDrawMs = 0.0;
	double particleUpdateMs = 0.0;
	double particleDrawMs = 0.0;
	double shadersMs = 0.0;

	std::array<double, kUpdatePhaseCount> phaseMs{};
	uint32_t commandSubsteps = 0;

	// Substep visibility split (visibleFrame=true vs intermediate visibleFrame=false)
	double moveVisMs = 0.0;
	double moveInterMs = 0.0;
	double rotVisMs = 0.0;
	double rotInterMs = 0.0;
	double xformVisMs = 0.0;
	double xformInterMs = 0.0;
	uint32_t visMoveSteps = 0;
	uint32_t interMoveSteps = 0;

	uint32_t drawCalls = 0;
	uint32_t quadsDrawn = 0;
	uint32_t culledBatches = 0;
	uint32_t culledParticles = 0;
	uint32_t gpuRingUploads = 0;

	double totalMoveMs() const {
		return phaseMs[static_cast<size_t>(UpdatePhase::MoveStepOther)] +
		       phaseMs[static_cast<size_t>(UpdatePhase::MoveActions)] +
		       phaseMs[static_cast<size_t>(UpdatePhase::RotateActions)] +
		       phaseMs[static_cast<size_t>(UpdatePhase::TransformActions)] +
		       phaseMs[static_cast<size_t>(UpdatePhase::DynamicActions)] +
		       phaseMs[static_cast<size_t>(UpdatePhase::FollowActions)];
	}
	double areaMs() const { return phaseMs[static_cast<size_t>(UpdatePhase::AreaActions)]; }
	double visibilityMs() const { return phaseMs[static_cast<size_t>(UpdatePhase::Visibility)]; }
};

class Profiler {
public:
	using Clock = std::chrono::steady_clock;

	static Profiler& get();

	void beginFrame();
	void endFrame();

	// Exclusive hierarchical GameUpdate X-Ray stack
	bool beginGameUpdateRoot(Clock::time_point& outRootStart);
	void endGameUpdateRoot(Clock::time_point rootStart);
	bool pushUpdatePhase(UpdatePhase phase);
	void popUpdatePhase();
	void incCommandSubstep() { m_cur.commandSubsteps++; }
	void setMoveStepVisible(bool visibleFrame) { m_curMoveStepVisible = visibleFrame; }
	void recordMoveStepCall(bool visibleFrame) {
		m_curMoveStepVisible = visibleFrame;
		if (visibleFrame) m_cur.visMoveSteps++;
		else m_cur.interMoveSteps++;
	}

	void addDrawScene(double ms) { m_cur.drawSceneMs += ms; }
	void addThreadCpu(double ms) { m_cur.threadCpuMs += ms; }
	void addPostProcess(double ms) { m_cur.postProcessMs += ms; }
	void addSwapBuffers(double ms) { m_cur.swapBuffersMs += ms; }
	void addPacer(double ms) { m_cur.pacerMs += ms; }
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

	void attachOverlay(cocos2d::CCNode* parent);
	void detachOverlay();
	void toggleOverlay();
	void updateOverlayText();

private:
	Profiler() = default;
	void redrawFrametimeGraph();

	struct PhaseStackEntry {
		UpdatePhase phase = UpdatePhase::UpdateOther;
		Clock::time_point resumeTime{};
	};
	static constexpr size_t MAX_PHASE_DEPTH = 16;
	std::array<PhaseStackEntry, MAX_PHASE_DEPTH> m_phaseStack{};
	size_t m_phaseDepth = 0;
	bool m_curMoveStepVisible = true;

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

struct ScopedGameUpdateRoot {
	Profiler::Clock::time_point rootStart{};
	bool active = false;

	ScopedGameUpdateRoot() {
		active = Profiler::get().beginGameUpdateRoot(rootStart);
	}
	~ScopedGameUpdateRoot() {
		if (active) {
			Profiler::get().endGameUpdateRoot(rootStart);
		}
	}
};

struct ScopedUpdatePhase {
	bool active = false;

	explicit ScopedUpdatePhase(UpdatePhase phase) {
		active = Profiler::get().pushUpdatePhase(phase);
	}
	~ScopedUpdatePhase() {
		if (active) {
			Profiler::get().popUpdatePhase();
		}
	}
};

} // namespace capybara
