#include <Geode/Geode.hpp>
#include <Geode/modify/CCDirector.hpp>
#include <Geode/modify/CCEGLView.hpp>
#include <Geode/modify/CCEGLViewProtocol.hpp>
#include <Geode/modify/CCKeyboardDispatcher.hpp>
#include <Geode/modify/CCNode.hpp>
#include <Geode/modify/CCParticleSystem.hpp>
#include <Geode/modify/CCParticleSystemQuad.hpp>
#include <Geode/modify/CCSpriteBatchNode.hpp>
#include <Geode/modify/CCTextureAtlas.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/GameToolbox.hpp>
#include <Geode/modify/MenuLayer.hpp>
#include <Geode/modify/OptionsLayer.hpp>
#include <Geode/modify/PauseLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/ShaderLayer.hpp>

#include <algorithm>
#include <cmath>

#include "Benchmark.hpp"
#include "CapybaraPopup.hpp"
#include "ColorCache.hpp"
#include "Config.hpp"
#include "EngineSurgery.hpp"
#include "FramePacer.hpp"
#include "GLAccelerator.hpp"
#include "GpuInstancer.hpp"
#include "GraphicsPipeline.hpp"
#include "HardwareRouter.hpp"
#include "LevelTelemetry.hpp"
#include "Profiler.hpp"
#include "SimdMath.hpp"
#include "WorkerPool.hpp"

using namespace geode::prelude;
using namespace capybara;

$execute {
	Settings::init();
	SimdMath::detect();
	FramePacer::get().init();
	log::info("[Capybara] v0.9.5 Universal ADPF + 60Hz SmartVis + Safe DecoCull initialized (CPU SIMD: {}).", SimdMath::simdName());
}

namespace {
// Creates a native Geometry Dash circular badge with the Capybara icon crisply fitted inside
CCNode* createCapybaraCircleSprite(CircleBaseSize size, float extraScale = 1.0f) {
	CCSprite* icon = CCSprite::create("capybara_icon.png"_spr);
	if (!icon) {
		icon = CCSprite::createWithSpriteFrameName("capybara_icon.png"_spr);
	}
	if (!icon) {
		icon = CCSprite::createWithSpriteFrameName("GJ_optionsBtn02_001.png");
	}
	auto* circle = CircleButtonSprite::create(icon, CircleBaseColor::DarkAqua, size);
	if (circle && icon) {
		auto maxSz = circle->getMaxTopSize();
		auto iconSz = icon->getContentSize();
		if (iconSz.width > 1.f && iconSz.height > 1.f) {
			float fit = std::min((maxSz.width * 0.90f) / iconSz.width, (maxSz.height * 0.90f) / iconSz.height);
			icon->setScale(fit);
		}
		if (extraScale != 1.0f) {
			circle->setScale(extraScale);
		}
	}
	return circle;
}

bool tryAttachToNamedMenu(CCNode* root, char const* menuId, CCMenuItemSpriteExtra* btn) {
	if (!root || !menuId || !btn) {
		return false;
	}
	if (auto* target = root->getChildByID(menuId)) {
		target->addChild(btn);
		target->updateLayout();
		return true;
	}
	return false;
}
} // namespace

// =====================================================================
// 1. UI Entry Points: Native Circular Capybara Icon + F8/F9/F10 Keys
// =====================================================================
class $modify(CapybaraMenuLayer, MenuLayer) {
	bool init() {
		if (!MenuLayer::init()) {
			return false;
		}
		if (Settings::hideMenuButtons.load(std::memory_order_relaxed)) {
			return true;
		}

		auto* btnSpr = createCapybaraCircleSprite(CircleBaseSize::MediumAlt);
		auto* btn = CCMenuItemSpriteExtra::create(btnSpr, this, menu_selector(CapybaraMenuLayer::onCapybaraBtn));
		btn->setID("capybara-menu-btn"_spr);

		// Prefer Geode's standard bottom-menu (next to Geode / Achievements / Options) or right-side-menu
		if (tryAttachToNamedMenu(this, "bottom-menu", btn)) {
			return true;
		}
		if (tryAttachToNamedMenu(this, "right-side-menu", btn)) {
			return true;
		}

		// Clean fallback without node-ids: neat small icon in bottom-right clear area (never overlaps username!)
		btnSpr->setScale(0.82f);
		auto winSize = CCDirector::sharedDirector()->getWinSize();
		auto* menu = CCMenu::create();
		menu->setID("capybara-menu"_spr);
		menu->setPosition({ winSize.width - 30.f, 82.f });
		menu->addChild(btn);
		this->addChild(menu, 100);

		return true;
	}

