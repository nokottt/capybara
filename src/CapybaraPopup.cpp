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
	if (!Popup::init(454.f, 304.f, "GJ_square02.png")) {
		return false;
	}

	s_active = this;
	HardwareRouter::get().detectGL();
	GLAccelerator::get().ensureInitialized();
	GpuInstancer::get().ensureInitialized();
	GraphicsPipeline::get().ensureInitialized();
	SimdMath::detect();

	this->setTitle("Capybara");

	auto* subtitle = CCLabelBMFont::create("Hybrid CPU+GPU Engine, OBS Pacer & Benchmark Suite  [F8 HUD | F9 Menu | F10 Bench]", "chatFont.fnt");
	subtitle->setPosition({ m_size.width * 0.5f, m_size.height - 44.f });
	subtitle->setScale(0.47f);
	subtitle->setColor({ 175, 225, 255 });
	m_mainLayer->addChild(subtitle);

	// Content backdrop
	auto* contentBg = CCScale9Sprite::create("square02_small.png");
	contentBg->setContentSize({ 426.f, 170.f });
	contentBg->setPosition({ m_size.width * 0.5f, 136.f });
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
	statusPanel->setContentSize({ 426.f, 30.f });
	statusPanel->setPosition({ m_size.width * 0.5f, 28.f });
	statusPanel->setOpacity(135);
	m_mainLayer->addChild(statusPanel);

	auto& hw = HardwareRouter::get();
	std::string gpu = hw.gpuRenderer();
	if (gpu.size() > 24) {
		gpu = gpu.substr(0, 24) + "...";
	}
	std::string statusText = fmt::format(
		"{} | {} | {}W {} | v0.5.0",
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
	const float xs[3] = { 96.f, 227.f, 358.f };

	for (int i = 0; i < 3; ++i) {
		m_tabSprites[i] = ButtonSprite::create(names[i], 112, true, "goldFont.fnt", "GJ_button_04.png", 24.f, 0.48f);
		auto* btn = CCMenuItemSpriteExtra::create(m_tabSprites[i], this, menu_selector(CapybaraPopup::onTabBtn));
		btn->setPosition({ xs[i], 238.f });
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

	// Left column: Hybrid GPU & Multi-Thread CPU Offload
	addToggleRow(page, menu, 24.f, 200.f, "GPU Ring Buffer", Settings::gpuRingBuffer.load(), menu_selector(CapybaraPopup::onToggleGpuRing), 1);
	addToggleRow(page, menu, 24.f, 168.f, "GPU Instancing", Settings::gpuInstancing.load(), menu_selector(CapybaraPopup::onToggleGpuInstancing), 15);
	addToggleRow(page, menu, 24.f, 136.f, "CPU Multi-Thread", Settings::cpuMultiThread.load(), menu_selector(CapybaraPopup::onToggleCpuMT), 16);
	addToggleRow(page, menu, 24.f, 104.f, "Fast Batch Scan", Settings::batchFastDraw.load(), menu_selector(CapybaraPopup::onToggleBatchFastDraw), 12);

	// Right column: Engine Surgery, SIMD & Smart Idle
	addToggleRow(page, menu, 234.f, 200.f, "O(N log N) Z-Sort", Settings::fastZSort.load(), menu_selector(CapybaraPopup::onToggleFastZSort), 14);
	addToggleRow(page, menu, 234.f, 168.f, "Smart Particle Cull", Settings::particleCull.load(), menu_selector(CapybaraPopup::onToggleParticleCull), 4);
	addToggleRow(page, menu, 234.f, 136.f, "AVX2 / SIMD Copy", Settings::simdParticles.load(), menu_selector(CapybaraPopup::onToggleSimd), 7);
	addToggleRow(page, menu, 234.f, 104.f, "Background 30 FPS", Settings::bgDynamicFps.load(), menu_selector(CapybaraPopup::onToggleBgDynamicFps), 17);

	auto* autoSpr = ButtonSprite::create("Auto-Tune for My PC", 142, true, "goldFont.fnt", "GJ_button_01.png", 22.f, 0.46f);
	auto* autoBtn = CCMenuItemSpriteExtra::create(autoSpr, this, menu_selector(CapybaraPopup::onAutoTune));
	autoBtn->setPosition({ 114.f, 68.f });
	menu->addChild(autoBtn);

	auto* note = CCLabelBMFont::create("Zero-LDM, Zero per-sprite hooks, 100% GD 2.2 safe!", "chatFont.fnt");
	note->setAnchorPoint({ 0.f, 0.5f });
	note->setPosition({ 202.f, 68.f });
	note->setScale(0.45f);
	note->setColor({ 180, 235, 200 });
	page->addChild(note);
}

void CapybaraPopup::buildGraphicsTab(CCNode* page) {
	auto* menu = CCMenu::create();
	menu->setPosition({ 0.f, 0.f });
	page->addChild(menu);

	// Left column: Profiler HUD & Reset
	addToggleRow(page, menu, 24.f, 196.f, "Profiler & Graph [F8]", Settings::profilerOverlay.load(), menu_selector(CapybaraPopup::onToggleProfiler), 5);
	addToggleRow(page, menu, 24.f, 160.f, "Compact HUD Mode", Settings::profilerCompact.load(), menu_selector(CapybaraPopup::onToggleCompact), 6);

	auto* resetSpr = ButtonSprite::create("Reset All Defaults", 126, true, "goldFont.fnt", "GJ_button_06.png", 24.f, 0.48f);
	auto* resetBtn = CCMenuItemSpriteExtra::create(resetSpr, this, menu_selector(CapybaraPopup::onResetDefaults));
	resetBtn->setPosition({ 114.f, 94.f });
	menu->addChild(resetBtn);

	// Right column: OBS Frame Pacer + Graphics Controls
	auto addCycleControl = [&](float y, char const* title, cocos2d::SEL_MenuHandler cb, CCLabelBMFont*& outValLabel, int infoTag) {
		auto* lbl = CCLabelBMFont::create(title, "bigFont.fnt");
		lbl->setAnchorPoint({ 0.f, 0.5f });
		lbl->setPosition({ 232.f, y + 6.f });
		lbl->setScale(0.33f);
		page->addChild(lbl);

		outValLabel = CCLabelBMFont::create("", "chatFont.fnt");
		outValLabel->setAnchorPoint({ 0.f, 0.5f });
		outValLabel->setPosition({ 232.f, y - 8.f });
		outValLabel->setScale(0.43f);
		outValLabel->setColor({ 175, 225, 255 });
		page->addChild(outValLabel);

		auto* btnSpr = ButtonSprite::create("Change", 52, true, "goldFont.fnt", "GJ_button_04.png", 20.f, 0.44f);
		auto* btn = CCMenuItemSpriteExtra::create(btnSpr, this, cb);
		btn->setPosition({ 376.f, y });
		menu->addChild(btn);

		auto* infoSpr = CCSprite::createWithSpriteFrameName("GJ_infoIcon_001.png");
		infoSpr->setScale(0.48f);
		auto* infoBtn = CCMenuItemSpriteExtra::create(infoSpr, this, menu_selector(CapybaraPopup::onInfoButton));
		infoBtn->setPosition({ 416.f, y });
		infoBtn->setTag(infoTag);
		menu->addChild(infoBtn);
	};

	addCycleControl(198.f, "OBS Frame Pacer", menu_selector(CapybaraPopup::onCycleObsPacer), m_obsPacerLabel, 18);
	addCycleControl(160.f, "FidelityFX RCAS", menu_selector(CapybaraPopup::onCycleRcas), m_rcasLabel, 9);
	addCycleControl(122.f, "Anisotropic Filter", menu_selector(CapybaraPopup::onCycleAniso), m_anisoLabel, 10);
	addCycleControl(84.f,  "Particle Density", menu_selector(CapybaraPopup::onCycleParticleScale), m_particleScaleLabel, 11);

	refreshGraphicsLabels();
}

void CapybaraPopup::buildBenchmarkTab(CCNode* page) {
	auto* menu = CCMenu::create();
	menu->setPosition({ 0.f, 0.f });
	page->addChild(menu);

	auto* stressSpr = ButtonSprite::create("Quick Stress Bench (A/B)", 175, true, "goldFont.fnt", "GJ_button_01.png", 26.f, 0.5f);
	auto* stressBtn = CCMenuItemSpriteExtra::create(stressSpr, this, menu_selector(CapybaraPopup::onRunStressBench));
	stressBtn->setPosition({ 122.f, 196.f });
	menu->addChild(stressBtn);

	auto* levelSpr = ButtonSprite::create("Bench This Level (15s) [F10]", 185, true, "goldFont.fnt", "GJ_button_02.png", 26.f, 0.46f);
	auto* levelBtn = CCMenuItemSpriteExtra::create(levelSpr, this, menu_selector(CapybaraPopup::onRunLevelBench));
	levelBtn->setPosition({ 328.f, 196.f });
	menu->addChild(levelBtn);

	auto* reportBox = CCScale9Sprite::create("square02_small.png");
	reportBox->setContentSize({ 402.f, 84.f });
	reportBox->setPosition({ m_size.width * 0.5f, 130.f });
	reportBox->setOpacity(135);
	page->addChild(reportBox);

	m_benchPreviewLabel = CCLabelBMFont::create(BenchmarkManager::get().lastReportShort().c_str(), "chatFont.fnt");
	m_benchPreviewLabel->setPosition({ m_size.width * 0.5f, 130.f });
	m_benchPreviewLabel->setScale(0.49f);
	m_benchPreviewLabel->setAlignment(kCCTextAlignmentCenter);
	page->addChild(m_benchPreviewLabel);

	auto* copySpr = ButtonSprite::create("Copy Full Report to Clipboard", 195, true, "goldFont.fnt", "GJ_button_04.png", 24.f, 0.48f);
	auto* copyBtn = CCMenuItemSpriteExtra::create(copySpr, this, menu_selector(CapybaraPopup::onCopyBenchReport));
	copyBtn->setPosition({ m_size.width * 0.5f, 70.f });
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
	lbl->setScale(0.34f);
	parent->addChild(lbl);

	auto* infoSpr = CCSprite::createWithSpriteFrameName("GJ_infoIcon_001.png");
	infoSpr->setScale(0.48f);
	auto* infoBtn = CCMenuItemSpriteExtra::create(infoSpr, this, menu_selector(CapybaraPopup::onInfoButton));
	infoBtn->setPosition({ x + 186.f, y });
	infoBtn->setTag(infoTag);
	menu->addChild(infoBtn);
}

void CapybaraPopup::refreshGraphicsLabels() {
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
			desc = "Streams actively changing batches and particle quads through a 48 MB triple-buffered <cg>OpenGL 4.4 Persistent Mapped</c> VRAM ring. Leaves static UI/layers untouched in native VBOs (0 bytes/frame!). Auto-falls back on older GPUs.";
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
			title = "Fast Batch Scan + Prefetch";
			desc = "Scans large <cy>CCSpriteBatchNode</c> (>=64 children, skips fonts/UI) for all GD 2.2 dirty flags inline with L1 prefetch, skipping virtual <cr>updateTransform()</c> calls on clean static sprites.";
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
			desc = "Uses free CPU cores (up to 6 worker threads) to parallelize heavy batch dirty-scans, AVX2 VRAM streaming copies, and GPU particle instance packing.";
			break;
		case 17:
			title = "Background 30 FPS Idle";
			desc = "Automatically lowers framerate to <cy>30 FPS</c> when the Geometry Dash window is unfocused (e.g. while configuring OBS). Disabled automatically during benchmarks.";
			break;
		case 18:
			title = "OBS Smooth Frame Pacer";
			desc = "Raises Windows timer resolution to <cg>1ms</c> and uses a hybrid sleep + spin-wait loop to lock frametimes (60/120/144/240 FPS) for buttery-smooth <cb>OBS</c> recordings with zero micro-judder.";
			break;
		default:
			desc = "Capybara Hybrid Performance, Graphics & OBS Suite.";
			break;
	}
	FLAlertLayer::create(title, desc, "OK")->show();
}

} // namespace capybara
