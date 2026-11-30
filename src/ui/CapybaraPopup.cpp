#include "ui/CapybaraPopup.hpp"
#include "core/Config.hpp"
#include "core/HardwareInfo.hpp"
#include "core/ModuleRegistry.hpp"
#include "core/SimdMath.hpp"
#include "modules/DesktopGLRingModule.hpp"
#include "modules/FsrScalerModule.hpp"
#include "telemetry/Benchmark.hpp"
#include "telemetry/DeviceMonitor.hpp"
#include "telemetry/Profiler.hpp"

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
	HardwareInfo::get().detectGL();
	ModuleRegistry::get().dispatchGLReady();
	SimdMath::detect();

	auto* titleLbl = createRuLabel("Capybara — Оптимизация FPS", 16.5f, 380.f);
	titleLbl->setPosition({ m_size.width * 0.5f, m_size.height - 22.f });
	titleLbl->setColor({ 255, 228, 120 });
	m_mainLayer->addChild(titleLbl);

#ifdef GEODE_IS_ANDROID
	auto* subtitle = createRuLabel("Модульная база + X-Ray диагностика телефона · Android64", 9.5f, 430.f);
#else
	auto* subtitle = createRuLabel("Модульная база + X-Ray профайлер · [F8 График | F9 Меню | F10 Тест]", 9.2f, 430.f);