	void onCapybaraBtn(CCObject*) {
		CapybaraPopup::toggleOpen(0);
	}
};

class $modify(CapybaraOptionsLayer, OptionsLayer) {
	void customSetup() {
		OptionsLayer::customSetup();
		if (Settings::hideMenuButtons.load(std::memory_order_relaxed)) {
			return;
		}

		auto* btnSpr = createCapybaraCircleSprite(CircleBaseSize::Medium, 0.85f);
		auto* btn = CCMenuItemSpriteExtra::create(btnSpr, this, menu_selector(CapybaraOptionsLayer::onCapybaraBtn));
		btn->setID("capybara-options-btn"_spr);

		CCNode* host = m_mainLayer ? static_cast<CCNode*>(m_mainLayer) : static_cast<CCNode*>(this);
		if (tryAttachToNamedMenu(host, "bottom-menu", btn) ||
		    tryAttachToNamedMenu(host, "left-menu", btn) ||
		    tryAttachToNamedMenu(host, "right-menu", btn)) {
			return;
		}

		// Clean fallback: tucked neatly at the bottom-right edge of the Options dialog frame
		auto winSize = CCDirector::sharedDirector()->getWinSize();
		auto* menu = CCMenu::create();
		menu->setID("capybara-options-menu"_spr);
		menu->setPosition({ winSize.width * 0.5f + 178.f, winSize.height * 0.5f - 106.f });
		menu->addChild(btn);
		host->addChild(menu, 100);
	}

	void onCapybaraBtn(CCObject*) {
		CapybaraPopup::toggleOpen(0);
	}
};

class $modify(CapybaraPauseLayer, PauseLayer) {
	void customSetup() {
		PauseLayer::customSetup();
		if (Settings::hideMenuButtons.load(std::memory_order_relaxed)) {
			return;
		}

		auto* btnSpr = createCapybaraCircleSprite(CircleBaseSize::Small, 0.85f);
		auto* btn = CCMenuItemSpriteExtra::create(btnSpr, this, menu_selector(CapybaraPauseLayer::onCapybaraBtn));
		btn->setID("capybara-pause-btn"_spr);

		// Standard Geode mod icon slot in PauseLayer
		if (tryAttachToNamedMenu(this, "left-button-menu", btn) ||
		    tryAttachToNamedMenu(this, "right-button-menu", btn)) {
			return;
		}

		// Clean fallback: bottom-left corner clear of sliders and gameplay buttons
		auto* menu = CCMenu::create();
		menu->setID("capybara-pause-menu"_spr);
		menu->setPosition({ 34.f, 34.f });
		menu->addChild(btn);
		this->addChild(menu, 100);
	}

	void onCapybaraBtn(CCObject*) {
		CapybaraPopup::toggleOpen(0);
	}
};

#ifndef GEODE_IS_ANDROID
class $modify(CapybaraKeyboard, CCKeyboardDispatcher) {
	bool dispatchKeyboardMSG(enumKeyCodes key, bool isKeyDown, bool isKeyRepeat, double timestamp) {
		if (isKeyDown && !isKeyRepeat) {
			if (key == KEY_F8) {
				Profiler::get().toggleOverlay();
			} else if (key == KEY_F9) {
				CapybaraPopup::toggleOpen(0);
			} else if (key == KEY_F10) {
				BenchmarkManager::get().toggleLevelBenchmark();
			}
		}
		return CCKeyboardDispatcher::dispatchKeyboardMSG(key, isKeyDown, isKeyRepeat, timestamp);
	}
};
#endif

