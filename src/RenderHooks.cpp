#include <Geode/Geode.hpp>
#include <Geode/modify/CCDirector.hpp>
#include <Geode/modify/CCEGLView.hpp>
#include <Geode/modify/CCEGLViewProtocol.hpp>
#include <Geode/modify/CCKeyboardDispatcher.hpp>
#include <Geode/modify/CCParticleSystem.hpp>
#include <Geode/modify/CCParticleSystemQuad.hpp>
#include <Geode/modify/CCSpriteBatchNode.hpp>
#include <Geode/modify/CCTextureAtlas.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/GJEffectManager.hpp>
#include <Geode/modify/MenuLayer.hpp>
#include <Geode/modify/OptionsLayer.hpp>
#include <Geode/modify/PauseLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/ShaderLayer.hpp>

#include <algorithm>

#include "Benchmark.hpp"
#include "CapybaraPopup.hpp"
#include "Config.hpp"
#include "FramePacer.hpp"
#include "GLAccelerator.hpp"
#include "GraphicsPipeline.hpp"
#include "HardwareRouter.hpp"
#include "LevelTelemetry.hpp"
#include "Profiler.hpp"
#include "SimdMath.hpp"

using namespace geode::prelude;
using namespace capybara;

$execute {
	Settings::init();
	SimdMath::detect();
	FramePacer::get().init();
	log::info("[Capybara] v1.0.0 Clean Foundation + X-Ray Profiler initialized (SIMD: {}).", SimdMath::simdName());
}

namespace {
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

inline bool isPlayLayerGlowBatch(PlayLayer* pl, CCSpriteBatchNode* b) {
	return b == pl->m_glowLayerT4 || b == pl->m_glowLayerT3 || b == pl->m_glowLayerT2 ||
	       b == pl->m_glowLayerT1 || b == pl->m_glowLayerB1 || b == pl->m_glowLayerB2 ||
	       b == pl->m_glowLayerB3 || b == pl->m_glowLayerB4 || b == pl->m_glowLayerB5;
}
} // namespace

// =====================================================================
// 1. UI Entry Points: Native Circular Capybara Icon + Desktop Hotkeys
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

		if (tryAttachToNamedMenu(this, "bottom-menu", btn)) {
			return true;
		}
		if (tryAttachToNamedMenu(this, "right-side-menu", btn)) {
			return true;
		}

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

		if (tryAttachToNamedMenu(this, "left-button-menu", btn) ||
		    tryAttachToNamedMenu(this, "right-button-menu", btn)) {
			return;
		}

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
// 2. Frame Lifecycle, 0-Latency FSR Render Scaler & Frame Pacer
// =====================================================================
class $modify(CapybaraEGLView, CCEGLView) {
	void swapBuffers() {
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
		if (GraphicsPipeline::get().applyScaledViewportInPoints(this, x, y, w, h)) {
			return;
		}
		CCEGLView::setViewPortInPoints(x, y, w, h);
	}

	void setScissorInPoints(float x, float y, float w, float h) {
		if (GraphicsPipeline::get().applyScaledScissorInPoints(this, x, y, w, h)) {
			return;
		}
		CCEGLView::setScissorInPoints(x, y, w, h);
	}
#endif
};

#ifdef GEODE_IS_ANDROID
class $modify(CapybaraEGLViewProtocol, CCEGLViewProtocol) {
	void setViewPortInPoints(float x, float y, float w, float h) {
		if (GraphicsPipeline::get().applyScaledViewportInPoints(this, x, y, w, h)) {
			return;
		}
		CCEGLViewProtocol::setViewPortInPoints(x, y, w, h);
	}

	void setScissorInPoints(float x, float y, float w, float h) {
		if (GraphicsPipeline::get().applyScaledScissorInPoints(this, x, y, w, h)) {
			return;
		}
		CCEGLViewProtocol::setScissorInPoints(x, y, w, h);
	}
};
#endif

