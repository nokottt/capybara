#include <Geode/Geode.hpp>
#include <Geode/modify/CCDirector.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/GJEffectManager.hpp>
#include <Geode/modify/PlayLayer.hpp>

#include "core/Config.hpp"
#include "core/HardwareInfo.hpp"
#include "core/ModuleRegistry.hpp"
#include "core/SimdMath.hpp"
#include "modules/BatchTrimModule.hpp"
#include "modules/DesktopGLRingModule.hpp"
#include "modules/FramePacerModule.hpp"
#include "modules/FsrScalerModule.hpp"
#include "modules/NativeLdmModule.hpp"
#include "modules/ParticleModule.hpp"
#include "modules/ShaderFixModule.hpp"
#include "modules/SubstepDecoModule.hpp"
#include "telemetry/Benchmark.hpp"
#include "telemetry/DeviceMonitor.hpp"
#include "telemetry/LevelTelemetry.hpp"
#include "telemetry/Profiler.hpp"

using namespace geode::prelude;
using namespace capybara;

$execute {
	Settings::init();
	SimdMath::detect();
	FramePacerModule::get().init();

	auto& reg = ModuleRegistry::get();
	reg.registerModule(&FsrScalerModule::get());
	reg.registerModule(&ShaderFixModule::get());
	reg.registerModule(&BatchTrimModule::get());
	reg.registerModule(&ParticleModule::get());
	reg.registerModule(&NativeLdmModule::get());
	reg.registerModule(&SubstepDecoModule::get());
	reg.registerModule(&DesktopGLRingModule::get());
	reg.registerModule(&FramePacerModule::get());

	log::info(
		"[Capybara] v1.2.0 Modular Core + SubstepDeco + Deep Phone X-Ray initialized ({} modules registered, SIMD: {}).",
		reg.modules().size(), SimdMath::simdName()
	);
}

// =====================================================================
// Frame Lifecycle (WallMs vs ThreadCpuMs + Module Dispatch)
// =====================================================================
class $modify(CapybaraDirector, CCDirector) {
	void drawScene() {
		Profiler::get().beginFrame();
		HardwareInfo::get().detectGL();
		ModuleRegistry::get().dispatchFrameBegin();

		const double cpuStartMs = DeviceMonitor::readCurrentThreadCpuMs();
		{
			ScopedTimer tScene(&Profiler::addDrawScene);
			CCDirector::drawScene();
		}
		const double cpuEndMs = DeviceMonitor::readCurrentThreadCpuMs();
		if (cpuEndMs >= cpuStartMs) {
			Profiler::get().addThreadCpu(cpuEndMs - cpuStartMs);
		}

		// Safety net if swapBuffers was skipped on a frame + end-of-frame module hooks
		{
			ScopedTimer tPost(&Profiler::addPostProcess);
			FsrScalerModule::get().endScaledPassAndPostProcess();
		}
		DesktopGLRingModule::get().endFrame();
		Profiler::get().endFrame();
		{
			ScopedTimer tPace(&Profiler::addPacer);
			FramePacerModule::get().paceFrame();
		}
	}
};

// =====================================================================
// Exact Hierarchical X-Ray Profiler for GJBaseGameLayer & GJEffectManager
// (Per-frame / per-substep ONLY — ZERO per-sprite TulipHooks!)
// =====================================================================
class $modify(CapybaraBaseGameLayer, GJBaseGameLayer) {
	void update(float dt) {
		ScopedGameUpdateRoot root;
		GJBaseGameLayer::update(dt);
	}

	void processCommands(float dt, bool isHalfTick, bool isLastTick) {
		Profiler::get().incCommandSubstep();
		ScopedUpdatePhase phase(UpdatePhase::CommandsOther);
		GJBaseGameLayer::processCommands(dt, isHalfTick, isLastTick);
	}

	void processMoveActionsStep(float dt, bool visibleFrame) {
		Profiler::get().recordMoveStepCall(visibleFrame);
		ScopedUpdatePhase phase(UpdatePhase::MoveStepOther);
		SubstepDecoModule::get().beginMoveActionsStep(this, visibleFrame);
		GJBaseGameLayer::processMoveActionsStep(dt, visibleFrame);
		SubstepDecoModule::get().endMoveActionsStep(this, visibleFrame);
	}

	void processMoveActions() {
		ScopedUpdatePhase phase(UpdatePhase::MoveActions);
		GJBaseGameLayer::processMoveActions();
	}

	void processRotationActions() {
		ScopedUpdatePhase phase(UpdatePhase::RotateActions);
		GJBaseGameLayer::processRotationActions();
	}

	void processTransformActions(bool visibleFrame) {
		Profiler::get().setMoveStepVisible(visibleFrame);
		ScopedUpdatePhase phase(UpdatePhase::TransformActions);
		GJBaseGameLayer::processTransformActions(visibleFrame);
	}