#endif
	subtitle->setPosition({ m_size.width * 0.5f, m_size.height - 42.f });
	subtitle->setColor({ 175, 228, 255 });
	m_mainLayer->addChild(subtitle);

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

	buildModesTab(m_pages[0]);
	buildGraphicsTab(m_pages[1]);
	buildDiagnosticsTab(m_pages[2]);

	auto* statusPanel = CCScale9Sprite::create("square02_small.png");
	statusPanel->setContentSize({ 436.f, 28.f });
	statusPanel->setPosition({ m_size.width * 0.5f, 27.f });
	statusPanel->setOpacity(135);
	m_mainLayer->addChild(statusPanel);

	auto& hw = HardwareInfo::get();
	std::string gpu = hw.gpuRenderer();
	if (gpu.size() > 24) {
		gpu = gpu.substr(0, 24) + "...";
	}
	std::string statusText = fmt::format(
		"{} · {} · {} · v1.2.0",
		gpu, hw.tierName(), DesktopGLRingModule::get().backendName()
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

	const char* names[3] = { "Режимы", "Графика и FPS", "Диагностика" };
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

void CapybaraPopup::buildModesTab(CCNode* page) {
	auto* menu = CCMenu::create();
	menu->setPosition({ 0.f, 0.f });
	page->addChild(menu);

	auto* presetLbl = createRuLabel("Быстрый выбор режима (1 клик):", 9.5f, 410.f);
	presetLbl->setPosition({ m_size.width * 0.5f, 217.f });
	presetLbl->setColor({ 255, 230, 145 });
	page->addChild(presetLbl);

	auto* p1 = createRuButton("Качество", 130.f, 26.f, "GJ_button_01.png", 11.f);
	auto* b1 = CCMenuItemSpriteExtra::create(p1, this, menu_selector(CapybaraPopup::onPresetQuality));
	b1->setPosition({ 92.f, 194.f });
	menu->addChild(b1);

	auto* p2 = createRuButton("Баланс", 130.f, 26.f, "GJ_button_02.png", 11.f);
	auto* b2 = CCMenuItemSpriteExtra::create(p2, this, menu_selector(CapybaraPopup::onPresetBalanced));
	b2->setPosition({ 232.f, 194.f });
	menu->addChild(b2);

	auto* p3 = createRuButton("Максимум FPS", 130.f, 26.f, "GJ_button_06.png", 10.8f);
	auto* b3 = CCMenuItemSpriteExtra::create(p3, this, menu_selector(CapybaraPopup::onPresetMaxFps));
	b3->setPosition({ 372.f, 194.f });
	menu->addChild(b3);

	// Left column: Real, proven optimizations only
	addToggleRow(page, menu, 24.f, 166.f, "240Hz батчинг декора", Settings::substepDecoOpt.load(), menu_selector(CapybaraPopup::onToggleSubstepDecoOpt), 16);
	addToggleRow(page, menu, 24.f, 144.f, "Пропуск пустых батчей", Settings::batchFastPath.load(), menu_selector(CapybaraPopup::onToggleBatchFastPath), 1);
	addToggleRow(page, menu, 24.f, 122.f, "Очистка спящих частиц", Settings::particleCull.load(), menu_selector(CapybaraPopup::onToggleParticleCull), 2);
	addToggleRow(page, menu, 24.f, 100.f, "Убрать свечение (+FPS)", Settings::turboNoGlow.load(), menu_selector(CapybaraPopup::onToggleTurboNoGlow), 3);
	addToggleRow(page, menu, 24.f,  78.f, "Force LDM (нативный)", Settings::turboForceLdm.load(), menu_selector(CapybaraPopup::onToggleTurboForceLdm), 4);

	// Right column: HUD & Desktop-specific options
	addToggleRow(page, menu, 238.f, 166.f, "Счетчик и график FPS", Settings::profilerOverlay.load(), menu_selector(CapybaraPopup::onToggleProfiler), 5);
	addToggleRow(page, menu, 238.f, 144.f, "Компактный счетчик", Settings::profilerCompact.load(), menu_selector(CapybaraPopup::onToggleCompact), 6);
	addToggleRow(page, menu, 238.f, 122.f, "Скрыть кнопки в меню", Settings::hideMenuButtons.load(), menu_selector(CapybaraPopup::onToggleHideButtons), 7);
#ifndef GEODE_IS_ANDROID
	addToggleRow(page, menu, 238.f, 100.f, "GPU-буфер (GL 4.4)", Settings::gpuRingBuffer.load(), menu_selector(CapybaraPopup::onToggleGpuRing), 8);
#endif
	auto* resetNode = createRuButton("Сбросить настройки", 174.f, 20.f, "GJ_button_06.png", 9.6f);
	auto* resetBtn = CCMenuItemSpriteExtra::create(resetNode, this, menu_selector(CapybaraPopup::onResetDefaults));
	resetBtn->setPosition({ 335.f, 78.f });
	menu->addChild(resetBtn);

	auto* note = createRuLabel("Только проверенные оптимизации — без костылей и без скрытия атак боссов.", 8.6f, 420.f);
	note->setPosition({ m_size.width * 0.5f, 57.f });
	note->setColor({ 165, 245, 195 });
	page->addChild(note);
}

void CapybaraPopup::buildGraphicsTab(CCNode* page) {
	auto* menu = CCMenu::create();
	menu->setPosition({ 0.f, 0.f });
	page->addChild(menu);

	auto addCycleControl = [&](float x, float y, float labelW, char const* title, cocos2d::SEL_MenuHandler cb, CCLabelBMFont*& outValLabel, int infoTag) {
		auto* lbl = createRuLabel(title, 10.2f, labelW);
		lbl->setAnchorPoint({ 0.f, 0.5f });
		lbl->setPosition({ x, y + 7.f });
		page->addChild(lbl);

		outValLabel = createRuLabel("", 8.8f, labelW);
		outValLabel->setAnchorPoint({ 0.f, 0.5f });
		outValLabel->setPosition({ x, y - 7.f });
		outValLabel->setColor({ 160, 232, 255 });
		page->addChild(outValLabel);

		auto* btnNode = createRuButton("Изм.", 54.f, 22.f, "GJ_button_04.png", 9.8f);
		auto* btn = CCMenuItemSpriteExtra::create(btnNode, this, cb);
		btn->setPosition({ x + labelW + 46.f, y });
		menu->addChild(btn);

		auto* infoSpr = CCSprite::createWithSpriteFrameName("GJ_infoIcon_001.png");
		infoSpr->setScale(0.45f);
		auto* infoBtn = CCMenuItemSpriteExtra::create(infoSpr, this, menu_selector(CapybaraPopup::onInfoButton));
		infoBtn->setPosition({ x + labelW + 86.f, y });
		infoBtn->setTag(infoTag);
		menu->addChild(infoBtn);
	};

	addCycleControl(34.f, 206.f, 290.f, "Масштаб рендера (FSR)", menu_selector(CapybaraPopup::onCycleRenderScale), m_renderScaleLabel, 10);
	addCycleControl(34.f, 174.f, 290.f, "Шейдеры 2.2 (фикс 2608px)", menu_selector(CapybaraPopup::onCycleShaderRes), m_shaderResLabel, 11);
	addCycleControl(34.f, 142.f, 290.f, "Количество частиц", menu_selector(CapybaraPopup::onCycleParticleScale), m_particleScaleLabel, 12);
	addCycleControl(34.f, 110.f, 290.f, "Резкость апскейла (RCAS)", menu_selector(CapybaraPopup::onCycleRcas), m_rcasLabel, 13);
	addCycleControl(34.f,  78.f, 290.f, "Лимит FPS (нагрев / OBS)", menu_selector(CapybaraPopup::onCycleObsPacer), m_obsPacerLabel, 14);

#ifndef GEODE_IS_ANDROID
	addToggleRow(page, menu, 24.f, 55.f, "30 FPS в фоне (ПК)", Settings::bgDynamicFps.load(), menu_selector(CapybaraPopup::onToggleBgDynamicFps), 9);
	auto* resetNode = createRuButton("Сбросить всё", 120.f, 20.f, "GJ_button_06.png", 9.5f);
	auto* resetBtn = CCMenuItemSpriteExtra::create(resetNode, this, menu_selector(CapybaraPopup::onResetDefaults));
	resetBtn->setPosition({ 372.f, 55.f });
	menu->addChild(resetBtn);
#endif

	refreshGraphicsLabels();
}

void CapybaraPopup::buildDiagnosticsTab(CCNode* page) {
	auto* menu = CCMenu::create();
	menu->setPosition({ 0.f, 0.f });
	page->addChild(menu);

	auto* autoLogBadge = createRuLabel("Авто-лог каждого уровня + X-Ray CPU: ВКЛ (level_logs/)", 9.5f, 415.f);
	autoLogBadge->setPosition({ m_size.width * 0.5f, 214.f });
	autoLogBadge->setColor({ 150, 250, 185 });
	page->addChild(autoLogBadge);

	addToggleRow(page, menu, 24.f, 188.f, "Сток-режим (тест без мода)", Settings::stockBypass.load(), menu_selector(CapybaraPopup::onToggleStockBypass), 15);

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
		if (v >= 100) m_renderScaleLabel->setString("100% (Родное разрешение)");
		else if (v >= 85) m_renderScaleLabel->setString("85% (Высокое качество)");
		else if (v >= 75) m_renderScaleLabel->setString("75% (Баланс +FPS)");
		else if (v >= 60) m_renderScaleLabel->setString("60% (Быстро ++FPS)");
		else m_renderScaleLabel->setString("50% (Максимум +++FPS)");
	}
	if (m_shaderResLabel) {
		int v = Settings::shaderResScale.load(std::memory_order_relaxed);
		if (v < 0) m_shaderResLabel->setString("Выкл (максимум FPS)");
		else if (v == 0) m_shaderResLabel->setString("Сток (баг 2608px)");
		else if (v >= 100) m_shaderResLabel->setString("Родное (100%, без бага)");
		else if (v >= 75) m_shaderResLabel->setString("75% (+FPS)");
		else m_shaderResLabel->setString("50% (++FPS)");
	}
	if (m_particleScaleLabel) {
		int v = Settings::particleScale.load(std::memory_order_relaxed);
		if (v == 0) m_particleScaleLabel->setString("0% (Выкл +FPS)");
		else m_particleScaleLabel->setString(fmt::format("{}% ({})", v, v == 100 ? "Сток" : "Снижено").c_str());
	}
	if (m_rcasLabel) {
		int v = Settings::rcasSharpening.load(std::memory_order_relaxed);
		m_rcasLabel->setString(v == 0 ? "Выкл (билинейный апскейл)" : fmt::format("Резкость {}% (с FSR)", v).c_str());
	}
	if (m_obsPacerLabel) {
		int v = Settings::obsFramePacerFps.load(std::memory_order_relaxed);
		if (v == 0) {
			m_obsPacerLabel->setString("Выкл (без лимита)");
		} else {
			m_obsPacerLabel->setString(fmt::format("Лимит {} FPS", v).c_str());
		}
	}
}

