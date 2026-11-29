#include <Geode/Geode.hpp>
#include <Geode/modify/CCDirector.hpp>
#include <Geode/modify/CCGLProgram.hpp>
#include <Geode/modify/CCKeyboardDispatcher.hpp>
#include <Geode/modify/CCNode.hpp>
#include <Geode/modify/CCParticleSystem.hpp>
#include <Geode/modify/CCParticleSystemQuad.hpp>
#include <Geode/modify/CCSprite.hpp>
#include <Geode/modify/CCSpriteBatchNode.hpp>
#include <Geode/modify/CCTextureAtlas.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/MenuLayer.hpp>
#include <Geode/modify/OptionsLayer.hpp>
#include <Geode/modify/PauseLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>

#include "Benchmark.hpp"
#include "CapybaraPopup.hpp"
#include "Config.hpp"
#include "EngineSurgery.hpp"
#include "GLAccelerator.hpp"
#include "GraphicsPipeline.hpp"
#include "Profiler.hpp"
#include "SimdMath.hpp"

using namespace geode::prelude;
using namespace capybara;

$execute {
	Settings::init();
	SimdMath::detect();
	log::info("[Capybara] v0.3.0 initialized (CPU SIMD: {}).", SimdMath::simdName());
}

// =====================================================================
// 1. UI Entry Points: Main Menu, Options, Pause Menu + F8/F9/F10 Keys
// =====================================================================
class $modify(CapybaraMenuLayer, MenuLayer) {
	bool init() {
		if (!MenuLayer::init()) {
			return false;
		}

		auto* btnSpr = ButtonSprite::create("Capybara", 64, true, "goldFont.fnt", "GJ_button_01.png", 24.f, 0.55f);
		auto* btn = CCMenuItemSpriteExtra::create(btnSpr, this, menu_selector(CapybaraMenuLayer::onCapybaraBtn));
		btn->setID("capybara-menu-btn"_spr);

		auto winSize = CCDirector::sharedDirector()->getWinSize();
		auto* menu = CCMenu::create();
		menu->setID("capybara-menu"_spr);
		menu->setPosition({ 48.f, winSize.height - 24.f });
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

		auto* btnSpr = ButtonSprite::create("Capybara", 74, true, "goldFont.fnt", "GJ_button_01.png", 26.f, 0.58f);
		auto* btn = CCMenuItemSpriteExtra::create(btnSpr, this, menu_selector(CapybaraOptionsLayer::onCapybaraBtn));
		btn->setID("capybara-options-btn"_spr);

		auto winSize = CCDirector::sharedDirector()->getWinSize();
		auto* menu = CCMenu::create();
		menu->setID("capybara-options-menu"_spr);
		menu->setPosition({ winSize.width - 56.f, 28.f });
		menu->addChild(btn);
		if (m_mainLayer) {
			m_mainLayer->addChild(menu, 100);
		} else {
			this->addChild(menu, 100);
		}
	}

	void onCapybaraBtn(CCObject*) {
		CapybaraPopup::toggleOpen(0);
	}
};

class $modify(CapybaraPauseLayer, PauseLayer) {
	void customSetup() {
		PauseLayer::customSetup();

		auto* btnSpr = ButtonSprite::create("Capybara", 68, true, "goldFont.fnt", "GJ_button_01.png", 24.f, 0.55f);
		auto* btn = CCMenuItemSpriteExtra::create(btnSpr, this, menu_selector(CapybaraPauseLayer::onCapybaraBtn));
		btn->setID("capybara-pause-btn"_spr);

		auto winSize = CCDirector::sharedDirector()->getWinSize();
		auto* menu = CCMenu::create();
		menu->setID("capybara-pause-menu"_spr);
		menu->setPosition({ winSize.width - 52.f, 26.f });
		menu->addChild(btn);
		this->addChild(menu, 100);
	}

	void onCapybaraBtn(CCObject*) {
		CapybaraPopup::toggleOpen(0);
	}
};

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

// =====================================================================
// 2. Frame Lifecycle, GPU Ring Sync, MVP Cache Reset & FidelityFX RCAS
// =====================================================================
class $modify(CapybaraDirector, CCDirector) {
	void drawScene() {
		Profiler::get().beginFrame();
		EngineSurgery::get().invalidateMvpCache();
		GLAccelerator::get().beginFrame();

		CCDirector::drawScene();

		GraphicsPipeline::get().applyPostProcess();
		GLAccelerator::get().endFrame();
		Profiler::get().endFrame();
	}
};