// =====================================================================
// 2. Frame Lifecycle, FSR Render Scaler, GPU Rings, RCAS & Frame Pacer
// =====================================================================
class $modify(CapybaraEGLView, CCEGLView) {
	void swapBuffers() {
		// Upscale & RCAS right BEFORE presenting the frame -> 0-frame latency!
		{
			ScopedTimer tPost(&Profiler::addPostProcess);
			GraphicsPipeline::get().endScaledPassAndPostProcess();
		}
		{
			ScopedTimer tSwap(&Profiler::addSwapBuffers);
			CCEGLView::swapBuffers();
		}
	}

#ifdef GEODE_IS_WINDOWS
	void setViewPortInPoints(float x, float y, float w, float h) {
		CCEGLView::setViewPortInPoints(x, y, w, h);
		if (GraphicsPipeline::get().isScalePassActive()) {
			GraphicsPipeline::get().scaleCurrentViewport();
		}
	}

	void setScissorInPoints(float x, float y, float w, float h) {
		CCEGLView::setScissorInPoints(x, y, w, h);
		if (GraphicsPipeline::get().isScalePassActive()) {
			GraphicsPipeline::get().scaleCurrentScissor();
		}
	}
#endif
};

#ifdef GEODE_IS_ANDROID
class $modify(CapybaraEGLViewProtocol, CCEGLViewProtocol) {
	void setViewPortInPoints(float x, float y, float w, float h) {
		CCEGLViewProtocol::setViewPortInPoints(x, y, w, h);
		if (GraphicsPipeline::get().isScalePassActive()) {
			GraphicsPipeline::get().scaleCurrentViewport();
		}
	}

	void setScissorInPoints(float x, float y, float w, float h) {
		CCEGLViewProtocol::setScissorInPoints(x, y, w, h);
		if (GraphicsPipeline::get().isScalePassActive()) {
			GraphicsPipeline::get().scaleCurrentScissor();
		}
	}
};
#endif

class $modify(CapybaraDirector, CCDirector) {
	void applySmoothFix() {
		if (Settings::useAntiSlowMo()) {
			// Block Geometry Dash's Smooth Fix from intentionally forcing slow-motion on lag transitions!
			this->resetSmoothFixCounter();
			return;
		}
		CCDirector::applySmoothFix();
	}

	void drawScene() {
		Profiler::get().beginFrame();
		HardwareRouter::get().detectGL();
		GLAccelerator::get().beginFrame();
		GpuInstancer::get().beginFrame();
		GraphicsPipeline::get().beginScaledPass();

		auto sceneStart = Profiler::Clock::now();
		{
			ScopedTimer tScene(&Profiler::addDrawScene);
			CCDirector::drawScene();
		}
		if (PlayLayer::get() != nullptr) {
			auto workNs = std::chrono::duration_cast<std::chrono::nanoseconds>(
				Profiler::Clock::now() - sceneStart
			).count();
			HardwareRouter::get().reportAdpfFrameWork(workNs);
		}

		// Safety net if swapBuffers was skipped on a frame
		{
			ScopedTimer tPost(&Profiler::addPostProcess);
			GraphicsPipeline::get().endScaledPassAndPostProcess();
		}
		GpuInstancer::get().endFrame();
		GLAccelerator::get().endFrame();
		Profiler::get().endFrame();
		{
			ScopedTimer tPace(&Profiler::addPacer);
			FramePacer::get().paceFrame();
		}
	}
};

// =====================================================================
// 3. Manager-Level Cocos2d-x Surgery & GD 2.2 ShaderLayer Resolution Fix
// =====================================================================
class $modify(CapybaraNode, CCNode) {
	void sortAllChildren() {
		if (EngineSurgery::get().tryFastStableSort(this)) {
			return;
		}
		CCNode::sortAllChildren();
	}
};

class $modify(CapybaraGameToolbox, GameToolbox) {
	static ccColor3B transformColor(ccColor3B const& color, ccHSVValue hsv) {
		ccColor3B cached;
		if (ColorCache::get().tryLookup(color, hsv, cached)) {
			return cached;
		}
		ccColor3B result = GameToolbox::transformColor(color, hsv);
		ColorCache::get().store(color, hsv, result);
		return result;
	}
};

class $modify(CapybaraShaderLayer, ShaderLayer) {
	struct Fields {
		float appliedScale = 0.0f;
	};