void CapybaraPopup::reopenCurrentTab() {
	int tab = m_currentTab;
	this->onClose(nullptr);
	if (auto* p = CapybaraPopup::create(tab)) {
		p->show();
	}
}

void CapybaraPopup::onTabBtn(CCObject* sender) {
	if (auto* node = static_cast<CCNode*>(sender)) {
		switchTab(std::clamp(node->getTag(), 0, 2));
	}
}

void CapybaraPopup::onPresetQuality(CCObject*) {
	Settings::stockBypass.store(false, std::memory_order_relaxed);
	Settings::setBool("substep-deco-opt", Settings::substepDecoOpt, true);
	Settings::setBool("batch-fastpath", Settings::batchFastPath, true);
	Settings::setBool("particle-cull", Settings::particleCull, true);
	Settings::setBool("gpu-ring-buffer", Settings::gpuRingBuffer, true);
	Settings::setBool("turbo-no-glow", Settings::turboNoGlow, false);
	Settings::setBool("turbo-force-ldm", Settings::turboForceLdm, false);
	Settings::setInt("render-scale", Settings::renderScale, 100, 50, 100);
	Settings::setInt("rcas-sharpening", Settings::rcasSharpening, 0, 0, 100);
	Settings::setInt("shader-res-scale", Settings::shaderResScale, 100, -1, 100);
	Settings::setInt("particle-scale", Settings::particleScale, 100, 0, 100);
	Settings::setInt("obs-frame-pacer", Settings::obsFramePacerFps, 0, 0, 240);
	reopenCurrentTab();
	showRuInfoPopup(
		"Режим: Качество",
		"100% оригинальная картинка (0% LDM)!\n\n"
		"• Рендер: 100% (родное)\n"
		"• Шейдеры 2.2: 100% (фикс бага 2608px)\n"
		"• Свечение и частицы: 100% (сток)\n"
		"• Включены только безопасные оптимизации."
	);
}