// =====================================================================
// 3. Cocos2d-x Core Surgery: Shader MVP Cache & O(N log N) Stable Z-Sort
// =====================================================================
class $modify(CapybaraGLProgram, CCGLProgram) {
	void setUniformsForBuiltins() {
		if (EngineSurgery::get().trySkipMvpUpload(this)) {
			return;
		}
		CCGLProgram::setUniformsForBuiltins();
	}
};

class $modify(CapybaraNode, CCNode) {
	void sortAllChildren() {
		if (EngineSurgery::get().tryFastStableSort(this)) {
			return;
		}
		CCNode::sortAllChildren();
	}
};

// =====================================================================
// 4. PlayLayer & GJBaseGameLayer Read-Only Profiler Instrumentation
// =====================================================================
class $modify(CapybaraBaseGameLayer, GJBaseGameLayer) {
	void update(float dt) {
		ScopedTimer t(&Profiler::addGameUpdate);
		GJBaseGameLayer::update(dt);
	}

	void processMoveActions() {
		ScopedTimer t(&Profiler::addMoveActions);
		GJBaseGameLayer::processMoveActions();
	}

	void processMoveActionsStep(float dt, bool visibleFrame) {
		ScopedTimer t(&Profiler::addMoveActions);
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
	void setupHasCompleted() {
		PlayLayer::setupHasCompleted();
		Profiler::get().attachOverlay(this);
	}

	void updateVisibility(float dt) {
		ScopedTimer t(&Profiler::addVisibility);
		PlayLayer::updateVisibility(dt);
	}

	void onQuit() {
		BenchmarkManager::get().abortLevelBenchmark();
		Profiler::get().detachOverlay();
		PlayLayer::onQuit();
	}
};

// =====================================================================
// 5. Empty Batch Fast-Path + Devirtualized Prefetch Batch Traverse
// =====================================================================
class $modify(CapybaraBatchNode, CCSpriteBatchNode) {
	void draw() {
		if (Settings::useBatchFastPath()) {
			if (!m_bVisible || !m_pobTextureAtlas || m_pobTextureAtlas->getTotalQuads() == 0) {
				Profiler::get().incCulledBatch();
				return;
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
// 6. TextureAtlas GPU Ring Buffer, Buffer Orphaning & Anisotropic Filter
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
// 7. Zero-Alpha Culling & Redundant Opacity Skip (100% Zero-LDM)
// =====================================================================
class $modify(CapybaraSprite, CCSprite) {
	void setOpacity(GLubyte opacity) {
		if (Settings::useRedundantStateSkip() && m_pobBatchNode != nullptr && !m_bHasChildren) {
			if (_realOpacity == opacity && _displayedOpacity == opacity && !m_bDirty) {
				return;
			}
		}
		CCSprite::setOpacity(opacity);
	}

	void updateTransform() {
		if (Settings::useInvisibleCull() && m_pobBatchNode != nullptr && !m_bHasChildren) {
			const bool hidden = !m_bVisible || m_bShouldBeHidden || m_bDontDraw || (_displayedOpacity == 0);
			if (hidden && m_pobTextureAtlas && m_pobTextureAtlas->m_pQuads && m_uAtlasIndex < m_pobTextureAtlas->m_uCapacity) {
				if (SimdMath::isQuadZeroed(m_pobTextureAtlas->m_pQuads[m_uAtlasIndex])) {
					m_bDirty = false;
					m_bRecursiveDirty = false;
					Profiler::get().incCulledSprite();
					return;
				}
			}
		}

		CCSprite::updateTransform();
	}
};

// =====================================================================
// 8. Smart Particle System Culling & Optional Density Scaling
// =====================================================================
class $modify(CapybaraParticleSystem, CCParticleSystem) {
	bool initWithTotalParticles(unsigned int numberOfParticles, bool noRotation) {
		int scale = Settings::particleScale.load(std::memory_order_relaxed);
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
		if (Settings::useParticleCull()) {
			if (!m_bIsActive && m_uParticleCount == 0) {
				Profiler::get().incCulledParticle();
				return;
			}
			if (!m_bVisible && m_uParticleCount == 0) {
				Profiler::get().incCulledParticle();
				return;
			}
		}

		ScopedTimer t(&Profiler::addParticleUpdate);
		CCParticleSystem::update(dt);
	}
};

class $modify(CapybaraParticleQuad, CCParticleSystemQuad) {
	void draw() {
		if (Settings::useParticleCull()) {
			if (!m_bVisible || m_uParticleCount == 0 || m_uOpacity == 0) {
				Profiler::get().incCulledParticle();
				return;
			}
		}

		ScopedTimer t(&Profiler::addParticleDraw);
		CCParticleSystemQuad::draw();
	}
};