	void setupShader(bool reset) {
		m_fields->appliedScale = 0.0f;
		const int scalePct = Settings::effectiveShaderResScale();
		if (scalePct > 0) {
			auto* director = CCDirector::sharedDirector();
			auto* glView = director ? director->getOpenGLView() : nullptr;
			if (director && glView) {
				const float saved = director->m_fContentScaleFactor;
				const float winH = director->getWinSize().height;
				const float frameH = glView->getFrameSize().height;
				if (winH > 1.0f && frameH > 1.0f) {
					const float nativeScale = frameH / winH;
					float targetScale = std::min(saved, nativeScale) * (static_cast<float>(scalePct) / 100.0f);
					targetScale = std::clamp(targetScale, 1.0f, saved);
					if (targetScale < saved - 0.05f) {
						director->m_fContentScaleFactor = targetScale;
						ShaderLayer::setupShader(reset);
						director->m_fContentScaleFactor = saved;
						m_fields->appliedScale = targetScale;
						return;
					}
				}
			}
		}
		ShaderLayer::setupShader(reset);
	}

	void visit() {
		ScopedTimer t(&Profiler::addShaders);
		const int scalePct = Settings::effectiveShaderResScale();
		if (scalePct < 0) {
			// Turbo FPS: bypass 2.2 ShaderLayer FBO effects cleanly without breaking trigger state!
			const bool savedUses = m_state.m_usesShaders;
			m_state.m_usesShaders = false;
			ShaderLayer::visit();
			m_state.m_usesShaders = savedUses;
			GraphicsPipeline::get().reapplyScaledViewport();
			return;
		}
		const float applied = m_fields->appliedScale;
		if (applied > 0.0f) {
			auto* director = CCDirector::sharedDirector();
			const float saved = director->m_fContentScaleFactor;
			director->m_fContentScaleFactor = applied;
			ShaderLayer::visit();
			director->m_fContentScaleFactor = saved;
			GraphicsPipeline::get().reapplyScaledViewport();
			return;
		}
		ShaderLayer::visit();
		GraphicsPipeline::get().reapplyScaledViewport();
	}
};

// =====================================================================
// 4. PlayLayer & GJBaseGameLayer Profiler, Load-Time CPU Surgery & Warmup
// =====================================================================
class $modify(CapybaraBaseGameLayer, GJBaseGameLayer) {
	void update(float dt) {
		static int s_updDepth = 0;
		const bool outer = (s_updDepth++ == 0);
		auto t0 = outer ? Profiler::Clock::now() : Profiler::Clock::time_point{};
		GJBaseGameLayer::update(dt);
		s_updDepth--;
		if (outer) {
			double ms = std::chrono::duration<double, std::milli>(Profiler::Clock::now() - t0).count();
			Profiler::get().addGameUpdate(ms);
		}
	}

	void processMoveActions() {
		static int s_moveDepth = 0;
		const bool outer = (s_moveDepth++ == 0);
		auto t0 = outer ? Profiler::Clock::now() : Profiler::Clock::time_point{};
		GJBaseGameLayer::processMoveActions();
		s_moveDepth--;
		if (outer) {
			double ms = std::chrono::duration<double, std::milli>(Profiler::Clock::now() - t0).count();
			Profiler::get().addMoveActions(ms);
		}
	}

	void processMoveActionsStep(float dt, bool visibleFrame) {
		// processMoveActionsStep calls processMoveActions internally; measure it without double-counting!
		GJBaseGameLayer::processMoveActionsStep(dt, visibleFrame);
	}

	void processRotationActions() {
		ScopedTimer t(&Profiler::addMoveActions);
		GJBaseGameLayer::processRotationActions();
	}

	void processAreaActions(float dt, bool visibleFrame) {
		ScopedTimer t(&Profiler::addAreaActions);
		GJBaseGameLayer::processAreaActions(dt, visibleFrame);
	}
};

class $modify(CapybaraPlayLayer, PlayLayer) {
	struct Fields {
		bool forcedNativeLdm = false;
		bool origLdmToggled = false;
		uint32_t staticDecoCounter = 0;
		float visAccumDt = 0.0f;
		int visGraceFrames = 24;
		float lastVisCamX = -99999.0f;
		float lastVisCamY = -99999.0f;
	};