	void processDynamicObjectActions(int type, float dt) {
		ScopedUpdatePhase phase(UpdatePhase::DynamicActions);
		GJBaseGameLayer::processDynamicObjectActions(type, dt);
	}

	void processFollowActions() {
		ScopedUpdatePhase phase(UpdatePhase::FollowActions);
		GJBaseGameLayer::processFollowActions();
	}

	void processPlayerFollowActions(float dt) {
		ScopedUpdatePhase phase(UpdatePhase::FollowActions);
		GJBaseGameLayer::processPlayerFollowActions(dt);
	}

	void processAdvancedFollowActions(float dt) {
		ScopedUpdatePhase phase(UpdatePhase::FollowActions);
		GJBaseGameLayer::processAdvancedFollowActions(dt);
	}

	void processAreaActions(float dt, bool visibleFrame) {
		ScopedUpdatePhase phase(UpdatePhase::AreaActions);
		GJBaseGameLayer::processAreaActions(dt, visibleFrame);
	}

	int checkCollisions(PlayerObject* object, float dt, bool ignoreDamage) {
		ScopedUpdatePhase phase(UpdatePhase::Collisions);
		return GJBaseGameLayer::checkCollisions(object, dt, ignoreDamage);
	}

	void checkSpawnObjects() {
		ScopedUpdatePhase phase(UpdatePhase::SpawnTriggers);
		GJBaseGameLayer::checkSpawnObjects();
	}

	void updateCamera(float dt) {
		ScopedUpdatePhase phase(UpdatePhase::Camera);
		GJBaseGameLayer::updateCamera(dt);
	}

	void updateParticles(float dt) {
		ScopedUpdatePhase phase(UpdatePhase::GameParticles);
		GJBaseGameLayer::updateParticles(dt);
	}

	void updateShaderLayer(float dt) {
		if (Settings::effectiveShaderResScale() < 0) {
			return;
		}
		ScopedUpdatePhase phase(UpdatePhase::ShaderUpdate);
		GJBaseGameLayer::updateShaderLayer(dt);
	}
};

class $modify(CapybaraEffectManager, GJEffectManager) {
	void updateEffects(float dt) {
		ScopedUpdatePhase phase(UpdatePhase::Effects);
		GJEffectManager::updateEffects(dt);
	}
};

// =====================================================================
// PlayLayer Lifecycle, Native Force LDM, Load-Time NoGlow & X-Ray Hooks
// =====================================================================
class $modify(CapybaraPlayLayer, PlayLayer) {
	struct Fields {
		bool forcedNativeLdm = false;
		bool origLdmToggled = false;
	};

	bool init(GJGameLevel* level, bool dontCreateObjects) {
		m_fields->forcedNativeLdm = false;
		if (level && Settings::useTurboForceLdm()) {
			m_fields->origLdmToggled = level->m_lowDetailModeToggled;
			if (!level->m_lowDetailModeToggled) {
				level->m_lowDetailModeToggled = true;
				m_fields->forcedNativeLdm = true;
			}
		}
		return PlayLayer::init(level, dontCreateObjects);
	}

	void addObject(GameObject* obj) {
		if (obj && Settings::useTurboNoGlow()) {
			obj->m_hasNoGlow = true;
		}
		PlayLayer::addObject(obj);
	}

	void setupHasCompleted() {
		PlayLayer::setupHasCompleted();
		if (m_fields->forcedNativeLdm && m_level) {
			m_level->m_lowDetailModeToggled = m_fields->origLdmToggled;
			m_fields->forcedNativeLdm = false;
		}
		HardwareInfo::get().detectGL();
		ModuleRegistry::get().dispatchGLReady();
		ModuleRegistry::get().dispatchLevelEnter(this);
		Profiler::get().attachOverlay(this);
		LevelTelemetry::get().beginLevel(this);
	}

	void resetLevel() {
		SubstepDecoModule::get().clearPending();
		PlayLayer::resetLevel();
	}

	void updateVisibility(float dt) {
		ScopedUpdatePhase phase(UpdatePhase::Visibility);
		PlayLayer::updateVisibility(dt);
	}

	void postUpdate(float dt) {
		ScopedUpdatePhase phase(UpdatePhase::PostUpdate);
		PlayLayer::postUpdate(dt);
	}

	void levelComplete() {
		PlayLayer::levelComplete();
		LevelTelemetry::get().markCompleted();
	}

	void onQuit() {
		if (m_fields->forcedNativeLdm && m_level) {
			m_level->m_lowDetailModeToggled = m_fields->origLdmToggled;
			m_fields->forcedNativeLdm = false;
		}
		LevelTelemetry::get().endLevel("quit");
		BenchmarkManager::get().abortLevelBenchmark();
		Profiler::get().detachOverlay();
		ModuleRegistry::get().dispatchLevelExit();
		PlayLayer::onQuit();
	}
};