void CapybaraPopup::onPresetBalanced(CCObject*) {
	Settings::stockBypass.store(false, std::memory_order_relaxed);
	Settings::setBool("substep-deco-opt", Settings::substepDecoOpt, true);
	Settings::setBool("batch-fastpath", Settings::batchFastPath, true);
	Settings::setBool("particle-cull", Settings::particleCull, true);
	Settings::setBool("gpu-ring-buffer", Settings::gpuRingBuffer, true);
	Settings::setBool("turbo-no-glow", Settings::turboNoGlow, true);
	Settings::setBool("turbo-force-ldm", Settings::turboForceLdm, false);
	Settings::setInt("render-scale", Settings::renderScale, 75, 50, 100);
	Settings::setInt("rcas-sharpening", Settings::rcasSharpening, 25, 0, 100);
	Settings::setInt("shader-res-scale", Settings::shaderResScale, 50, -1, 100);
	Settings::setInt("particle-scale", Settings::particleScale, 50, 0, 100);
	Settings::setInt("obs-frame-pacer", Settings::obsFramePacerFps, 0, 0, 240);
	reopenCurrentTab();
	showRuInfoPopup(
		"Режим: Баланс",
		"Оптимальный баланс FPS и читаемости!\n\n"
		"• Рендер: 75% + резкость RCAS 25%\n"
		"• Шейдеры 2.2: 50% | Частицы: 50%\n"
		"• Свечение: Выкл (боссы и атаки видны)\n"
		"• Меньше нагрузка и нагрев GPU."
	);
}

void CapybaraPopup::onPresetMaxFps(CCObject*) {
	Settings::stockBypass.store(false, std::memory_order_relaxed);
	Settings::setBool("substep-deco-opt", Settings::substepDecoOpt, true);
	Settings::setBool("batch-fastpath", Settings::batchFastPath, true);
	Settings::setBool("particle-cull", Settings::particleCull, true);
	Settings::setBool("gpu-ring-buffer", Settings::gpuRingBuffer, true);
	Settings::setBool("turbo-no-glow", Settings::turboNoGlow, true);
	Settings::setBool("turbo-force-ldm", Settings::turboForceLdm, true);
	Settings::setInt("render-scale", Settings::renderScale, 60, 50, 100);
	Settings::setInt("rcas-sharpening", Settings::rcasSharpening, 25, 0, 100);
	Settings::setInt("shader-res-scale", Settings::shaderResScale, -1, -1, 100);
	Settings::setInt("particle-scale", Settings::particleScale, 25, 0, 100);
	Settings::setInt("obs-frame-pacer", Settings::obsFramePacerFps, 0, 0, 240);
	reopenCurrentTab();
	showRuInfoPopup(
		"Режим: Максимум FPS",
		"Максимальная разгрузка для тяжелых уровней!\n\n"
		"• Рендер: 60% + резкость RCAS 25%\n"
		"• Шейдеры 2.2: Выкл | Частицы: 25%\n"
		"• Свечение: Выкл | Нативный Force LDM: Вкл\n"
		"• Атаки боссов и наложения сохранены.\n"
		"Перезайди в уровень для Force LDM."
	);
}

void CapybaraPopup::onToggleGpuRing(CCObject* sender) {
	auto* t = static_cast<CCMenuItemToggler*>(sender);
	Settings::setBool("gpu-ring-buffer", Settings::gpuRingBuffer, !t->isToggled());
}