	bool init(GJGameLevel* level, bool dontCreateObjects) {
		LevelTelemetry::get().resetLoadCounters();
		m_fields->forcedNativeLdm = false;
		m_fields->staticDecoCounter = 0;
		m_fields->visAccumDt = 0.0f;
		m_fields->visGraceFrames = 24;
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
		if (obj) {
			// 1. Optional Turbo CPU: Force LDM skips ONLY pure High-Detail visual decoration at load!
			if (Settings::useTurboForceLdm() &&
			    obj->m_isHighDetail &&
			    !obj->m_isTrigger &&
			    !obj->m_hasGroupParent &&
			    !obj->m_hasGroupParentsString &&
			    obj->m_objectType == GameObjectType::Decoration &&
			    obj->m_classType != GameObjectClassType::Effect) {
				LevelTelemetry::get().incSkippedLdmObject();
				return;
			}

			// 2. Optional Bossfight-Safe Smart Deco Cull:
			// ONLY touches pure static ungrouped filler decoration (m_groupCount == 0)!
			// NEVER touches blocks, hazards, portals, triggers, animated objects, or bossfight parts/lasers!
			const int decoCull = Settings::effectiveDecoCullLevel();
			if (decoCull > 0 &&
			    obj->m_objectType == GameObjectType::Decoration &&
			    obj->m_classType == GameObjectClassType::Game &&
			    !obj->m_isTrigger &&
			    !obj->m_hasGroupParent &&
			    !obj->m_hasGroupParentsString &&
			    obj->m_groupCount == 0) {
				if (decoCull >= 2 || ((m_fields->staticDecoCounter++ & 1u) != 0u)) {
					LevelTelemetry::get().incSkippedLdmObject();
					return;
				}
			}

			// 3. Real load-time NoGlow: stops GD from creating & updating tens of thousands of glow sprites!
			if (Settings::useTurboNoGlow()) {
				obj->m_hasNoGlow = true;
			}

			// 4. Optional Turbo CPU: skip per-frame screen-edge fade/enter math inside updateVisibility!
			if (Settings::useTurboNoFade()) {
				obj->m_isDontFade = true;
				obj->m_isDontEnter = true;
			}
		}
		PlayLayer::addObject(obj);
	}

	void setupHasCompleted() {
		PlayLayer::setupHasCompleted();
		// Restore original level LDM flag now that object creation has finished (never mutates user's save!)
		if (m_fields->forcedNativeLdm && m_level) {
			m_level->m_lowDetailModeToggled = m_fields->origLdmToggled;
			m_fields->forcedNativeLdm = false;
		}
		m_fields->visGraceFrames = 24;
		m_fields->visAccumDt = 0.0f;
		// Pre-warm all GPU/CPU hybrid pipelines, pin BIG/PRIME cores & activate Android ADPF session!
		HardwareRouter::get().detectGL();
		HardwareRouter::get().pinMainThreadToBigCores();
		HardwareRouter::get().ensureAdpfSession();
		GLAccelerator::get().ensureInitialized();
		GpuInstancer::get().ensureInitialized();
		GraphicsPipeline::get().ensureInitialized();
		if (Settings::useCpuMultiThread()) {
			WorkerPool::get().ensureStarted();
		}
		Profiler::get().attachOverlay(this);
		LevelTelemetry::get().beginLevel(this);
	}

	void resetLevel() {
		m_fields->visGraceFrames = 20;
		m_fields->visAccumDt = 0.0f;
		m_fields->lastVisCamX = -99999.0f;
		PlayLayer::resetLevel();
	}

	void updateVisibility(float dt) {
		if (Settings::useSmartVis60Hz() && !m_isPaused) {
			m_fields->visAccumDt += dt;
			auto const& cam = m_gameState.m_cameraPosition;
			const bool camJumped =
				(std::abs(cam.x - m_fields->lastVisCamX) > 22.0f) ||
				(std::abs(cam.y - m_fields->lastVisCamY) > 22.0f);

			if (m_fields->visGraceFrames > 0) {
				m_fields->visGraceFrames--;
			} else if (!camJumped && m_fields->visAccumDt < 0.0155f) {
				// 60Hz Visibility pacing on 120/240Hz screens: skips redundant alternate-frame section scan
				// while physics (240Hz), MoveActions, camera, and BatchDraw stay at full 120/240 FPS!
				return;
			}

			m_fields->lastVisCamX = cam.x;
			m_fields->lastVisCamY = cam.y;
			float runDt = m_fields->visAccumDt;
			m_fields->visAccumDt = 0.0f;
			ScopedTimer t(&Profiler::addVisibility);
			PlayLayer::updateVisibility(runDt);
			return;
		}

		m_fields->visAccumDt = 0.0f;
		ScopedTimer t(&Profiler::addVisibility);
		PlayLayer::updateVisibility(dt);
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
		PlayLayer::onQuit();
	}
};

