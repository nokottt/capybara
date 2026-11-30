#include "CapybaraPopup.hpp"
#include "Benchmark.hpp"
#include "Config.hpp"
#include "GLAccelerator.hpp"
#include "GpuInstancer.hpp"
#include "GraphicsPipeline.hpp"
#include "HardwareRouter.hpp"
#include "Profiler.hpp"
#include "SimdMath.hpp"

#include <algorithm>
#include <fmt/format.h>

using namespace geode::prelude;

namespace capybara {

namespace {

// Clean Cyrillic-native info dialog (FLAlertLayer uses GD's ASCII-only chatFont!)
class CapybaraInfoPopup : public geode::Popup {
public:
	static CapybaraInfoPopup* create(std::string const& title, std::string const& body) {
		auto* ret = new CapybaraInfoPopup();
		if (ret && ret->init(title, body)) {
			ret->autorelease();
			return ret;
		}
		CC_SAFE_DELETE(ret);
		return nullptr;
	}

protected:
	bool init(std::string const& title, std::string const& body) {
		if (!Popup::init(360.f, 210.f, "GJ_square01.png")) {
			return false;
		}

		auto* titleLbl = CapybaraPopup::createRuLabel(title.c_str(), 15.f, 320.f);
		titleLbl->setPosition({ m_size.width * 0.5f, m_size.height - 26.f });
		titleLbl->setColor({ 255, 225, 110 });
		m_mainLayer->addChild(titleLbl);

		auto* box = CCScale9Sprite::create("square02_small.png");
		box->setContentSize({ 332.f, 114.f });
		box->setPosition({ m_size.width * 0.5f, 108.f });
		box->setOpacity(110);
		m_mainLayer->addChild(box);

		auto* bodyLbl = CapybaraPopup::createRuLabel(body.c_str(), 10.5f, 314.f);
		bodyLbl->setAlignment(kCCTextAlignmentCenter);
		bodyLbl->setPosition({ m_size.width * 0.5f, 108.f });
		if (bodyLbl->getScaledContentSize().height > 102.f) {
			float s = 102.f / bodyLbl->getScaledContentSize().height;
			bodyLbl->setScale(bodyLbl->getScale() * s);
		}
		m_mainLayer->addChild(bodyLbl);

		auto* okNode = CapybaraPopup::createRuButton("Понятно!", 110.f, 28.f, "GJ_button_01.png", 12.f);
		auto* okBtn = CCMenuItemSpriteExtra::create(okNode, this, menu_selector(CapybaraInfoPopup::onOk));
		auto* menu = CCMenu::create();
		menu->setPosition({ m_size.width * 0.5f, 28.f });
		menu->addChild(okBtn);
		m_mainLayer->addChild(menu);

		return true;
	}

	void onOk(CCObject*) {
		this->onClose(nullptr);
	}
};

} // namespace

CCLabelBMFont* CapybaraPopup::createRuLabel(char const* text, float ptHeight, float maxWidth) {
	auto* lbl = CCLabelBMFont::create(text ? text : "", "capybara_ru.fnt"_spr);
	if (!lbl) {
		lbl = CCLabelBMFont::create(text ? text : "", "chatFont.fnt");
		if (lbl) {
			lbl->setScale(ptHeight / 20.0f);
		}
		return lbl;
	}
	// Normalize against ContentScaleFactor so font size is 100% identical on Low, Medium, and High!
	float sf = CCDirector::sharedDirector()->getContentScaleFactor();
	float scale = (ptHeight / 36.0f) * sf;
	lbl->setScale(scale);

	if (maxWidth > 1.f) {
		float curW = lbl->getScaledContentSize().width;
		if (curW > maxWidth) {
			lbl->setScale(scale * (maxWidth / curW));
		}
	}
	return lbl;
}

CCNode* CapybaraPopup::createRuButton(char const* text, float w, float h, char const* bgPng, float ptHeight) {
	auto* bg = CCScale9Sprite::create(bgPng);
	bg->setContentSize({ w, h });
	auto* lbl = createRuLabel(text, ptHeight, w - 12.f);
	lbl->setPosition({ w * 0.5f, h * 0.52f });
	bg->addChild(lbl);
	return bg;
}

void CapybaraPopup::showRuInfoPopup(std::string const& title, std::string const& body) {
	if (auto* p = CapybaraInfoPopup::create(title, body)) {
		p->show();
	}
}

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
	if (!Popup::init(464.f, 312.f, "GJ_square02.png")) {
		return false;
	}

	s_active = this;
	HardwareRouter::get().detectGL();
	GLAccelerator::get().ensureInitialized();
	GpuInstancer::get().ensureInitialized();
	GraphicsPipeline::get().ensureInitialized();
	SimdMath::detect();