void CapybaraPopup::onToggleSubstepDecoOpt(CCObject* sender) {
	auto* t = static_cast<CCMenuItemToggler*>(sender);
	Settings::setBool("substep-deco-opt", Settings::substepDecoOpt, !t->isToggled());
}

void CapybaraPopup::onToggleBatchFastPath(CCObject* sender) {
	auto* t = static_cast<CCMenuItemToggler*>(sender);
	Settings::setBool("batch-fastpath", Settings::batchFastPath, !t->isToggled());
}

void CapybaraPopup::onToggleParticleCull(CCObject* sender) {
	auto* t = static_cast<CCMenuItemToggler*>(sender);
	Settings::setBool("particle-cull", Settings::particleCull, !t->isToggled());
}

void CapybaraPopup::onToggleBgDynamicFps(CCObject* sender) {
	auto* t = static_cast<CCMenuItemToggler*>(sender);
	Settings::setBool("bg-dynamic-fps", Settings::bgDynamicFps, !t->isToggled());
}

void CapybaraPopup::onToggleHideButtons(CCObject* sender) {
	auto* t = static_cast<CCMenuItemToggler*>(sender);
	Settings::setBool("hide-menu-buttons", Settings::hideMenuButtons, !t->isToggled());
}

void CapybaraPopup::onToggleTurboNoGlow(CCObject* sender) {
	auto* t = static_cast<CCMenuItemToggler*>(sender);
	Settings::setBool("turbo-no-glow", Settings::turboNoGlow, !t->isToggled());
}

void CapybaraPopup::onToggleTurboForceLdm(CCObject* sender) {
	auto* t = static_cast<CCMenuItemToggler*>(sender);
	Settings::setBool("turbo-force-ldm", Settings::turboForceLdm, !t->isToggled());
}

void CapybaraPopup::onToggleStockBypass(CCObject* sender) {
	auto* t = static_cast<CCMenuItemToggler*>(sender);
	Settings::stockBypass.store(!t->isToggled(), std::memory_order_relaxed);
}

void CapybaraPopup::onToggleProfiler(CCObject* sender) {
	auto* t = static_cast<CCMenuItemToggler*>(sender);
	Settings::setBool("profiler-overlay", Settings::profilerOverlay, !t->isToggled());
}

void CapybaraPopup::onToggleCompact(CCObject* sender) {
	auto* t = static_cast<CCMenuItemToggler*>(sender);
	Settings::setBool("profiler-compact", Settings::profilerCompact, !t->isToggled());
}

void CapybaraPopup::onCycleRenderScale(CCObject*) {
	int cur = Settings::renderScale.load(std::memory_order_relaxed);
	int next = 85;
	if (cur >= 100) next = 85;
	else if (cur >= 85) next = 75;
	else if (cur >= 75) next = 60;
	else if (cur >= 60) next = 50;
	else next = 100;
	Settings::setInt("render-scale", Settings::renderScale, next, 50, 100);
	refreshGraphicsLabels();
}

void CapybaraPopup::onCycleShaderRes(CCObject*) {
	int cur = Settings::shaderResScale.load(std::memory_order_relaxed);
	int next = 75;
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
#ifdef GEODE_IS_ANDROID
	int next = 0;
	if (cur == 0) next = 60;
	else if (cur <= 60) next = 90;
	else next = 0;
#else
	int next = 0;
	if (cur == 0) next = 60;
	else if (cur <= 60) next = 90;
	else if (cur <= 90) next = 120;
	else if (cur <= 120) next = 144;
	else if (cur <= 144) next = 240;
	else next = 0;
#endif
	Settings::setInt("obs-frame-pacer", Settings::obsFramePacerFps, next, 0, 240);
	refreshGraphicsLabels();
}

void CapybaraPopup::onCycleParticleScale(CCObject*) {
	int cur = Settings::particleScale.load(std::memory_order_relaxed);
	int next = 75;
	if (cur >= 100) next = 75;
	else if (cur >= 75) next = 50;
	else if (cur >= 50) next = 25;
	else if (cur >= 25) next = 0;
	else next = 100;
	Settings::setInt("particle-scale", Settings::particleScale, next, 0, 100);
	refreshGraphicsLabels();
}