// =====================================================================
// 5. Empty Batch Fast-Path, Turbo Glow/Additive Skip & Parallel Transform
// =====================================================================
namespace {
inline bool isPlayLayerGlowBatch(PlayLayer* pl, CCSpriteBatchNode* b) {
	return b == pl->m_glowLayerT4 || b == pl->m_glowLayerT3 || b == pl->m_glowLayerT2 ||
	       b == pl->m_glowLayerT1 || b == pl->m_glowLayerB1 || b == pl->m_glowLayerB2 ||
	       b == pl->m_glowLayerB3 || b == pl->m_glowLayerB4 || b == pl->m_glowLayerB5;
}

inline bool isPlayLayerAdditiveBatch(PlayLayer* pl, CCSpriteBatchNode* b) {
	return b == pl->m_gameBlendingLayerT5 || b == pl->m_gameBlendingLayerT4 ||
	       b == pl->m_gameBlendingLayerT3 || b == pl->m_gameBlendingLayerT2 ||
	       b == pl->m_gameBlendingLayerT1 || b == pl->m_gameBlendingLayerB0 ||
	       b == pl->m_gameBlendingLayerB1 || b == pl->m_gameBlendingLayerB2 ||
	       b == pl->m_gameBlendingLayerB3 || b == pl->m_gameBlendingLayerB4 ||
	       b == pl->m_gameBlendingLayerB5 ||
	       b == pl->m_game2BlendingLayerT5 || b == pl->m_game2BlendingLayerT4 ||
	       b == pl->m_game2BlendingLayerT3 || b == pl->m_game2BlendingLayerT2 ||
	       b == pl->m_game2BlendingLayerT1 || b == pl->m_game2BlendingLayerB0 ||
	       b == pl->m_game2BlendingLayerB1 || b == pl->m_game2BlendingLayerB2 ||
	       b == pl->m_game2BlendingLayerB3 || b == pl->m_game2BlendingLayerB4 ||
	       b == pl->m_game2BlendingLayerB5 ||
	       b == pl->m_fireBlendingLayerT5 || b == pl->m_fireBlendingLayerT4 ||
	       b == pl->m_fireBlendingLayerT3 || b == pl->m_fireBlendingLayerT2 ||
	       b == pl->m_fireBlendingLayerT1 || b == pl->m_fireBlendingLayerB0 ||
	       b == pl->m_fireBlendingLayerB1 || b == pl->m_fireBlendingLayerB2 ||
	       b == pl->m_fireBlendingLayerB3 || b == pl->m_fireBlendingLayerB4 ||
	       b == pl->m_fireBlendingLayerB5 ||
	       b == pl->m_particleBlendingLayerT5 || b == pl->m_particleBlendingLayerT4 ||
	       b == pl->m_particleBlendingLayerT3 || b == pl->m_particleBlendingLayerT2 ||
	       b == pl->m_particleBlendingLayerT1 || b == pl->m_particleBlendingLayerB0 ||
	       b == pl->m_particleBlendingLayerB1 || b == pl->m_particleBlendingLayerB2 ||
	       b == pl->m_particleBlendingLayerB3 || b == pl->m_particleBlendingLayerB4 ||
	       b == pl->m_particleBlendingLayerB5;
}
} // namespace

class $modify(CapybaraBatchNode, CCSpriteBatchNode) {
	void draw() {
		if (Settings::useBatchFastPath()) {
			if (!m_bVisible || !m_pobTextureAtlas || m_pobTextureAtlas->getTotalQuads() == 0) {
				Profiler::get().incCulledBatch();
				return;
			}
		}

		// Optional Turbo FPS visual trims (OFF by default -> 0% LDM until toggled by user!)
		if (Settings::useTurboNoGlow() || Settings::useTurboNoAdditive()) {
			if (auto* pl = PlayLayer::get()) {
				if (Settings::useTurboNoGlow() && isPlayLayerGlowBatch(pl, this)) {
					Profiler::get().incCulledBatch();
					return;
				}
				if (Settings::useTurboNoAdditive() && isPlayLayerAdditiveBatch(pl, this)) {
					Profiler::get().incCulledBatch();
					return;
				}
			}
		}

		ScopedTimer t(&Profiler::addBatchDraw);
		if (EngineSurgery::get().tryFastBatchDraw(this)) {
			return;
		}
		CCSpriteBatchNode::draw();
	}
};

