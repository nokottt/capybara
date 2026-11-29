#include "CapybaraPopup.hpp"
#include "Config.hpp"
#include "GLAccelerator.hpp"
#include "Profiler.hpp"

#include <fmt/format.h>

using namespace geode::prelude;

namespace capybara {

CapybaraPopup* CapybaraPopup::create() {
	auto* ret = new CapybaraPopup();
	if (ret && ret->init()) {
		ret->autorelease();
		return ret;
	}
	CC_SAFE_DELETE(ret);
	return nullptr;
}

void CapybaraPopup::toggleOpen() {
	if (s_active) {
		s_active->onClose(nullptr);
		return;
	}
	if (auto* popup = CapybaraPopup::create()) {
		popup->show();
	}
}

CapybaraPopup::~CapybaraPopup() {
	if (s_active == this) {
		s_active = nullptr;
	}
}

bool CapybaraPopup::init() {
	if (!Popup::init(440.f, 290.f, "GJ_square02.png")) {
		return false;
	}

	s_active = this;
	GLAccelerator::get().ensureInitialized();

	this->setTitle("Capybara");

	auto* subtitle = CCLabelBMFont::create("Universal Zero-LDM Performance & Graphics Optimizer  [F9]", "chatFont.fnt");
	subtitle->setPosition({ m_size.width * 0.5f, m_size.height - 46.f });
	subtitle->setScale(0.55f);
	subtitle->setColor({ 175, 225, 255 });
	m_mainLayer->addChild(subtitle);

	// Left & Right section panels
	auto* leftPanel = CCScale9Sprite::create("square02_small.png");
	leftPanel->setContentSize({ 202.f, 168.f });
	leftPanel->setPosition({ 113.f, 146.f });
	leftPanel->setOpacity(95);
	m_mainLayer->addChild(leftPanel);

	auto* rightPanel = CCScale9Sprite::create("square02_small.png");
	rightPanel->setContentSize({ 202.f, 168.f });
	rightPanel->setPosition({ 327.f, 146.f });
	rightPanel->setOpacity(95);
	m_mainLayer->addChild(rightPanel);

	auto* leftHeader = CCLabelBMFont::create("ENGINE & GPU", "goldFont.fnt");
	leftHeader->setPosition({ 113.f, 218.f });
	leftHeader->setScale(0.52f);
	m_mainLayer->addChild(leftHeader);

	auto* rightHeader = CCLabelBMFont::create("GRAPHICS & HUD", "goldFont.fnt");
	rightHeader->setPosition({ 327.f, 218.f });
	rightHeader->setScale(0.52f);
	m_mainLayer->addChild(rightHeader);

	auto* menu = CCMenu::create();
	menu->setPosition({ 0.f, 0.f });
	m_mainLayer->addChild(menu);

	// Left Column: Engine & GPU
	addToggleRow(menu, 26.f, 190.f, "GPU Ring Buffer", Settings::gpuRingBuffer.load(), menu_selector(CapybaraPopup::onToggleGpuRing), 1);
	addToggleRow(menu, 26.f, 156.f, "Empty Batch Skip", Settings::batchFastPath.load(), menu_selector(CapybaraPopup::onToggleBatchFast), 2);
	addToggleRow(menu, 26.f, 122.f, "Zero-Alpha Cull", Settings::invisibleCull.load(), menu_selector(CapybaraPopup::onToggleInvisibleCull), 3);
	addToggleRow(menu, 26.f, 88.f,  "Smart Particle Cull", Settings::particleCull.load(), menu_selector(CapybaraPopup::onToggleParticleCull), 4);

	// Right Column: Graphics & HUD
	addToggleRow(menu, 240.f, 190.f, "Live Profiler [F8]", Settings::profilerOverlay.load(), menu_selector(CapybaraPopup::onToggleProfiler), 5);
	addToggleRow(menu, 240.f, 156.f, "Compact HUD Mode", Settings::profilerCompact.load(), menu_selector(CapybaraPopup::onToggleCompact), 6);

	// Particle Density Selector Row
	auto* pTitle = CCLabelBMFont::create("Particle Density:", "bigFont.fnt");
	pTitle->setAnchorPoint({ 0.f, 0.5f });
	pTitle->setPosition({ 238.f, 122.f });
	pTitle->setScale(0.36f);
	m_mainLayer->addChild(pTitle);

	auto* scaleBg = ButtonSprite::create("100%", 48, true, "goldFont.fnt", "GJ_button_04.png", 24.f, 0.55f);
	auto* scaleBtn = CCMenuItemSpriteExtra::create(scaleBg, this, menu_selector(CapybaraPopup::onCycleParticleScale));
	scaleBtn->setPosition({ 382.f, 122.f });
	menu->addChild(scaleBtn);

	m_particleScaleLabel = CCLabelBMFont::create("", "chatFont.fnt");
	m_particleScaleLabel->setPosition({ 327.f, 101.f });
	m_particleScaleLabel->setScale(0.45f);
	m_particleScaleLabel->setColor({ 190, 210, 230 });
	m_mainLayer->addChild(m_particleScaleLabel);
	refreshParticleScaleLabel();

	// Reset button
	auto* resetSpr = ButtonSprite::create("Reset Defaults", 110, true, "goldFont.fnt", "GJ_button_06.png", 24.f, 0.5f);
	auto* resetBtn = CCMenuItemSpriteExtra::create(resetSpr, this, menu_selector(CapybaraPopup::onResetDefaults));
	resetBtn->setPosition({ 327.f, 78.f });
	menu->addChild(resetBtn);

	// Bottom Hardware Status Bar
	auto* statusPanel = CCScale9Sprite::create("square02_small.png");
	statusPanel->setContentSize({ 416.f, 34.f });
	statusPanel->setPosition({ m_size.width * 0.5f, 34.f });
	statusPanel->setOpacity(125);
	m_mainLayer->addChild(statusPanel);

	auto& gl = GLAccelerator::get();
	std::string gpu = gl.gpuRenderer();
	if (gpu.size() > 36) {
		gpu = gpu.substr(0, 36) + "...";
	}
	std::string statusText = fmt::format(
		"GPU: {}  |  Backend: {}  |  v0.1.0",
		gpu, gl.backendName()
	);
	auto* statusLbl = CCLabelBMFont::create(statusText.c_str(), "chatFont.fnt");
	statusLbl->setPosition({ m_size.width * 0.5f, 34.f });
	statusLbl->setScale(0.52f);
	statusLbl->setColor({ 155, 255, 195 });
	m_mainLayer->addChild(statusLbl);

	return true;
}

void CapybaraPopup::addToggleRow(
	CCMenu* menu,
	float x,
	float y,
	char const* label,
	bool initialVal,
	SEL_MenuHandler toggleCb,
	int infoTag
) {
	auto* toggler = CCMenuItemToggler::createWithStandardSprites(this, toggleCb, 0.65f);
	toggler->setPosition({ x + 8.f, y });
	toggler->toggle(initialVal);
	menu->addChild(toggler);

	auto* lbl = CCLabelBMFont::create(label, "bigFont.fnt");
	lbl->setAnchorPoint({ 0.f, 0.5f });
	lbl->setPosition({ x + 26.f, y });
	lbl->setScale(0.36f);
	m_mainLayer->addChild(lbl);

	auto* infoSpr = CCSprite::createWithSpriteFrameName("GJ_infoIcon_001.png");
	infoSpr->setScale(0.52f);
	auto* infoBtn = CCMenuItemSpriteExtra::create(infoSpr, this, menu_selector(CapybaraPopup::onInfoButton));
	infoBtn->setPosition({ x + 174.f, y });
	infoBtn->setTag(infoTag);
	menu->addChild(infoBtn);
}

void CapybaraPopup::refreshParticleScaleLabel() {
	if (!m_particleScaleLabel) {
		return;
	}
	int pct = Settings::particleScale.load(std::memory_order_relaxed);
	std::string s = fmt::format("Current: {}% ({})", pct, pct == 100 ? "Vanilla" : "Scaled");
	m_particleScaleLabel->setString(s.c_str());
}

void CapybaraPopup::onToggleGpuRing(CCObject* sender) {
	auto* t = static_cast<CCMenuItemToggler*>(sender);
	Settings::setBool("gpu-ring-buffer", Settings::gpuRingBuffer, !t->isToggled());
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
	Settings::setParticleScale(next);
	refreshParticleScaleLabel();
}

void CapybaraPopup::onResetDefaults(CCObject*) {
	Settings::resetDefaults();
	this->onClose(nullptr);
	if (auto* popup = CapybaraPopup::create()) {
		popup->show();
	}
}

void CapybaraPopup::onInfoButton(CCObject* sender) {
	int tag = sender ? sender->getTag() : 0;
	const char* title = "Capybara";
	const char* desc = "";
	switch (tag) {
		case 1:
			title = "GPU Ring Buffer";
			desc = "Streams dirty <cy>CCTextureAtlas</c> quads via a triple-buffered <cg>OpenGL 4.4 Persistent Mapped</c> VRAM buffer with fences. Eliminates NVIDIA/AMD <cr>glBufferSubData</c> driver stalls. Automatically falls back to Buffer Orphaning on older GPUs.";
			break;
		case 2:
			title = "Empty Batch Fast-Path";
			desc = "Skips empty or hidden <cy>CCSpriteBatchNode</c> draw calls before Cocos2d-x touches OpenGL blend/shader/texture state.";
			break;
		case 3:
			title = "Zero-Alpha & Hidden Cull";
			desc = "Skips redundant matrix math and prevents atlas re-uploads for batched sprites that are already hidden or have <cy>0 opacity</c>. <cg>Zero visual change (not LDM!)</c>.";
			break;
		case 4:
			title = "Smart Particle Cull";
			desc = "Skips CPU updates and GPU draws on sleeping, hidden, or zero-opacity particle emitters.";
			break;
		case 5:
			title = "Live Performance Profiler";
			desc = "Shows live <cg>FPS</c>, <cy>1% Low</c>, <cb>Draw Calls</c>, and exact millisecond breakdown of GD frame phases in PlayLayer. Press <cg>F8</c> anytime to toggle.";
			break;
		case 6:
			title = "Compact HUD Mode";
			desc = "Switches the <cg>F8</c> profiler overlay to a clean 2-line minimal display (ideal while recording showcases).";
			break;
		default:
			desc = "Capybara Performance Optimizer for Geometry Dash.";
			break;
	}
	FLAlertLayer::create(title, desc, "OK")->show();
}

} // namespace capybara