	auto* titleLbl = createRuLabel("Capybara — Ускорение и FPS", 16.5f, 380.f);
	titleLbl->setPosition({ m_size.width * 0.5f, m_size.height - 22.f });
	titleLbl->setColor({ 255, 228, 120 });
	m_mainLayer->addChild(titleLbl);

#ifdef GEODE_IS_ANDROID
	auto* subtitle = createRuLabel("Выбери готовый режим ниже или настрой вручную · Android64", 9.5f, 430.f);
#else
	auto* subtitle = createRuLabel("Выбери готовый режим ниже или настрой вручную · [F8 График | F9 Меню | F10 Тест]", 9.2f, 430.f);
#endif
	subtitle->setPosition({ m_size.width * 0.5f, m_size.height - 42.f });
	subtitle->setColor({ 175, 228, 255 });
	m_mainLayer->addChild(subtitle);

	// Content backdrop
	auto* contentBg = CCScale9Sprite::create("square02_small.png");
	contentBg->setContentSize({ 436.f, 178.f });
	contentBg->setPosition({ m_size.width * 0.5f, 140.f });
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
	statusPanel->setContentSize({ 436.f, 28.f });
	statusPanel->setPosition({ m_size.width * 0.5f, 27.f });
	statusPanel->setOpacity(135);
	m_mainLayer->addChild(statusPanel);

	auto& hw = HardwareRouter::get();
	std::string gpu = hw.gpuRenderer();
	if (gpu.size() > 24) {
		gpu = gpu.substr(0, 24) + "...";
	}
	std::string statusText = fmt::format(
		"{} · {} · {} потоков {} · v0.9.5",
		gpu, hw.tierName(), hw.recommendedWorkers(), SimdMath::simdName()
	);
	auto* statusLbl = createRuLabel(statusText.c_str(), 9.5f, 420.f);
	statusLbl->setPosition({ m_size.width * 0.5f, 27.f });
	statusLbl->setColor({ 155, 255, 195 });
	m_mainLayer->addChild(statusLbl);

	switchTab(std::clamp(initialTab, 0, 2));
	return true;
}