void CapybaraPopup::onCycleRcas(CCObject*) {
	int cur = Settings::rcasSharpening.load(std::memory_order_relaxed);
	int next = (cur + 25) % 125;
	Settings::setInt("rcas-sharpening", Settings::rcasSharpening, next, 0, 100);
	refreshGraphicsLabels();
}

void CapybaraPopup::onResetDefaults(CCObject*) {
	Settings::stockBypass.store(false, std::memory_order_relaxed);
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
	int tag = sender ? static_cast<CCNode*>(sender)->getTag() : 0;
	char const* title = "Справка";
	char const* body = "Настройка оптимизации Capybara.";

	switch (tag) {
		case 1:
			title = "Пропуск пустых батчей";
			body = "Пропускает пустые или невидимые слои CCSpriteBatchNode\nдо обращения к OpenGL. 0% потерь графики.";
			break;
		case 2:
			title = "Очистка спящих частиц";
			body = "Не обновляет и не рисует неактивные, скрытые\nили полностью прозрачные генераторы частиц.";
			break;
		case 3:
			title = "Убрать свечение (+FPS)";
			body = "Отключает 9 слоев свечения (Glow) и запрещает\nсоздание лишних glow-спрайтов при загрузке.\nНе скрывает атаки боссов и не портит читаемость.";
			break;
		case 4:
			title = "Force LDM (нативный)";
			body = "Включает встроенный LDM самой игры на момент\nзагрузки уровня (не меняя сохранение уровня).\nРеально снижает число объектов и нагрузку на CPU.\nНужен перезаход в уровень.";
			break;
		case 5:
			title = "Счетчик и график FPS";
			body = "Показывает FPS, 1% Low, график фреймтайма\nи раскладку времени кадра внутри уровня.";
			break;
		case 6:
			title = "Компактный счетчик";
			body = "Минималистичный HUD в 2 строки:\nFPS, 1% Low и количество Draw Calls.";
			break;
		case 7:
			title = "Скрыть кнопки в меню";
			body = "Убирает круглую иконку Капибары из меню.\nНа ПК окно всегда открывается клавишей F9.";
			break;
		case 8:
			title = "GPU-буфер (Windows GL 4.4)";
			body = "Тройная буферизация VRAM (48 МБ) через\nPersistent Mapped Buffer на ПК.\nУбирает задержки загрузки вершин в OpenGL.";
			break;
		case 9:
			title = "30 FPS в фоне (ПК)";
			body = "Ограничивает FPS до 30, когда окно игры свернуто\nили не в фокусе — экономит ресурсы ПК.";
			break;
		case 10:
			title = "Масштаб рендера (FSR)";
			body = "Рендерит уровень в сниженном разрешении (50-85%)\nи масштабирует на экран за 1 проход.\nСнижает нагрузку и нагрев GPU на Android.\nМеню всегда остается в 100% четкости.";
			break;
		case 11:
			title = "Шейдеры 2.2 (фикс 2608px)";
			body = "Исправляет баг GD 2.2, из-за которого шейдеры\nрендерятся в гигантский буфер 2608x2608.\nМожно выбрать 100% (родное), 75%, 50% или Выкл.";
			break;
		case 12:
			title = "Количество частиц";
			body = "Масштабирует число частиц (от 100% до 0%).\nСнижение до 50% или 25% убирает заметные\nпросадки на уровнях со спамом частиц.";
			break;
		case 13:
			title = "Резкость апскейла (RCAS)";
			body = "Фильтр четкости AMD FidelityFX RCAS.\nНа Android работает только совместно с FSR (<100%),\nчтобы не вызывать тяжелых копий буфера на Adreno.";
			break;
		case 14:
			title = "Лимит FPS (нагрев / OBS)";
			body = "На Android: мягкий лимит 60 или 90 FPS (без spin-wait)\nпомогает избежать перегрева и троттлинга CPU.\nНа ПК: точный Frame Pacer для плавной записи OBS.";
			break;
		case 15:
			title = "Сток-режим (тест без мода)";
			body = "Полностью отключает все оптимизации Capybara,\nоставляя только точный замер и лог уровня.\nИдеально для честного сравнения ДО и ПОСЛЕ.";
			break;
		case 16:
			title = "240Hz батчинг декора";
			body = "Ускоряет CPU на тяжелых уровнях без потерь физики!\nВсе хитбоксы, триггеры, пивоты и родители всегда\nобновляются на 240Hz, а чистый визуальный декор\nобъединяется между невидимыми 240Hz подшагами.";
			break;
		default:
			break;
	}

	showRuInfoPopup(title, body);
}

} // namespace capybara