class $modify(CapybaraDirector, CCDirector) {
	void drawScene() {
		Profiler::get().beginFrame();
		HardwareRouter::get().detectGL();
		GLAccelerator::get().beginFrame();
		GraphicsPipeline::get().beginScaledPass();

		{
			ScopedTimer tScene(&Profiler::addDrawScene);
			CCDirector::drawScene();
		}

		// Safety net if swapBuffers was skipped on a frame
		{
			ScopedTimer tPost(&Profiler::addPostProcess);
			GraphicsPipeline::get().endScaledPassAndPostProcess();
		}
		GLAccelerator::get().endFrame();
		Profiler::get().endFrame();
		{
			ScopedTimer tPace(&Profiler::addPacer);
			FramePacer::get().paceFrame();
		}
	}
};

// =====================================================================
// 3. GD 2.2 ShaderLayer Resolution Fix (Fixes 2608x2608 FBO bug)
// =====================================================================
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
		GraphicsPipeline::get().beginShaderLayerPass();

		const int scalePct = Settings::effectiveShaderResScale();
		if (scalePct < 0) {
			const bool savedUses = m_state.m_usesShaders;
			m_state.m_usesShaders = false;
			ShaderLayer::visit();
			m_state.m_usesShaders = savedUses;
			GraphicsPipeline::get().endShaderLayerPass();
			return;
		}

		const float applied = m_fields->appliedScale;
		if (applied > 0.0f) {
			auto* director = CCDirector::sharedDirector();
			const float saved = director->m_fContentScaleFactor;
			director->m_fContentScaleFactor = applied;
			ShaderLayer::visit();
			director->m_fContentScaleFactor = saved;
			GraphicsPipeline::get().endShaderLayerPass();
			return;
		}

		ShaderLayer::visit();
		GraphicsPipeline::get().endShaderLayerPass();
	}
};

// =====================================================================
// 4. Exact Hierarchical X-Ray Profiler for GJBaseGameLayer & PlayLayer
//    (All hooks are per-frame / per-substep — ZERO per-sprite hooks!)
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
		ScopedUpdatePhase phase(UpdatePhase::MoveStepOther);
		GJBaseGameLayer::processMoveActionsStep(dt, visibleFrame);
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
		HardwareRouter::get().detectGL();
		GLAccelerator::get().ensureInitialized();
		GraphicsPipeline::get().ensureInitialized();
		Profiler::get().attachOverlay(this);
		LevelTelemetry::get().beginLevel(this);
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
		PlayLayer::onQuit();
	}
};

// =====================================================================
// 5. Empty Batch Fast-Path & Optional No-Glow Batch Skip
// =====================================================================
class $modify(CapybaraBatchNode, CCSpriteBatchNode) {
	void draw() {
		if (Settings::useBatchFastPath()) {
			if (!m_bVisible || !m_pobTextureAtlas || m_pobTextureAtlas->getTotalQuads() == 0) {
				Profiler::get().incCulledBatch();
				return;
			}
		}

		if (Settings::useTurboNoGlow()) {
			if (auto* pl = PlayLayer::get()) {
				if (isPlayLayerGlowBatch(pl, this)) {
					Profiler::get().incCulledBatch();
					return;
				}
			}
		}

		ScopedTimer t(&Profiler::addBatchDraw);
		CCSpriteBatchNode::draw();
	}
};

// =====================================================================
// 6. TextureAtlas Telemetry, Anisotropy & Windows GL 4.4 Ring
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

#ifdef GEODE_IS_WINDOWS
		if (GLAccelerator::get().tryDrawAtlas(this, n, start)) {
			return;
		}
#endif

		CCTextureAtlas::drawNumberOfQuads(n, start);
	}
};

// =====================================================================
// 7. Particle Density Scale, Smart Culling & Windows GL 4.4 Ring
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
#ifdef GEODE_IS_WINDOWS
		if (m_pBatchNode == nullptr && m_uParticleIdx <= 16383u && GLAccelerator::get().isPersistentActive()) {
			m_fields->skippedPostStep = true;
			return;
		}
#endif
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

#ifdef GEODE_IS_WINDOWS
		if (GLAccelerator::get().tryDrawParticleQuads(this)) {
			return;
		}
		if (m_fields->skippedPostStep) {
			m_fields->skippedPostStep = false;
			CCParticleSystemQuad::postStep();
		}
#endif
		CCParticleSystemQuad::draw();
	}
};
