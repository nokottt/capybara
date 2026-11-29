#include "CapybaraPopup.hpp"
#include "Benchmark.hpp"
#include "Config.hpp"
#include "GLAccelerator.hpp"
#include "GraphicsPipeline.hpp"
#include "Profiler.hpp"
#include "SimdMath.hpp"

#include <fmt/format.h>

using namespace geode::prelude;

namespace capybara {

CapybaraPopup* CapybaraPopup::create(int initialTab) {
	auto* ret = new CapybaraPopup();
	if (ret && ret->init(initialTab)) {
		ret->autorelease();
		return ret;
	}
	CC_SAFE_DELETE(ret);
	return nullptr;
}

void CapybaraPopup::toggleOpen(int initialTab) {
	if (s_active) {
		s_active->onClose(nullptr);
		return;
	}
	if (auto* popup = CapybaraPopup::create(initialTab)) {
		popup->show();
	}
}

CapybaraPopup::~CapybaraPopup() {
	if (s_active == this) {
		s_active = nullptr;
	}
}

bool CapybaraPopup::init(int initialTab) {
	if (!Popup::init(450.f, 300.f, "GJ_square02.png")) {
		return false;
	}

	s_active = this;
	GLAccelerator::get().ensureInitialized();
	GraphicsPipeline::get().ensureInitialized();
	SimdMath::detect();

	this->setTitle("Capybara");

	auto* subtitle = CCLabelBMFont::create("Universal Optimizer, Graphics & Benchmark Suite  [F8 HUD | F9 Menu | F10 Bench]", "chatFont.fnt");
	subtitle->setPosition({ m_size.width * 0.5f, m_size.height - 44.f });
	subtitle->setScale(0.49f);
	subtitle->setColor({ 175, 225, 255 });
	m_mainLayer->addChild(subtitle);

	// Content backdrop
	auto* contentBg = CCScale9Sprite::create("square02_small.png");
	contentBg->setContentSize({ 422.f, 166.f });
	contentBg->setPosition({ m_size.width * 0.5f, 134.f });
	contentBg->setOpacity(95);
	m_mainLayer->addChild(contentBg);

	buildTabs();

	for (int i = 0; i < 3; ++i) {
		m_pages[i] = CCNode::create();
		m_pages[i]->setPosition({ 0.f, 0.f });
		m_mainLayer->addChild(m_pages[i], 5);
	}

	buildPerformanceTab(m_pages[0]);
	buildGraphicsTab(m_pages[1]);
	buildBenchmarkTab(m_pages[2]);

	// Bottom Hardware Status Bar
	auto* statusPanel = CCScale9Sprite::create("square02_small.png");
	statusPanel->setContentSize({ 422.f, 30.f });
	statusPanel->setPosition({ m_size.width * 0.5f, 28.f });
	statusPanel->setOpacity(130);
	m_mainLayer->addChild(statusPanel);

	auto& gl = GLAccelerator::get();
	std::string gpu = gl.gpuRenderer();
	if (gpu.size() > 30) {
		gpu = gpu.substr(0, 30) + "...";
	}
	std::string statusText = fmt::format(
		"GPU: {} | {} | SIMD: {} | v0.3.0",
		gpu, gl.backendName(), SimdMath::simdName()
	);
	auto* statusLbl = CCLabelBMFont::create(statusText.c_str(), "chatFont.fnt");
	statusLbl->setPosition({ m_size.width * 0.5f, 28.f });
	statusLbl->setScale(0.49f);
	statusLbl->setColor({ 155, 255, 195 });
	m_mainLayer->addChild(statusLbl);

	switchTab(std::clamp(initialTab, 0, 2));
	return true;
}

void CapybaraPopup::buildTabs() {
	auto* tabMenu = CCMenu::create();
	tabMenu->setPosition({ 0.f, 0.f });
	m_mainLayer->addChild(tabMenu, 10);

	const char* names[3] = { "Performance", "Graphics", "Benchmark" };
	const float xs[3] = { 96.f, 225.f, 354.f };

	for (int i = 0; i < 3; ++i) {
		m_tabSprites[i] = ButtonSprite::create(names[i], 106, true, "goldFont.fnt", "GJ_button_04.png", 24.f, 0.52f);
		auto* btn = CCMenuItemSpriteExtra::create(m_tabSprites[i], this, menu_selector(CapybaraPopup::onTabBtn));
		btn->setPosition({ xs[i], 234.f });
		btn->setTag(i);
		tabMenu->addChild(btn);
	}
}

void CapybaraPopup::switchTab(int tabIdx) {
	m_currentTab = tabIdx;
	for (int i = 0; i < 3; ++i) {
		if (m_pages[i]) {
			m_pages[i]->setVisible(i == tabIdx);
		}
		if (m_tabSprites[i]) {
			m_tabSprites[i]->setColor(i == tabIdx ? ccc3(255, 255, 255) : ccc3(155, 165, 185));
			m_tabSprites[i]->setOpacity(i == tabIdx ? 255 : 200);
		}
	}
	if (tabIdx == 2 && m_benchPreviewLabel) {
		m_benchPreviewLabel->setString(BenchmarkManager::get().lastReportShort().c_str());
	}
}

void CapybaraPopup::buildPerformanceTab(CCNode* page) {
	auto* menu = CCMenu::create();
	menu->setPosition({ 0.f, 0.f });
	page->addChild(menu);

	// Left column (Core Engine & GPU Surgery)
	addToggleRow(page, menu, 24.f, 196.f, "GPU Ring Buffer", Settings::gpuRingBuffer.load(), menu_selector(CapybaraPopup::onToggleGpuRing), 1);
	addToggleRow(page, menu, 24.f, 162.f, "Fast Batch Traverse", Settings::batchFastDraw.load(), menu_selector(CapybaraPopup::onToggleBatchFastDraw), 12);
	addToggleRow(page, menu, 24.f, 128.f, "Shader MVP Cache", Settings::mvpUniformCache.load(), menu_selector(CapybaraPopup::onToggleMvpCache), 13);
	addToggleRow(page, menu, 24.f, 94.f,  "O(N log N) Z-Sort", Settings::fastZSort.load(), menu_selector(CapybaraPopup::onToggleFastZSort), 14);

	// Right column (Culling, SIMD & State)
	addToggleRow(page, menu, 232.f, 196.f, "Zero-Alpha Cull", Settings::invisibleCull.load(), menu_selector(CapybaraPopup::onToggleInvisibleCull), 3);
	addToggleRow(page, menu, 232.f, 162.f, "Smart Particle Cull", Settings::particleCull.load(), menu_selector(CapybaraPopup::onToggleParticleCull), 4);
	addToggleRow(page, menu, 232.f, 128.f, "SIMD Ring Copy", Settings::simdParticles.load(), menu_selector(CapybaraPopup::onToggleSimd), 7);
	addToggleRow(page, menu, 232.f, 94.f,  "Redundant State Skip", Settings::redundantStateSkip.load(), menu_selector(CapybaraPopup::onToggleRedundantSkip), 8);

	auto* note = CCLabelBMFont::create("100% Zero-LDM & Zero Gameplay Impact (bit-exact visuals, pure Cocos2d-x engine fixes).", "chatFont.fnt");
	note->setPosition({ m_size.width * 0.5f, 64.f });
	note->setScale(0.45f);
	note->setColor({ 180, 235, 200 });
	page->addChild(note);
}

void CapybaraPopup::buildGraphicsTab(CCNode* page) {
	auto* menu = CCMenu::create();
	menu->setPosition({ 0.f, 0.f });
	page->addChild(menu);

	// Left column: HUD toggles
	addToggleRow(page, menu, 24.f, 192.f, "Live Profiler [F8]", Settings::profilerOverlay.load(), menu_selector(CapybaraPopup::onToggleProfiler), 5);
	addToggleRow(page, menu, 24.f, 154.f, "Compact HUD Mode", Settings::profilerCompact.load(), menu_selector(CapybaraPopup::onToggleCompact), 6);

	auto* resetSpr = ButtonSprite::create("Reset All Defaults", 126, true, "goldFont.fnt", "GJ_button_06.png", 24.f, 0.48f);
	auto* resetBtn = CCMenuItemSpriteExtra::create(resetSpr, this, menu_selector(CapybaraPopup::onResetDefaults));
	resetBtn->setPosition({ 114.f, 92.f });
	menu->addChild(resetBtn);

	// Right column: Graphics quality & post-processing controls
	auto addCycleControl = [&](float y, char const* title, cocos2d::SEL_MenuHandler cb, CCLabelBMFont*& outValLabel, int infoTag) {
		auto* lbl = CCLabelBMFont::create(title, "bigFont.fnt");
		lbl->setAnchorPoint({ 0.f, 0.5f });
		lbl->setPosition({ 230.f, y + 6.f });
		lbl->setScale(0.35f);
		page->addChild(lbl);

		outValLabel = CCLabelBMFont::create("", "chatFont.fnt");
		outValLabel->setAnchorPoint({ 0.f, 0.5f });
		outValLabel->setPosition({ 230.f, y - 9.f });
		outValLabel->setScale(0.45f);
		outValLabel->setColor({ 175, 225, 255 });
		page->addChild(outValLabel);

		auto* btnSpr = ButtonSprite::create("Change", 54, true, "goldFont.fnt", "GJ_button_04.png", 22.f, 0.46f);
		auto* btn = CCMenuItemSpriteExtra::create(btnSpr, this, cb);
		btn->setPosition({ 374.f, y });
		menu->addChild(btn);

		auto* infoSpr = CCSprite::createWithSpriteFrameName("GJ_infoIcon_001.png");
		infoSpr->setScale(0.5f);
		auto* infoBtn = CCMenuItemSpriteExtra::create(infoSpr, this, menu_selector(CapybaraPopup::onInfoButton));
		infoBtn->setPosition({ 414.f, y });
		infoBtn->setTag(infoTag);
		menu->addChild(infoBtn);
	};

	addCycleControl(190.f, "FidelityFX RCAS", menu_selector(CapybaraPopup::onCycleRcas), m_rcasLabel, 9);
	addCycleControl(146.f, "Anisotropic Filter", menu_selector(CapybaraPopup::onCycleAniso), m_anisoLabel, 10);
	addCycleControl(102.f, "Particle Density", menu_selector(CapybaraPopup::onCycleParticleScale), m_particleScaleLabel, 11);

	refreshGraphicsLabels();
}

void CapybaraPopup::buildBenchmarkTab(CCNode* page) {
	auto* menu = CCMenu::create();
	menu->setPosition({ 0.f, 0.f });
	page->addChild(menu);

	auto* stressSpr = ButtonSprite::create("Quick Stress Bench (A/B)", 175, true, "goldFont.fnt", "GJ_button_01.png", 26.f, 0.5f);
	auto* stressBtn = CCMenuItemSpriteExtra::create(stressSpr, this, menu_selector(CapybaraPopup::onRunStressBench));
	stressBtn->setPosition({ 122.f, 192.f });
	menu->addChild(stressBtn);

	auto* levelSpr = ButtonSprite::create("Bench This Level (15s) [F10]", 185, true, "goldFont.fnt", "GJ_button_02.png", 26.f, 0.46f);
	auto* levelBtn = CCMenuItemSpriteExtra::create(levelSpr, this, menu_selector(CapybaraPopup::onRunLevelBench));
	levelBtn->setPosition({ 326.f, 192.f });
	menu->addChild(levelBtn);

	auto* reportBox = CCScale9Sprite::create("square02_small.png");
	reportBox->setContentSize({ 398.f, 82.f });
	reportBox->setPosition({ m_size.width * 0.5f, 128.f });
	reportBox->setOpacity(135);
	page->addChild(reportBox);

	m_benchPreviewLabel = CCLabelBMFont::create(BenchmarkManager::get().lastReportShort().c_str(), "chatFont.fnt");
	m_benchPreviewLabel->setPosition({ m_size.width * 0.5f, 128.f });
	m_benchPreviewLabel->setScale(0.5f);
	m_benchPreviewLabel->setAlignment(kCCTextAlignmentCenter);
	page->addChild(m_benchPreviewLabel);

	auto* copySpr = ButtonSprite::create("Copy Full Report to Clipboard", 195, true, "goldFont.fnt", "GJ_button_04.png", 24.f, 0.48f);
	auto* copyBtn = CCMenuItemSpriteExtra::create(copySpr, this, menu_selector(CapybaraPopup::onCopyBenchReport));
	copyBtn->setPosition({ m_size.width * 0.5f, 69.f });
	menu->addChild(copyBtn);
}

void CapybaraPopup::addToggleRow(
	CCNode* parent,
	CCMenu* menu,
	float x,
	float y,
	char const* label,
	bool initialVal,
	SEL_MenuHandler toggleCb,
	int infoTag
) {
	auto* toggler = CCMenuItemToggler::createWithStandardSprites(this, toggleCb, 0.65f);
	toggler->setPosition({ x + 10.f, y });
	toggler->toggle(initialVal);
	menu->addChild(toggler);

	auto* lbl = CCLabelBMFont::create(label, "bigFont.fnt");
	lbl->setAnchorPoint({ 0.f, 0.5f });
	lbl->setPosition({ x + 28.f, y });
	lbl->setScale(0.35f);
	parent->addChild(lbl);

	auto* infoSpr = CCSprite::createWithSpriteFrameName("GJ_infoIcon_001.png");
	infoSpr->setScale(0.5f);
	auto* infoBtn = CCMenuItemSpriteExtra::create(infoSpr, this, menu_selector(CapybaraPopup::onInfoButton));
	infoBtn->setPosition({ x + 184.f, y });
	infoBtn->setTag(infoTag);
	menu->addChild(infoBtn);
}

void CapybaraPopup::refreshGraphicsLabels() {
	if (m_rcasLabel) {
		int v = Settings::rcasSharpening.load(std::memory_order_relaxed);
		m_rcasLabel->setString(v == 0 ? "Off (Native)" : fmt::format("{}% Sharpening", v).c_str());
	}
	if (m_anisoLabel) {
		int v = Settings::anisotropyLevel.load(std::memory_order_relaxed);
		m_anisoLabel->setString(v <= 1 ? "Off (1x)" : fmt::format("{}x Hardware AF", v).c_str());
	}
	if (m_particleScaleLabel) {
		int v = Settings::particleScale.load(std::memory_order_relaxed);
		m_particleScaleLabel->setString(fmt::format("{}% ({})", v, v == 100 ? "Vanilla" : "Scaled").c_str());
	}
}

void CapybaraPopup::onTabBtn(CCObject* sender) {
	if (sender) {
		switchTab(sender->getTag());
	}
}

void CapybaraPopup::onToggleGpuRing(CCObject* sender) {
	auto* t = static_cast<CCMenuItemToggler*>(sender);
	Settings::setBool("gpu-ring-buffer", Settings::gpuRingBuffer, !t->isToggled());
}

void CapybaraPopup::onToggleBatchFastDraw(CCObject* sender) {
	auto* t = static_cast<CCMenuItemToggler*>(sender);
	Settings::setBool("batch-fastdraw", Settings::batchFastDraw, !t->isToggled());
}

void CapybaraPopup::onToggleMvpCache(CCObject* sender) {
	auto* t = static_cast<CCMenuItemToggler*>(sender);
	Settings::setBool("mvp-uniform-cache", Settings::mvpUniformCache, !t->isToggled());
}

void CapybaraPopup::onToggleFastZSort(CCObject* sender) {
	auto* t = static_cast<CCMenuItemToggler*>(sender);
	Settings::setBool("fast-z-sort", Settings::fastZSort, !t->isToggled());
}

void CapybaraPopup::onToggleBatchFast(CCObject* sender) {
	auto* t = static_cast<CCMenuItemToggler*>(sender);
	Settings::setBool("batch-fastpath", Settings::batchFastPath, !t->isToggled());
}

void CapybaraPopup::onToggleInvisibleCull(CCObject* sender) {
	auto* t = static_cast<CCMenuItemToggler*>(sender);
	Settings::setBool("invisible-cull", Settings::invisibleCull, !t->isToggled());
}

void CapybaraPopup::onToggleParticleCull(CCObject* sender) {
	auto* t = static_cast<CCMenuItemToggler*>(sender);
	Settings::setBool("particle-cull", Settings::particleCull, !t->isToggled());
}

void CapybaraPopup::onToggleSimd(CCObject* sender) {
	auto* t = static_cast<CCMenuItemToggler*>(sender);
	Settings::setBool("simd-particles", Settings::simdParticles, !t->isToggled());
}

void CapybaraPopup::onToggleRedundantSkip(CCObject* sender) {
	auto* t = static_cast<CCMenuItemToggler*>(sender);
	Settings::setBool("redundant-state-skip", Settings::redundantStateSkip, !t->isToggled());
}

void CapybaraPopup::onToggleProfiler(CCObject* sender) {
	auto* t = static_cast<CCMenuItemToggler*>(sender);
	Settings::setBool("profiler-overlay", Settings::profilerOverlay, !t->isToggled());
	Profiler::get().updateOverlayText();
}

void CapybaraPopup::onToggleCompact(CCObject* sender) {
	auto* t = static_cast<CCMenuItemToggler*>(sender);
	Settings::setBool("profiler-compact", Settings::profilerCompact, !t->isToggled());
	Profiler::get().updateOverlayText();
}

void CapybaraPopup::onCycleParticleScale(CCObject*) {
	int cur = Settings::particleScale.load(std::memory_order_relaxed);
	int next = (cur <= 25) ? 100 : (cur - 25);
	Settings::setInt("particle-scale", Settings::particleScale, next, 25, 100);
	refreshGraphicsLabels();
}

void CapybaraPopup::onCycleRcas(CCObject*) {
	int cur = Settings::rcasSharpening.load(std::memory_order_relaxed);
	int next = (cur >= 100) ? 0 : (cur + 25);
	Settings::setInt("rcas-sharpening", Settings::rcasSharpening, next, 0, 100);
	refreshGraphicsLabels();
}

void CapybaraPopup::onCycleAniso(CCObject*) {
	int cur = Settings::anisotropyLevel.load(std::memory_order_relaxed);
	int next = 0;
	if (cur <= 1) next = 4;
	else if (cur <= 4) next = 8;
	else if (cur <= 8) next = 16;
	else next = 0;
	Settings::setInt("anisotropy-level", Settings::anisotropyLevel, next, 0, 16);
	refreshGraphicsLabels();
}

void CapybaraPopup::onResetDefaults(CCObject*) {
	Settings::resetDefaults();
	int tab = m_currentTab;
	this->onClose(nullptr);
	if (auto* popup = CapybaraPopup::create(tab)) {
		popup->show();
	}
}

void CapybaraPopup::onRunStressBench(CCObject*) {
	this->onClose(nullptr);
	BenchmarkManager::get().startStressBenchmark();
}

void CapybaraPopup::onRunLevelBench(CCObject*) {
	this->onClose(nullptr);
	BenchmarkManager::get().toggleLevelBenchmark();
}

void CapybaraPopup::onCopyBenchReport(CCObject*) {
	BenchmarkManager::get().copyLastReportToClipboard();
}

void CapybaraPopup::onInfoButton(CCObject* sender) {
	int tag = sender ? sender->getTag() : 0;
	const char* title = "Capybara";
	const char* desc = "";
	switch (tag) {
		case 1:
			title = "GPU Ring Buffer";
			desc = "Streams dirty <cy>CCTextureAtlas</c> quads via a triple-buffered <cg>OpenGL 4.4 Persistent Mapped</c> VRAM buffer with fences. Eliminates <cr>glBufferSubData</c> driver stalls. Auto-falls back to Buffer Orphaning on older GPUs.";
			break;
		case 2:
			title = "Empty Batch Fast-Path";
			desc = "Skips empty or hidden <cy>CCSpriteBatchNode</c> draws before Cocos2d-x touches OpenGL state.";
			break;
		case 3:
			title = "Zero-Alpha & Hidden Cull";
			desc = "Skips redundant matrix math and atlas re-uploads for batched sprites that are already hidden or have <cy>0 opacity</c>. <cg>100% Zero-LDM</c>.";
			break;
		case 4:
			title = "Smart Particle Cull";
			desc = "Skips CPU updates and GPU draws on sleeping, hidden, or zero-opacity particle emitters.";
			break;
		case 5:
			title = "Live Performance Profiler";
			desc = "Shows live <cg>FPS</c>, <cy>1% Low</c>, <cb>Draw Calls</c>, and millisecond phase timings in PlayLayer. Press <cg>F8</c> anytime.";
			break;
		case 6:
			title = "Compact HUD Mode";
			desc = "Minimal 2-line FPS + Draw Call overlay ideal for clean showcase recordings.";
			break;
		case 7:
			title = "SIMD Ring Copy (AVX2/SSE2)";
			desc = "Uses runtime-detected <cg>AVX2 256-bit non-temporal stores</c> to stream vertex quads directly to VRAM without polluting CPU caches. Auto-falls back on older CPUs.";
			break;
		case 8:
			title = "Redundant Opacity Skip";
			desc = "Prevents dirtying batched sprites when GD triggers repeatedly call <cy>setOpacity</c> with the exact same value.";
			break;
		case 9:
			title = "AMD FidelityFX RCAS";
			desc = "Contrast-Adaptive Sharpening post-process pass in OpenGL 3.3 GLSL. Makes 1080p/1440p showcases razor-sharp without halo artifacts.";
			break;
		case 10:
			title = "Anisotropic Filtering";
			desc = "Applies hardware <cg>4x/8x/16x Anisotropic Filtering</c> to GD sprite textures for cleaner rotated & scaled blocks.";
			break;
		case 11:
			title = "Particle Density";
			desc = "Optionally scales max particle counts on newly created emitters (<cg>100% = full vanilla visuals</c>).";
			break;
		case 12:
			title = "Fast Batch Traverse";
			desc = "Fixes Cocos2d-x calling virtual <cr>CCSprite::updateTransform()</c> on every static sprite every frame. Checks dirty flags inline with <cg>L1 cache prefetch</c> (100% bit-exact!).";
			break;
		case 13:
			title = "Shader MVP Cache";
			desc = "Caches Projection & ModelView matrices per GL shader program to skip redundant <cy>kmMat4Multiply</c> and <cy>glUniformMatrix4fv</c> calls between consecutive batches.";
			break;
		case 14:
			title = "O(N log N) Stable Z-Sort";
			desc = "Replaces Cocos2d-x quadratic <cr>O(N^2)</c> insertion sort in <cy>CCNode::sortAllChildren</c> with <cg>std::stable_sort</c>, eliminating Z-layer reorder stutters while preserving exact tie-break order.";
			break;
		default:
			desc = "Capybara Performance & Graphics Optimizer.";
			break;
	}
	FLAlertLayer::create(title, desc, "OK")->show();
}

} // namespace capybara
