#include "CapybaraPopup.hpp"
#include "Benchmark.hpp"
#include "Config.hpp"
#include "GLAccelerator.hpp"
#include "GpuInstancer.hpp"
#include "GraphicsPipeline.hpp"
#include "HardwareRouter.hpp"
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
	if (!Popup::init(458.f, 308.f, "GJ_square02.png")) {
		return false;
	}

	s_active = this;
	HardwareRouter::get().detectGL();
	GLAccelerator::get().ensureInitialized();
	GpuInstancer::get().ensureInitialized();
	GraphicsPipeline::get().ensureInitialized();
	SimdMath::detect();

	this->setTitle("Capybara");

#ifdef GEODE_IS_ANDROID
	auto* subtitle = CCLabelBMFont::create("Universal Hybrid CPU+GPU Engine  [Android64 Touch Ready]", "chatFont.fnt");
#else
	auto* subtitle = CCLabelBMFont::create("Universal Hybrid CPU+GPU Engine, OBS Pacer & Benchmark  [F8 | F9 | F10]", "chatFont.fnt");
#endif
	subtitle->setPosition({ m_size.width * 0.5f, m_size.height - 44.f });
	subtitle->setScale(0.47f);
	subtitle->setColor({ 175, 225, 255 });
	m_mainLayer->addChild(subtitle);

	// Content backdrop
	auto* contentBg = CCScale9Sprite::create("square02_small.png");
	contentBg->setContentSize({ 430.f, 174.f });
	contentBg->setPosition({ m_size.width * 0.5f, 138.f });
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
	statusPanel->setContentSize({ 430.f, 30.f });
	statusPanel->setPosition({ m_size.width * 0.5f, 28.f });
	statusPanel->setOpacity(135);
	m_mainLayer->addChild(statusPanel);

	auto& hw = HardwareRouter::get();
	std::string gpu = hw.gpuRenderer();
	if (gpu.size() > 24) {
		gpu = gpu.substr(0, 24) + "...";
	}
	std::string statusText = fmt::format(
		"{} | {} | {}W {} | v0.7.0",
		gpu, hw.tierName(), hw.recommendedWorkers(), SimdMath::simdName()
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

	const char* names[3] = { "Performance", "Graphics & OBS", "Benchmark" };
	const float xs[3] = { 98.f, 229.f, 360.f };

	for (int i = 0; i < 3; ++i) {
		m_tabSprites[i] = ButtonSprite::create(names[i], 112, true, "goldFont.fnt", "GJ_button_04.png", 24.f, 0.48f);
		auto* btn = CCMenuItemSpriteExtra::create(m_tabSprites[i], this, menu_selector(CapybaraPopup::onTabBtn));
		btn->setPosition({ xs[i], 242.f });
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

	// Left column: GPU & VRAM Offload
	addToggleRow(page, menu, 24.f, 204.f, "GPU Ring Buffer", Settings::gpuRingBuffer.load(), menu_selector(CapybaraPopup::onToggleGpuRing), 1);
	addToggleRow(page, menu, 24.f, 172.f, "Dirty-Range Upload", Settings::dirtyRangeUpload.load(), menu_selector(CapybaraPopup::onToggleDirtyRange), 19);
	addToggleRow(page, menu, 24.f, 140.f, "GPU Instancing", Settings::gpuInstancing.load(), menu_selector(CapybaraPopup::onToggleGpuInstancing), 15);
	addToggleRow(page, menu, 24.f, 108.f, "CPU Multi-Thread", Settings::cpuMultiThread.load(), menu_selector(CapybaraPopup::onToggleCpuMT), 16);

	// Right column: Parallel Engine Surgery & Caches
	addToggleRow(page, menu, 236.f, 204.f, "Parallel Batch Xform", Settings::batchFastDraw.load(), menu_selector(CapybaraPopup::onToggleBatchFastDraw), 12);
	addToggleRow(page, menu, 236.f, 172.f, "HSV Color L1-Cache", Settings::hsvColorCache.load(), menu_selector(CapybaraPopup::onToggleHsvCache), 20);
	addToggleRow(page, menu, 236.f, 140.f, "O(N log N) Z-Sort", Settings::fastZSort.load(), menu_selector(CapybaraPopup::onToggleFastZSort), 14);
	addToggleRow(page, menu, 236.f, 108.f, "Smart Particle Cull", Settings::particleCull.load(), menu_selector(CapybaraPopup::onToggleParticleCull), 4);

	auto* autoSpr = ButtonSprite::create("Auto-Tune Device", 136, true, "goldFont.fnt", "GJ_button_01.png", 22.f, 0.46f);
	auto* autoBtn = CCMenuItemSpriteExtra::create(autoSpr, this, menu_selector(CapybaraPopup::onAutoTune));
	autoBtn->setPosition({ 114.f, 70.f });
	menu->addChild(autoBtn);

	auto* note = CCLabelBMFont::create("Zero-LDM, Zero per-sprite hooks, 100% GD 2.2 safe!", "chatFont.fnt");
	note->setAnchorPoint({ 0.f, 0.5f });
	note->setPosition({ 202.f, 70.f });
	note->setScale(0.45f);
	note->setColor({ 180, 235, 200 });
	page->addChild(note);
}

void CapybaraPopup::buildGraphicsTab(CCNode* page) {
	auto* menu = CCMenu::create();
	menu->setPosition({ 0.f, 0.f });
	page->addChild(menu);

	// Left column: Profiler, SIMD, Idle, Menu Buttons & Reset
#ifdef GEODE_IS_ANDROID
	addToggleRow(page, menu, 24.f, 206.f, "Profiler & Graph", Settings::profilerOverlay.load(), menu_selector(CapybaraPopup::onToggleProfiler), 5);
	addToggleRow(page, menu, 24.f, 180.f, "Compact HUD Mode", Settings::profilerCompact.load(), menu_selector(CapybaraPopup::onToggleCompact), 6);
	addToggleRow(page, menu, 24.f, 154.f, "NEON / SIMD Copy", Settings::simdParticles.load(), menu_selector(CapybaraPopup::onToggleSimd), 7);
	addToggleRow(page, menu, 24.f, 128.f, "Hide Menu Buttons", Settings::hideMenuButtons.load(), menu_selector(CapybaraPopup::onToggleHideButtons), 22);
#else
	addToggleRow(page, menu, 24.f, 206.f, "Profiler & Graph [F8]", Settings::profilerOverlay.load(), menu_selector(CapybaraPopup::onToggleProfiler), 5);
	addToggleRow(page, menu, 24.f, 180.f, "Compact HUD Mode", Settings::profilerCompact.load(), menu_selector(CapybaraPopup::onToggleCompact), 6);
	addToggleRow(page, menu, 24.f, 154.f, "AVX2 / SIMD Copy", Settings::simdParticles.load(), menu_selector(CapybaraPopup::onToggleSimd), 7);
	addToggleRow(page, menu, 24.f, 128.f, "Background 30 FPS", Settings::bgDynamicFps.load(), menu_selector(CapybaraPopup::onToggleBgDynamicFps), 17);
	addToggleRow(page, menu, 24.f, 102.f, "Hide Menu Buttons", Settings::hideMenuButtons.load(), menu_selector(CapybaraPopup::onToggleHideButtons), 22);
#endif

	auto* resetSpr = ButtonSprite::create("Reset All Defaults", 126, true, "goldFont.fnt", "GJ_button_06.png", 20.f, 0.44f);
	auto* resetBtn = CCMenuItemSpriteExtra::create(resetSpr, this, menu_selector(CapybaraPopup::onResetDefaults));
	resetBtn->setPosition({ 114.f, 70.f });
	menu->addChild(resetBtn);

	// Right column: 2.2 Shader Res + OBS Frame Pacer + Graphics Controls
	auto addCycleControl = [&](float y, char const* title, cocos2d::SEL_MenuHandler cb, CCLabelBMFont*& outValLabel, int infoTag) {
		auto* lbl = CCLabelBMFont::create(title, "bigFont.fnt");
		lbl->setAnchorPoint({ 0.f, 0.5f });
		lbl->setPosition({ 234.f, y + 5.f });
		lbl->setScale(0.31f);
		page->addChild(lbl);

		outValLabel = CCLabelBMFont::create("", "chatFont.fnt");
		outValLabel->setAnchorPoint({ 0.f, 0.5f });
		outValLabel->setPosition({ 234.f, y - 7.f });
		outValLabel->setScale(0.41f);
		outValLabel->setColor({ 175, 225, 255 });
		page->addChild(outValLabel);

		auto* btnSpr = ButtonSprite::create("Change", 50, true, "goldFont.fnt", "GJ_button_04.png", 18.f, 0.42f);
		auto* btn = CCMenuItemSpriteExtra::create(btnSpr, this, cb);
		btn->setPosition({ 380.f, y });
		menu->addChild(btn);

		auto* infoSpr = CCSprite::createWithSpriteFrameName("GJ_infoIcon_001.png");
		infoSpr->setScale(0.44f);
		auto* infoBtn = CCMenuItemSpriteExtra::create(infoSpr, this, menu_selector(CapybaraPopup::onInfoButton));
		infoBtn->setPosition({ 418.f, y });
		infoBtn->setTag(infoTag);
		menu->addChild(infoBtn);
	};

	addCycleControl(204.f, "2.2 Shader Res", menu_selector(CapybaraPopup::onCycleShaderRes), m_shaderResLabel, 21);
	addCycleControl(172.f, "OBS Frame Pacer", menu_selector(CapybaraPopup::onCycleObsPacer), m_obsPacerLabel, 18);
	addCycleControl(140.f, "FidelityFX RCAS", menu_selector(CapybaraPopup::onCycleRcas), m_rcasLabel, 9);
	addCycleControl(108.f, "Anisotropic Filter", menu_selector(CapybaraPopup::onCycleAniso), m_anisoLabel, 10);
	addCycleControl(76.f,  "Particle Density", menu_selector(CapybaraPopup::onCycleParticleScale), m_particleScaleLabel, 11);

	refreshGraphicsLabels();
}

void CapybaraPopup::buildBenchmarkTab(CCNode* page) {
	auto* menu = CCMenu::create();
	menu->setPosition({ 0.f, 0.f });
	page->addChild(menu);

	auto* stressSpr = ButtonSprite::create("Quick Stress Bench (A/B)", 175, true, "goldFont.fnt", "GJ_button_01.png", 26.f, 0.5f);
	auto* stressBtn = CCMenuItemSpriteExtra::create(stressSpr, this, menu_selector(CapybaraPopup::onRunStressBench));
	stressBtn->setPosition({ 124.f, 198.f });
	menu->addChild(stressBtn);

	auto* levelSpr = ButtonSprite::create("Bench This Level (15s) [F10]", 185, true, "goldFont.fnt", "GJ_button_02.png", 26.f, 0.46f);
	auto* levelBtn = CCMenuItemSpriteExtra::create(levelSpr, this, menu_selector(CapybaraPopup::onRunLevelBench));
	levelBtn->setPosition({ 330.f, 198.f });
	menu->addChild(levelBtn);

	auto* reportBox = CCScale9Sprite::create("square02_small.png");
	reportBox->setContentSize({ 404.f, 84.f });
	reportBox->setPosition({ m_size.width * 0.5f, 132.f });
	reportBox->setOpacity(135);
	page->addChild(reportBox);

	m_benchPreviewLabel = CCLabelBMFont::create(BenchmarkManager::get().lastReportShort().c_str(), "chatFont.fnt");
	m_benchPreviewLabel->setPosition({ m_size.width * 0.5f, 132.f });
	m_benchPreviewLabel->setScale(0.49f);
	m_benchPreviewLabel->setAlignment(kCCTextAlignmentCenter);
	page->addChild(m_benchPreviewLabel);

	auto* copySpr = ButtonSprite::create("Copy Full Report to Clipboard", 195, true, "goldFont.fnt", "GJ_button_04.png", 24.f, 0.48f);
	auto* copyBtn = CCMenuItemSpriteExtra::create(copySpr, this, menu_selector(CapybaraPopup::onCopyBenchReport));
	copyBtn->setPosition({ m_size.width * 0.5f, 72.f });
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
	auto* toggler = CCMenuItemToggler::createWithStandardSprites(this, toggleCb, 0.62f);
	toggler->setPosition({ x + 10.f, y });
	toggler->toggle(initialVal);
	menu->addChild(toggler);

	auto* lbl = CCLabelBMFont::create(label, "bigFont.fnt");
	lbl->setAnchorPoint({ 0.f, 0.5f });
	lbl->setPosition({ x + 28.f, y });
	lbl->setScale(0.33f);
	parent->addChild(lbl);

	auto* infoSpr = CCSprite::createWithSpriteFrameName("GJ_infoIcon_001.png");
	infoSpr->setScale(0.46f);
	auto* infoBtn = CCMenuItemSpriteExtra::create(infoSpr, this, menu_selector(CapybaraPopup::onInfoButton));
	infoBtn->setPosition({ x + 188.f, y });
	infoBtn->setTag(infoTag);
	menu->addChild(infoBtn);
}

void CapybaraPopup::refreshGraphicsLabels() {
	if (m_shaderResLabel) {
		int v = Settings::shaderResScale.load(std::memory_order_relaxed);
		if (v == 0) m_shaderResLabel->setString("Vanilla (2608px)");
		else if (v >= 100) m_shaderResLabel->setString("Native (0% Loss)");
		else m_shaderResLabel->setString(fmt::format("{}% Fast Shaders", v).c_str());
	}
	if (m_obsPacerLabel) {
		int v = Settings::obsFramePacerFps.load(std::memory_order_relaxed);
		m_obsPacerLabel->setString(v == 0 ? "Off (Uncapped)" : fmt::format("{} FPS Smooth Lock", v).c_str());
	}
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

void CapybaraPopup::onToggleDirtyRange(CCObject* sender) {
	auto* t = static_cast<CCMenuItemToggler*>(sender);
	Settings::setBool("dirty-range-upload", Settings::dirtyRangeUpload, !t->isToggled());
}

void CapybaraPopup::onToggleGpuInstancing(CCObject* sender) {
	auto* t = static_cast<CCMenuItemToggler*>(sender);
	Settings::setBool("gpu-instancing", Settings::gpuInstancing, !t->isToggled());
}

void CapybaraPopup::onToggleCpuMT(CCObject* sender) {
	auto* t = static_cast<CCMenuItemToggler*>(sender);
	Settings::setBool("cpu-multithread", Settings::cpuMultiThread, !t->isToggled());
}

void CapybaraPopup::onToggleBatchFastDraw(CCObject* sender) {
	auto* t = static_cast<CCMenuItemToggler*>(sender);
	Settings::setBool("batch-fastdraw", Settings::batchFastDraw, !t->isToggled());
}

void CapybaraPopup::onToggleHsvCache(CCObject* sender) {
	auto* t = static_cast<CCMenuItemToggler*>(sender);
	Settings::setBool("hsv-color-cache", Settings::hsvColorCache, !t->isToggled());
}

void CapybaraPopup::onToggleFastZSort(CCObject* sender) {
	auto* t = static_cast<CCMenuItemToggler*>(sender);
	Settings::setBool("fast-z-sort", Settings::fastZSort, !t->isToggled());
}

void CapybaraPopup::onToggleParticleCull(CCObject* sender) {
	auto* t = static_cast<CCMenuItemToggler*>(sender);
	Settings::setBool("particle-cull", Settings::particleCull, !t->isToggled());
}

void CapybaraPopup::onToggleSimd(CCObject* sender) {
	auto* t = static_cast<CCMenuItemToggler*>(sender);
	Settings::setBool("simd-particles", Settings::simdParticles, !t->isToggled());
}

void CapybaraPopup::onToggleBgDynamicFps(CCObject* sender) {
	auto* t = static_cast<CCMenuItemToggler*>(sender);
	Settings::setBool("bg-dynamic-fps", Settings::bgDynamicFps, !t->isToggled());
}

void CapybaraPopup::onToggleHideButtons(CCObject* sender) {
	auto* t = static_cast<CCMenuItemToggler*>(sender);
	Settings::setBool("hide-menu-buttons", Settings::hideMenuButtons, !t->isToggled());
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

void CapybaraPopup::onCycleShaderRes(CCObject*) {
	int cur = Settings::shaderResScale.load(std::memory_order_relaxed);
	int next = 100;
	if (cur == 0) next = 100;
	else if (cur >= 100) next = 75;
	else if (cur >= 75) next = 50;
	else next = 0;
	Settings::setInt("shader-res-scale", Settings::shaderResScale, next, 0, 100);
	refreshGraphicsLabels();
}

void CapybaraPopup::onCycleObsPacer(CCObject*) {
	int cur = Settings::obsFramePacerFps.load(std::memory_order_relaxed);
	int next = 0;
	if (cur == 0) next = 60;
	else if (cur <= 60) next = 120;
	else if (cur <= 120) next = 144;
	else if (cur <= 144) next = 240;
	else next = 0;
	Settings::setInt("obs-frame-pacer", Settings::obsFramePacerFps, next, 0, 240);
	refreshGraphicsLabels();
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

void CapybaraPopup::onAutoTune(CCObject*) {
	HardwareRouter::get().applyAutoTune();
	auto& hw = HardwareRouter::get();
	int tab = m_currentTab;
	this->onClose(nullptr);
	if (auto* popup = CapybaraPopup::create(tab)) {
		popup->show();
	}
	std::string msg = fmt::format(
		"Applied optimal <cg>{}</c> profile!\n\n"
		"GPU: <cy>{}</c>\n"
		"CPU Workers: <cb>{}</c> | SIMD: <cg>{}</c>",
		hw.tierName(), hw.gpuRenderer(), hw.recommendedWorkers(), SimdMath::simdName()
	);
	FLAlertLayer::create("Capybara Auto-Tune", msg, "Awesome!")->show();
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
			title = "GPU Persistent Ring Buffer";
			desc = "Streams massively mutating batches and particle quads through a 48 MB triple-buffered <cg>OpenGL 4.4 Persistent Mapped</c> VRAM ring. Static UI/layers stay untouched in native VBOs (0 bytes/frame!).";
			break;
		case 4:
			title = "Smart Particle Cull";
			desc = "Skips CPU updates and GPU draws on sleeping, hidden, or zero-opacity particle emitters.";
			break;
		case 5:
			title = "Profiler & Frametime Graph";
			desc = "Shows live <cg>FPS</c>, <cy>1% Low</c>, color-coded <cb>Frametime Graph</c>, and millisecond phase timings (including 2.2 Shaders). Press <cg>F8</c> anytime.";
			break;
		case 6:
			title = "Compact HUD Mode";
			desc = "Minimal 2-line FPS + Draw Call overlay ideal for clean OBS showcase recordings.";
			break;
		case 7:
			title = "AVX2 / SIMD Streaming Copy";
			desc = "Uses runtime-detected <cg>AVX2 256-bit non-temporal stores</c> to stream vertex quads straight into VRAM without polluting CPU L1/L2 caches.";
			break;
		case 9:
			title = "AMD FidelityFX RCAS";
			desc = "Contrast-Adaptive Sharpening GLSL 330 post-process pass. Keeps 1080p/1440p OBS recordings razor-sharp without halo ringing.";
			break;
		case 10:
			title = "Anisotropic Filtering";
			desc = "Applies hardware <cg>4x/8x/16x Anisotropic Filtering</c> to GD sprite textures for crisper rotated and scaled blocks.";
			break;
		case 11:
			title = "Particle Density";
			desc = "Optionally scales max particle counts on newly created emitters (<cg>100% = full vanilla visuals</c>).";
			break;
		case 12:
			title = "Parallel Batch Fast Transform";
			desc = "Computes non-rotated visible leaf sprite quads <cg>in parallel across CPU WorkerPool cores</c> without virtual <cr>updateTransform()</c> overhead, and skips clean static sprites completely (100% bit-exact!).";
			break;
		case 14:
			title = "O(N log N) Stable Z-Sort";
			desc = "Replaces Cocos2d-x quadratic <cr>O(N^2)</c> insertion sort in <cy>CCNode::sortAllChildren</c> with exact <cg>std::stable_sort</c> (ZOrder + OrderOfArrival).";
			break;
		case 15:
			title = "GPU Instanced Particles";
			desc = "Offloads particle quad expansion and rotation onto your GPU's <cg>OpenGL 3.3+ Vertex Shader</c> using <cy>glDrawArraysInstanced</c> (32 bytes/particle instead of 96 bytes!).";
			break;
		case 16:
			title = "CPU Multi-Thread Worker Pool";
			desc = "Uses free CPU cores (up to 6 worker threads) to parallelize heavy batch transforms, dirty-scans, AVX2 VRAM copies, and GPU particle instance packing.";
			break;
		case 17:
			title = "Background 30 FPS Idle";
			desc = "Automatically lowers framerate to <cy>30 FPS</c> when the Geometry Dash window is unfocused (e.g. while configuring OBS). Disabled automatically during benchmarks.";
			break;
		case 18:
			title = "OBS Smooth Frame Pacer";
			desc = "Raises Windows timer resolution to <cg>1ms</c> and uses a hybrid sleep + spin-wait loop to lock frametimes (60/120/144/240 FPS) for buttery-smooth <cb>OBS</c> recordings with zero micro-judder.";
			break;
		case 19:
			title = "Dirty-Range Atlas Upload";
			desc = "Tracks the exact modified quad index span <cy>[minIdx..maxIdx]</c> inside each batch and uploads <cg>only that tiny slice</c> instead of the entire 2 MB batch when <35% of sprites moved.";
			break;
		case 20:
			title = "HSV Color L1-Cache";
			desc = "256-slot L1 cache + identity fast-path for <cy>GameToolbox::transformColor</c>. Eliminates thousands of redundant RGB<->HSV conversions per frame on Pulse & Area Tint levels (100% bit-exact!).";
			break;
		case 21:
			title = "2.2 ShaderLayer Resolution";
			desc = "GD 2.2 natively renders shader triggers at <cr>2608x2608</c> on High. <cg>Native (100%)</c> caps it to your real screen resolution (<cg>0% quality loss</c>, ~30-60% less GPU shader load). Takes effect on next level enter.";
			break;
		case 22:
			title = "Hide Menu Buttons";
			desc = "Hides the circular Capybara icon from Main Menu, Options, and Pause menus for a 100% vanilla UI. You can still open Capybara anytime with <cg>F9</c>!";
			break;
		default:
			desc = "Capybara Full-Throttle Hybrid Performance, Graphics & OBS Suite.";
			break;
	}
	FLAlertLayer::create(title, desc, "OK")->show();
}

} // namespace capybara