// =====================================================================
// 6. TextureAtlas Dirty-Range SubData, Dynamic GPU Ring & Anisotropy
// =====================================================================
class $modify(CapybaraTextureAtlas, CCTextureAtlas) {
	void drawNumberOfQuads(unsigned int n, unsigned int start) {
		if (n == 0) {
			return;
		}
		Profiler::get().incDrawCall(n);

		if (m_pTexture) {
			ccGLBindTexture2D(m_pTexture->getName());
			GraphicsPipeline::get().applyAnisotropy(m_pTexture->getName());
		}

		if (GLAccelerator::get().tryDrawAtlas(this, n, start)) {
			return;
		}

		GLAccelerator::get().tryOrphanAtlas(this);
		CCTextureAtlas::drawNumberOfQuads(n, start);
	}
};

// =====================================================================
// 7. Hybrid GPU Instanced / Persistent Ring Particles + Smart Culling
// =====================================================================
class $modify(CapybaraParticleSystem, CCParticleSystem) {
	bool initWithTotalParticles(unsigned int numberOfParticles, bool noRotation) {
		int scale = Settings::effectiveParticleScale();
		if (scale < 100 && numberOfParticles > 8) {
			unsigned int scaled = static_cast<unsigned int>((numberOfParticles * static_cast<unsigned int>(scale)) / 100u);
			if (scaled < 4u) {
				scaled = 4u;
			}
			numberOfParticles = scaled;
		}
		return CCParticleSystem::initWithTotalParticles(numberOfParticles, noRotation);
	}

	void update(float dt) {
		if (Settings::effectiveParticleScale() == 0) {
			Profiler::get().incCulledParticle();
			return;
		}
		if (Settings::useParticleCull()) {
			if ((!m_bIsActive || !m_bVisible) && m_uParticleCount == 0) {
				Profiler::get().incCulledParticle();
				return;
			}
		}

		ScopedTimer t(&Profiler::addParticleUpdate);
		CCParticleSystem::update(dt);
	}
};

class $modify(CapybaraParticleQuad, CCParticleSystemQuad) {
	struct Fields {
		bool skippedPostStep = false;
	};

	void postStep() {
		if (Settings::effectiveParticleScale() == 0) {
			return;
		}
		// Skip synchronous glBufferSubData stall when our GPU Instancer or Persistent Ring will draw this emitter
		if (m_pBatchNode == nullptr && m_uParticleIdx <= 16383u &&
		    (GLAccelerator::get().isPersistentActive() || (Settings::useGpuInstancing() && GpuInstancer::get().isReady()))) {
			m_fields->skippedPostStep = true;
			return;
		}
		m_fields->skippedPostStep = false;
		CCParticleSystemQuad::postStep();
	}

	void draw() {
		if (Settings::effectiveParticleScale() == 0) {
			Profiler::get().incCulledParticle();
			return;
		}
		if (Settings::useParticleCull()) {
			if (!m_bVisible || m_uParticleCount == 0 || m_uOpacity == 0) {
				Profiler::get().incCulledParticle();
				return;
			}
		}

		ScopedTimer t(&Profiler::addParticleDraw);

		// Path 1: GPU Vertex-Shader Instancing (32B/particle, sin/cos & quad expansion on GPU!)
		if (GpuInstancer::get().tryDrawParticles(this)) {
			return;
		}

		// Path 2: OpenGL 4.4 Persistent Mapped VRAM Ring (zero glBufferSubData stall!)
		if (GLAccelerator::get().tryDrawParticleQuads(this)) {
			return;
		}

		// Path 3: 100% safe vanilla fallback (ensure native VBO is uploaded if postStep was skipped!)
		if (m_fields->skippedPostStep) {
			m_fields->skippedPostStep = false;
			CCParticleSystemQuad::postStep();
		}
		CCParticleSystemQuad::draw();
	}
};