void CapybaraPopup::buildTabs() {
	auto* tabMenu = CCMenu::create();
	tabMenu->setPosition({ 0.f, 0.f });
	m_mainLayer->addChild(tabMenu, 10);

	const char* names[3] = { "Ускорение", "Графика и FPS", "Тест FPS" };
	const float xs[3] = { 96.f, 232.f, 368.f };

	for (int i = 0; i < 3; ++i) {
		m_tabNodes[i] = createRuButton(names[i], 124.f, 25.f, "GJ_button_04.png", 11.5f);
		auto* btn = CCMenuItemSpriteExtra::create(m_tabNodes[i], this, menu_selector(CapybaraPopup::onTabBtn));
		btn->setPosition({ xs[i], 246.f });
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
		if (auto* bg = dynamic_cast<CCScale9Sprite*>(m_tabNodes[i])) {
			bg->setColor(i == tabIdx ? ccc3(255, 255, 255) : ccc3(145, 155, 175));
			bg->setOpacity(i == tabIdx ? 255 : 200);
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

	// TOP ROW: 3 super-intuitive 1-click presets!
	auto* presetLbl = createRuLabel("Быстрый выбор режима (1 клик):", 9.5f, 410.f);
	presetLbl->setPosition({ m_size.width * 0.5f, 217.f });
	presetLbl->setColor({ 255, 230, 145 });
	page->addChild(presetLbl);

	auto* p1 = createRuButton("Авто (0% LDM)", 130.f, 25.f, "GJ_button_01.png", 10.5f);
	auto* b1 = CCMenuItemSpriteExtra::create(p1, this, menu_selector(CapybaraPopup::onPresetAuto));
	b1->setPosition({ 92.f, 195.f });
	menu->addChild(b1);

	auto* p2 = createRuButton("Спорт (+FPS)", 130.f, 25.f, "GJ_button_02.png", 10.5f);
	auto* b2 = CCMenuItemSpriteExtra::create(p2, this, menu_selector(CapybaraPopup::onPresetSport));
	b2->setPosition({ 232.f, 195.f });
	menu->addChild(b2);

	auto* p3 = createRuButton("МАКС FPS (+++)", 130.f, 25.f, "GJ_button_06.png", 10.5f);
	auto* b3 = CCMenuItemSpriteExtra::create(p3, this, menu_selector(CapybaraPopup::onPresetMaxFps));
	b3->setPosition({ 372.f, 195.f });
	menu->addChild(b3);

	// 10 clean engine toggles (0% LDM!)
	addToggleRow(page, menu, 24.f, 166.f, "BIG-ядра + ADPF буст", Settings::bigCorePin.load(), menu_selector(CapybaraPopup::onToggleBigCorePin), 30);
	addToggleRow(page, menu, 24.f, 144.f, "Умная видимость 60Hz", Settings::smartVis60Hz.load(), menu_selector(CapybaraPopup::onToggleSmartVis), 31);
	addToggleRow(page, menu, 24.f, 122.f, "GPU-буфер (без фризов)", Settings::gpuRingBuffer.load(), menu_selector(CapybaraPopup::onToggleGpuRing), 1);
	addToggleRow(page, menu, 24.f, 100.f, "Частичная загрузка", Settings::dirtyRangeUpload.load(), menu_selector(CapybaraPopup::onToggleDirtyRange), 19);
	addToggleRow(page, menu, 24.f,  78.f, "Частицы на GPU", Settings::gpuInstancing.load(), menu_selector(CapybaraPopup::onToggleGpuInstancing), 15);

	addToggleRow(page, menu, 238.f, 166.f, "Быстрые батчи", Settings::batchFastDraw.load(), menu_selector(CapybaraPopup::onToggleBatchFastDraw), 12);
	addToggleRow(page, menu, 238.f, 144.f, "Кэш цветов (HSV)", Settings::hsvColorCache.load(), menu_selector(CapybaraPopup::onToggleHsvCache), 20);
	addToggleRow(page, menu, 238.f, 122.f, "Быстрая Z-сортировка", Settings::fastZSort.load(), menu_selector(CapybaraPopup::onToggleFastZSort), 14);
	addToggleRow(page, menu, 238.f, 100.f, "Очистка спящих частиц", Settings::particleCull.load(), menu_selector(CapybaraPopup::onToggleParticleCull), 4);
	addToggleRow(page, menu, 238.f,  78.f, "Многопоточность CPU", Settings::cpuMultiThread.load(), menu_selector(CapybaraPopup::onToggleCpuMT), 16);

	auto* note = createRuLabel("Все 10 тумблеров выше НЕ ухудшают графику и НЕ трогают физику!", 8.6f, 420.f);
	note->setPosition({ m_size.width * 0.5f, 56.f });
	note->setColor({ 165, 245, 195 });
	page->addChild(note);
}

void CapybaraPopup::buildGraphicsTab(CCNode* page) {
	auto* menu = CCMenu::create();
	menu->setPosition({ 0.f, 0.f });
	page->addChild(menu);

	// Left column: HUD + optional Turbo CPU/GPU visual cuts!
	addToggleRow(page, menu, 24.f, 214.f, "Force LDM (без HD-декора)", Settings::turboForceLdm.load(), menu_selector(CapybaraPopup::onToggleTurboForceLdm), 27);
	addToggleRow(page, menu, 24.f, 193.f, "Без эффектов появления", Settings::turboNoFade.load(), menu_selector(CapybaraPopup::onToggleTurboNoFade), 28);
	addToggleRow(page, menu, 24.f, 172.f, "Убрать свечение (+FPS)", Settings::turboNoGlow.load(), menu_selector(CapybaraPopup::onToggleTurboNoGlow), 23);
	addToggleRow(page, menu, 24.f, 151.f, "Убрать наложения (экстр.)", Settings::turboNoAdditive.load(), menu_selector(CapybaraPopup::onToggleTurboNoAdditive), 24);
	addToggleRow(page, menu, 24.f, 130.f, "Счетчик и график FPS", Settings::profilerOverlay.load(), menu_selector(CapybaraPopup::onToggleProfiler), 5);
	addToggleRow(page, menu, 24.f, 109.f, "Компактный счетчик", Settings::profilerCompact.load(), menu_selector(CapybaraPopup::onToggleCompact), 6);
	addToggleRow(page, menu, 24.f,  88.f, "Скрыть кнопки в меню", Settings::hideMenuButtons.load(), menu_selector(CapybaraPopup::onToggleHideButtons), 22);

	auto* resetNode = createRuButton("Сбросить всё", 126.f, 21.f, "GJ_button_06.png", 9.8f);
	auto* resetBtn = CCMenuItemSpriteExtra::create(resetNode, this, menu_selector(CapybaraPopup::onResetDefaults));
	resetBtn->setPosition({ 114.f, 62.f });
	menu->addChild(resetBtn);

	// Right column: 5 direct FPS & visual quality controls
	auto addCycleControl = [&](float y, char const* title, cocos2d::SEL_MenuHandler cb, CCLabelBMFont*& outValLabel, int infoTag) {
		auto* lbl = createRuLabel(title, 9.8f, 138.f);
		lbl->setAnchorPoint({ 0.f, 0.5f });
		lbl->setPosition({ 238.f, y + 6.f });
		page->addChild(lbl);

		outValLabel = createRuLabel("", 8.4f);
		outValLabel->setAnchorPoint({ 0.f, 0.5f });
		outValLabel->setPosition({ 238.f, y - 6.f });
		outValLabel->setColor({ 160, 232, 255 });
		page->addChild(outValLabel);

		auto* btnNode = createRuButton("Изм.", 46.f, 20.f, "GJ_button_04.png", 9.5f);
		auto* btn = CCMenuItemSpriteExtra::create(btnNode, this, cb);
		btn->setPosition({ 394.f, y });
		menu->addChild(btn);

		auto* infoSpr = CCSprite::createWithSpriteFrameName("GJ_infoIcon_001.png");
		infoSpr->setScale(0.42f);
		auto* infoBtn = CCMenuItemSpriteExtra::create(infoSpr, this, menu_selector(CapybaraPopup::onInfoButton));
		infoBtn->setPosition({ 428.f, y });
		infoBtn->setTag(infoTag);
		menu->addChild(infoBtn);
	};

	addCycleControl(210.f, "Масштаб рендера (FSR)", menu_selector(CapybaraPopup::onCycleRenderScale), m_renderScaleLabel, 25);
	addCycleControl(183.f, "Срез стат. декора", menu_selector(CapybaraPopup::onCycleDecoCull), m_decoCullLabel, 32);
	addCycleControl(156.f, "Шейдеры 2.2", menu_selector(CapybaraPopup::onCycleShaderRes), m_shaderResLabel, 21);
	addCycleControl(129.f, "Стабилизатор FPS", menu_selector(CapybaraPopup::onCycleObsPacer), m_obsPacerLabel, 18);
	addCycleControl(102.f, "Резкость (RCAS)", menu_selector(CapybaraPopup::onCycleRcas), m_rcasLabel, 9);
	addCycleControl( 75.f, "Количество частиц", menu_selector(CapybaraPopup::onCycleParticleScale), m_particleScaleLabel, 11);

	refreshGraphicsLabels();
}

void CapybaraPopup::buildBenchmarkTab(CCNode* page) {
	auto* menu = CCMenu::create();
	menu->setPosition({ 0.f, 0.f });
	page->addChild(menu);

	auto* autoLogBadge = createRuLabel("Авто-сбор логов каждого уровня: ВКЛ (level_logs/)", 9.6f, 415.f);
	autoLogBadge->setPosition({ m_size.width * 0.5f, 214.f });
	autoLogBadge->setColor({ 150, 250, 185 });
	page->addChild(autoLogBadge);

	addToggleRow(page, menu, 24.f, 188.f, "Сток-режим (тест без мода)", Settings::stockBypass.load(), menu_selector(CapybaraPopup::onToggleStockBypass), 26);

	auto* levelNode = createRuButton("Тест уровня (15 сек)", 186.f, 25.f, "GJ_button_02.png", 10.f);
	auto* levelBtn = CCMenuItemSpriteExtra::create(levelNode, this, menu_selector(CapybaraPopup::onRunLevelBench));
	levelBtn->setPosition({ 336.f, 188.f });
	menu->addChild(levelBtn);

	auto* reportBox = CCScale9Sprite::create("square02_small.png");
	reportBox->setContentSize({ 410.f, 76.f });
	reportBox->setPosition({ m_size.width * 0.5f, 130.f });
	reportBox->setOpacity(135);
	page->addChild(reportBox);

	m_benchPreviewLabel = createRuLabel(BenchmarkManager::get().lastReportShort().c_str(), 9.0f, 392.f);
	m_benchPreviewLabel->setPosition({ m_size.width * 0.5f, 130.f });
	m_benchPreviewLabel->setAlignment(kCCTextAlignmentCenter);
	page->addChild(m_benchPreviewLabel);

	auto* stressNode = createRuButton("Стресс-тест (синтетика)", 186.f, 25.f, "GJ_button_01.png", 9.8f);
	auto* stressBtn = CCMenuItemSpriteExtra::create(stressNode, this, menu_selector(CapybaraPopup::onRunStressBench));
	stressBtn->setPosition({ 128.f, 70.f });
	menu->addChild(stressBtn);

	auto* copyNode = createRuButton("Копировать отчет в буфер", 198.f, 25.f, "GJ_button_04.png", 9.8f);
	auto* copyBtn = CCMenuItemSpriteExtra::create(copyNode, this, menu_selector(CapybaraPopup::onCopyBenchReport));
	copyBtn->setPosition({ 332.f, 70.f });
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
	auto* toggler = CCMenuItemToggler::createWithStandardSprites(this, toggleCb, 0.58f);
	toggler->setPosition({ x + 10.f, y });
	toggler->toggle(initialVal);
	menu->addChild(toggler);

	auto* lbl = createRuLabel(label, 9.6f, 152.f);
	lbl->setAnchorPoint({ 0.f, 0.5f });
	lbl->setPosition({ x + 26.f, y });
	parent->addChild(lbl);

	auto* infoSpr = CCSprite::createWithSpriteFrameName("GJ_infoIcon_001.png");
	infoSpr->setScale(0.42f);
	auto* infoBtn = CCMenuItemSpriteExtra::create(infoSpr, this, menu_selector(CapybaraPopup::onInfoButton));
	infoBtn->setPosition({ x + 192.f, y });
	infoBtn->setTag(infoTag);
	menu->addChild(infoBtn);
}

void CapybaraPopup::refreshGraphicsLabels() {
	if (m_renderScaleLabel) {
		int v = Settings::renderScale.load(std::memory_order_relaxed);
		if (v >= 100) m_renderScaleLabel->setString("100% (Родное)");
		else if (v >= 85) m_renderScaleLabel->setString("85% (Качество)");
		else if (v >= 75) m_renderScaleLabel->setString("75% (Баланс +FPS)");
		else if (v >= 60) m_renderScaleLabel->setString("60% (Быстро ++FPS)");
		else m_renderScaleLabel->setString("50% (Ультра +++FPS)");
	}
	if (m_decoCullLabel) {
		int v = Settings::decoCullLevel.load(std::memory_order_relaxed);
		if (v <= 0) m_decoCullLabel->setString("Выкл (100% декор)");
		else if (v == 1) m_decoCullLabel->setString("-50% статики (+CPU)");
		else m_decoCullLabel->setString("Без статики (++CPU)");
	}
	if (m_shaderResLabel) {
		int v = Settings::shaderResScale.load(std::memory_order_relaxed);
		if (v < 0) m_shaderResLabel->setString("Выкл (+++FPS)");
		else if (v == 0) m_shaderResLabel->setString("Сток (2608px)");
		else if (v >= 100) m_shaderResLabel->setString("Родное (0% потерь)");
		else if (v >= 75) m_shaderResLabel->setString("75% (+FPS)");
		else m_shaderResLabel->setString("50% (++FPS)");
	}
	if (m_obsPacerLabel) {
		int v = Settings::obsFramePacerFps.load(std::memory_order_relaxed);
		m_obsPacerLabel->setString(v == 0 ? "Выкл (Без лимита)" : fmt::format("Ровные {} FPS", v).c_str());
	}
	if (m_rcasLabel) {
		int v = Settings::rcasSharpening.load(std::memory_order_relaxed);
		m_rcasLabel->setString(v == 0 ? "Выкл (Авто с FSR)" : fmt::format("Резкость {}%", v).c_str());
	}
	if (m_particleScaleLabel) {
		int v = Settings::particleScale.load(std::memory_order_relaxed);
		if (v == 0) m_particleScaleLabel->setString("0% (Выкл +FPS)");
		else m_particleScaleLabel->setString(fmt::format("{}% ({})", v, v == 100 ? "Сток" : "Меньше").c_str());
	}
}

void CapybaraPopup::reopenCurrentTab() {
	int tab = m_currentTab;
	this->onClose(nullptr);
	if (auto* popup = CapybaraPopup::create(tab)) {
		popup->show();
	}
}

void CapybaraPopup::onTabBtn(CCObject* sender) {
	if (sender) {
		switchTab(sender->getTag());
	}
}

void CapybaraPopup::onPresetAuto(CCObject*) {
	HardwareRouter::get().applyAutoTune();
	Settings::setBool("big-core-pin", Settings::bigCorePin, true);
	Settings::setBool("smart-vis-60hz", Settings::smartVis60Hz, false);
	Settings::setBool("turbo-force-ldm", Settings::turboForceLdm, false);
	Settings::setInt("deco-cull-level", Settings::decoCullLevel, 0, 0, 2);
	Settings::setBool("turbo-no-fade", Settings::turboNoFade, false);
	Settings::setBool("turbo-no-glow", Settings::turboNoGlow, false);
	Settings::setBool("turbo-no-additive", Settings::turboNoAdditive, false);
	Settings::setInt("render-scale", Settings::renderScale, 100, 50, 100);
	Settings::setInt("particle-scale", Settings::particleScale, 100, 0, 100);
#ifdef GEODE_IS_ANDROID
	if (Settings::obsFramePacerFps.load(std::memory_order_relaxed) >= 120) {
		Settings::setInt("obs-frame-pacer", Settings::obsFramePacerFps, 0, 0, 240);
	}
#endif
	HardwareRouter::get().pinMainThreadToBigCores();
	reopenCurrentTab();

	auto& hw = HardwareRouter::get();
	std::string msg = fmt::format(
		"Включен режим «Авто (0% LDM)»!\n\n"
		"Профиль: {} · ADPF буст CPU + BIG-ядра\n"
		"Графика на 100% оригинальная,\n"
		"работают только безопасные ускорения движка.",
		hw.tierName()
	);
	showRuInfoPopup("Режим: Авто (0% LDM)", msg);
}

void CapybaraPopup::onPresetSport(CCObject*) {
	HardwareRouter::get().applyAutoTune();
	Settings::setBool("big-core-pin", Settings::bigCorePin, true);
	Settings::setBool("smart-vis-60hz", Settings::smartVis60Hz, true);
	Settings::setBool("turbo-force-ldm", Settings::turboForceLdm, false);
	Settings::setInt("deco-cull-level", Settings::decoCullLevel, 0, 0, 2);
	Settings::setBool("turbo-no-fade", Settings::turboNoFade, false);
	Settings::setBool("turbo-no-glow", Settings::turboNoGlow, true);
	Settings::setBool("turbo-no-additive", Settings::turboNoAdditive, false);
	Settings::setInt("render-scale", Settings::renderScale, 75, 50, 100);
	Settings::setInt("shader-res-scale", Settings::shaderResScale, 50, -1, 100);
	Settings::setInt("particle-scale", Settings::particleScale, 50, 0, 100);
	Settings::setInt("rcas-sharpening", Settings::rcasSharpening, 25, 0, 100);
#ifdef GEODE_IS_ANDROID
	if (Settings::obsFramePacerFps.load(std::memory_order_relaxed) >= 120) {
		Settings::setInt("obs-frame-pacer", Settings::obsFramePacerFps, 0, 0, 240);
	}
#endif
	HardwareRouter::get().pinMainThreadToBigCores();
	reopenCurrentTab();

	showRuInfoPopup(
		"Режим: Спорт (+FPS)",
		"Баланс для стабильных 120 FPS и боссов!\n\n"
		"• ADPF буст CPU + Умная видимость 60Hz (-50% CPU Vis!)\n"
		"• Масштаб рендера: 75% · Шейдеры: 50% · Частицы: 50%\n"
		"• Убрано свечение, весь декор и боссы 100% на месте!"
	);
}

void CapybaraPopup::onPresetMaxFps(CCObject*) {
	HardwareRouter::get().applyAutoTune();
	Settings::setBool("big-core-pin", Settings::bigCorePin, true);
	Settings::setBool("smart-vis-60hz", Settings::smartVis60Hz, true);
	Settings::setBool("turbo-force-ldm", Settings::turboForceLdm, true);
	Settings::setInt("deco-cull-level", Settings::decoCullLevel, 1, 0, 2);
	Settings::setBool("turbo-no-fade", Settings::turboNoFade, false);
	Settings::setBool("turbo-no-glow", Settings::turboNoGlow, true);
	// NEVER hide Additive Blending automatically so bossfight lasers & warnings stay 100% readable!
	Settings::setBool("turbo-no-additive", Settings::turboNoAdditive, false);
	Settings::setInt("render-scale", Settings::renderScale, 60, 50, 100);
	Settings::setInt("shader-res-scale", Settings::shaderResScale, 50, -1, 100);
	Settings::setInt("particle-scale", Settings::particleScale, 25, 0, 100);
	Settings::setInt("rcas-sharpening", Settings::rcasSharpening, 25, 0, 100);
#ifdef GEODE_IS_ANDROID
	if (Settings::obsFramePacerFps.load(std::memory_order_relaxed) >= 120) {
		Settings::setInt("obs-frame-pacer", Settings::obsFramePacerFps, 0, 0, 240);
	}
#endif
	HardwareRouter::get().pinMainThreadToBigCores();
	reopenCurrentTab();

	showRuInfoPopup(
		"Режим: МАКС FPS (+++)",
		"Максимум FPS на монстр-уровнях (боссы видны!)\n\n"
		"• ADPF буст CPU + Умная видимость 60Hz\n"
		"• Нативный Force LDM + Срез стат. декора (-50%)\n"
		"• Рендер: 60% · Шейдеры: 50% · Частицы: 25%\n"
		"ВАЖНО: выйди и зайди в уровень заново!"
	);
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

void CapybaraPopup::onToggleAntiSlowMo(CCObject* sender) {
	auto* t = static_cast<CCMenuItemToggler*>(sender);
	Settings::setBool("anti-slowmo", Settings::antiSlowMo, !t->isToggled());
}

void CapybaraPopup::onToggleBigCorePin(CCObject* sender) {
	auto* t = static_cast<CCMenuItemToggler*>(sender);
	Settings::setBool("big-core-pin", Settings::bigCorePin, !t->isToggled());
	HardwareRouter::get().pinMainThreadToBigCores();
}

void CapybaraPopup::onToggleSmartVis(CCObject* sender) {
	auto* t = static_cast<CCMenuItemToggler*>(sender);
	Settings::setBool("smart-vis-60hz", Settings::smartVis60Hz, !t->isToggled());
}

void CapybaraPopup::onToggleHideButtons(CCObject* sender) {
	auto* t = static_cast<CCMenuItemToggler*>(sender);
	Settings::setBool("hide-menu-buttons", Settings::hideMenuButtons, !t->isToggled());
}

void CapybaraPopup::onToggleTurboNoGlow(CCObject* sender) {
	auto* t = static_cast<CCMenuItemToggler*>(sender);
	Settings::setBool("turbo-no-glow", Settings::turboNoGlow, !t->isToggled());
}

void CapybaraPopup::onToggleTurboNoAdditive(CCObject* sender) {
	auto* t = static_cast<CCMenuItemToggler*>(sender);
	Settings::setBool("turbo-no-additive", Settings::turboNoAdditive, !t->isToggled());
}

void CapybaraPopup::onToggleTurboForceLdm(CCObject* sender) {
	auto* t = static_cast<CCMenuItemToggler*>(sender);
	Settings::setBool("turbo-force-ldm", Settings::turboForceLdm, !t->isToggled());
}

void CapybaraPopup::onToggleTurboNoFade(CCObject* sender) {
	auto* t = static_cast<CCMenuItemToggler*>(sender);
	Settings::setBool("turbo-no-fade", Settings::turboNoFade, !t->isToggled());
}

void CapybaraPopup::onToggleStockBypass(CCObject* sender) {
	auto* t = static_cast<CCMenuItemToggler*>(sender);
	Settings::stockBypass.store(!t->isToggled(), std::memory_order_relaxed);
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

void CapybaraPopup::onCycleRenderScale(CCObject*) {
	int cur = Settings::renderScale.load(std::memory_order_relaxed);
	int next = 100;
	if (cur >= 100) next = 85;
	else if (cur >= 85) next = 75;
	else if (cur >= 75) next = 60;
	else if (cur >= 60) next = 50;
	else next = 100;
	Settings::setInt("render-scale", Settings::renderScale, next, 50, 100);
	refreshGraphicsLabels();
}

void CapybaraPopup::onCycleDecoCull(CCObject*) {
	int cur = Settings::decoCullLevel.load(std::memory_order_relaxed);
	int next = (cur + 1) % 3;
	Settings::setInt("deco-cull-level", Settings::decoCullLevel, next, 0, 2);
	refreshGraphicsLabels();
}

void CapybaraPopup::onCycleShaderRes(CCObject*) {
	int cur = Settings::shaderResScale.load(std::memory_order_relaxed);
	int next = 100;
	if (cur >= 100) next = 75;
	else if (cur >= 75) next = 50;
	else if (cur >= 50) next = -1;
	else if (cur < 0) next = 0;
	else next = 100;
	Settings::setInt("shader-res-scale", Settings::shaderResScale, next, -1, 100);
	refreshGraphicsLabels();
}

void CapybaraPopup::onCycleObsPacer(CCObject*) {
	int cur = Settings::obsFramePacerFps.load(std::memory_order_relaxed);
	int next = 0;
	if (cur == 0) next = 60;
	else if (cur <= 60) next = 90;
	else if (cur <= 90) next = 120;
	else if (cur <= 120) next = 144;
	else if (cur <= 144) next = 240;
	else next = 0;
	Settings::setInt("obs-frame-pacer", Settings::obsFramePacerFps, next, 0, 240);
	refreshGraphicsLabels();
}

void CapybaraPopup::onCycleParticleScale(CCObject*) {
	int cur = Settings::particleScale.load(std::memory_order_relaxed);
	int next = (cur <= 0) ? 100 : (cur - 25);
	Settings::setInt("particle-scale", Settings::particleScale, next, 0, 100);
	refreshGraphicsLabels();
}

void CapybaraPopup::onCycleRcas(CCObject*) {
	int cur = Settings::rcasSharpening.load(std::memory_order_relaxed);
	int next = (cur >= 100) ? 0 : (cur + 25);
	Settings::setInt("rcas-sharpening", Settings::rcasSharpening, next, 0, 100);
	refreshGraphicsLabels();
}

void CapybaraPopup::onResetDefaults(CCObject*) {
	Settings::resetDefaults();
	reopenCurrentTab();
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
	std::string title = "Capybara";
	std::string desc = "";
	switch (tag) {
		case 1:
			title = "GPU-буфер (без фризов)";
			desc = "Передает геометрию в видеокарту через быстрый\nтройной кольцевой буфер (GL 4.4 / Orphan).\nУбирает микрофризы OpenGL.\nНе ухудшает графику!";
			break;
		case 4:
			title = "Очистка спящих частиц";
			desc = "Пропускает расчеты и отрисовку невидимых\nили неактивных систем частиц.\nНе ухудшает графику!";
			break;
		case 5:
			title = "Счетчик и график FPS";
			desc = "Показывает FPS, 1% Low, цветной график\nстабильности кадров и время каждой фазы.\nНа ПК включается клавишей F8.";
			break;
		case 6:
			title = "Компактный счетчик";
			desc = "Минималистичный счетчик в 2 строчки —\nудобно для чистой записи видео и стримов.";
			break;
		case 9:
			title = "Резкость (FidelityFX RCAS)";
			desc = "Умная резкость без ореолов (алгоритм AMD).\nДелает картинку четкой даже при снижении\nмасштаба рендера (FSR) или сжатии видео.";
			break;
		case 11:
			title = "Количество частиц";
			desc = "Снижает число частиц (дым, искры, порталы).\n100% = оригинал.\n0% = полностью отключает частицы (+FPS)!";
			break;
		case 12:
			title = "Быстрые батчи";
			desc = "Считает позиции спрайтов параллельно на ядрах\nCPU и пропускает неподвижные объекты.\n100% оригинальная картинка!";
			break;
		case 14:
			title = "Быстрая Z-сортировка";
			desc = "Заменяет медленную сортировку Cocos2d-x O(N^2)\nна быструю O(N log N) std::stable_sort.\nУбирает подвисания при смене слоев.";
			break;
		case 15:
			title = "Частицы на GPU";
			desc = "Переносит расчет поворота и вершин частиц\nпрямо на видеокарту (glDrawArraysInstanced).\nВ 3 раза меньше нагрузки на процессор!";
			break;
		case 16:
			title = "Многопоточность CPU";
			desc = "Задействует свободные ядра процессора\nдля обсчета тяжелых сцен и копирования данных.\n(На Android до 4 ядер, на ПК до 6 ядер).";
			break;
		case 18:
			title = "Стабилизатор FPS";
			desc = "Держит ровные интервалы между кадрами\n(60 / 90 / 120 / 144 / 240 FPS).\nЕсли FPS скачет 120->45, поставь 60 или 90\nдля идеально плавной и стабильной игры!";
			break;
		case 19:
			title = "Частичная загрузка";
			desc = "Отправляет в видеокарту только те спрайты,\nкоторые реально сдвинулись, вместо всего\nслоя целиком. Экономит память в разы!";
			break;
		case 20:
			title = "Кэш цветов (HSV)";
			desc = "Запоминает повторяющиеся расчеты цветов\nна уровнях с пульсациями и Area Tint.\n100% точные цвета, меньше нагрузки на CPU!";
			break;
		case 21:
			title = "Шейдеры 2.2";
			desc = "Игра рендерит шейдеры 2.2 в огромные 2608x2608!\n• Родное = 0% потерь качества, но быстрее\n• 75% / 50% = сильно меньше нагрузки GPU\n• Выкл = максимум FPS на шейдерных уровнях!";
			break;
		case 22:
			title = "Скрыть кнопки в меню";
			desc = "Убирает круглые иконки капибары из меню\n(на ПК окно всегда открывается по F9).\nПрименяется при переходе в другое меню.";
			break;
		case 23:
			title = "Убрать свечение (+FPS)";
			desc = "Мгновенно отключает 9 слоев свечения (Glow)\nвнутри уровня. Срезает нагрузку на видеокарту\nв 2-4 раза! Блоки и шипы остаются четкими.";
			break;
		case 24:
			title = "Убрать наложения (экстрим)";
			desc = "Отключает полупрозрачные слои Additive Blending.\nВНИМАНИЕ: в некоторых боссфайтах (как Bussin)\nлазеры и атаки боссов нарисованы на этих слоях!\nЛучше использовать Force LDM и Без свечения.";
			break;
		case 25:
			title = "Масштаб рендера (FSR)";
			desc = "Рендерит уровень в сниженном разрешении\n(85/75/60/50%) и четко растягивает через RCAS.\nОгромный буст FPS и стабильности на 1.5K/2K\nэкранах! Меню всегда остается 100% четким.";
			break;
		case 26:
			title = "Сток-режим (тест без мода)";
			desc = "Временно отключает ВСЕ оптимизации Capybara,\nоставляя только авто-сбор логов прохождения.\nПройди один уровень со Сток-режимом и без него,\nчтобы честно сравнить реальные FPS и фризы!";
			break;
		case 27:
			title = "Force LDM (без HD-декора)";
			desc = "При загрузке уровня пропускает чистый High-Detail\nдекор (НИКОГДА не трогает триггеры, блоки, шипы,\nпорталы и атаки боссов!). Сильно разгружает CPU\nв MoveActions и Visibility! Перезайди в уровень.";
			break;
		case 28:
			title = "Без эффектов появления (+CPU)";
			desc = "Включает DontFade и DontEnter при загрузке уровня.\nУбирает тяжелый обсчет плавного появления блоков\nпо краям экрана в updateVisibility! Геймплей и\nбоссфайты остаются на 100% читаемыми.";
			break;
		case 29:
			title = "Анти-СлоуМо (откл. SmoothFix)";
			desc = "Блокирует встроенный Smooth Fix в GD, который\nна 120 Гц экранах при любом падении FPS намеренно\nпереводит всю игру в замедление (слоу-мо)!\nРекомендуется держать всегда ВКЛ.";
			break;
		case 30:
			title = "BIG-ядра + Android ADPF буст";
			desc = "Привязывает поток GD к быстрым ядрам (A720/X4)\nи через Android ADPF PerformanceHint сообщает\nпроцессору держать 2.8-3.0 GHz на тяжелых кадрах\nвместо сброса частоты до 1.5 GHz! (На ПК: приоритет).";
			break;
		case 31:
			title = "Умная видимость 60Hz (+CPU)";
			desc = "На 120/240 Гц экранах запускает тяжелый скан\nPlayLayer::updateVisibility в 60 Гц (как в 60 FPS),\nоставляя физику 240 Гц, движения, камеру и рендер\nна полных 120/240 FPS! Режет нагрузку Visibility в 2x!";
			break;
		case 32:
			title = "Срез статического декора";
			desc = "На загрузке режет ТОЛЬКО чистую фоновую статику\n(Decoration без Group ID — m_groupCount == 0).\nНИКОГДА не трогает блоки, шипы, порталы, триггеры\nи боссфайты! Перезайди в уровень после изменения.";
			break;
		default:
			desc = "Capybara — оптимизация и графика для GD.";
			break;
	}
	showRuInfoPopup(title, desc);
}

} // namespace capybara
