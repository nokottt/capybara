#pragma once

#include <Geode/Geode.hpp>
#include <Geode/ui/Popup.hpp>
#include <array>

namespace capybara {

class CapybaraPopup : public geode::Popup {
public:
	static CapybaraPopup* create(int initialTab = 0);
	static void toggleOpen(int initialTab = 0);

protected:
	bool init(int initialTab);
	~CapybaraPopup() override;

private:
	void buildTabs();
	void buildPerformanceTab(cocos2d::CCNode* page);
	void buildGraphicsTab(cocos2d::CCNode* page);
	void buildBenchmarkTab(cocos2d::CCNode* page);
	void switchTab(int tabIdx);

	void addToggleRow(
		cocos2d::CCNode* parent,
		cocos2d::CCMenu* menu,
		float x,
		float y,
		char const* label,
		bool initialVal,
		cocos2d::SEL_MenuHandler toggleCb,
		int infoTag
	);

	void onTabBtn(cocos2d::CCObject* sender);
	void onToggleGpuRing(cocos2d::CCObject* sender);
	void onToggleDirtyRange(cocos2d::CCObject* sender);
	void onToggleGpuInstancing(cocos2d::CCObject* sender);
	void onToggleCpuMT(cocos2d::CCObject* sender);
	void onToggleBatchFastDraw(cocos2d::CCObject* sender);
	void onToggleHsvCache(cocos2d::CCObject* sender);
	void onToggleFastZSort(cocos2d::CCObject* sender);
	void onToggleParticleCull(cocos2d::CCObject* sender);
	void onToggleSimd(cocos2d::CCObject* sender);
	void onToggleBgDynamicFps(cocos2d::CCObject* sender);
	void onToggleHideButtons(cocos2d::CCObject* sender);
	void onToggleProfiler(cocos2d::CCObject* sender);
	void onToggleCompact(cocos2d::CCObject* sender);
	void onCycleShaderRes(cocos2d::CCObject* sender);
	void onCycleObsPacer(cocos2d::CCObject* sender);
	void onCycleParticleScale(cocos2d::CCObject* sender);
	void onCycleRcas(cocos2d::CCObject* sender);
	void onCycleAniso(cocos2d::CCObject* sender);
	void onAutoTune(cocos2d::CCObject* sender);
	void onResetDefaults(cocos2d::CCObject* sender);
	void onRunStressBench(cocos2d::CCObject* sender);
	void onRunLevelBench(cocos2d::CCObject* sender);
	void onCopyBenchReport(cocos2d::CCObject* sender);
	void onInfoButton(cocos2d::CCObject* sender);

	void refreshGraphicsLabels();

	int m_currentTab = 0;
	std::array<cocos2d::CCNode*, 3> m_pages{};
	std::array<ButtonSprite*, 3> m_tabSprites{};

	cocos2d::CCLabelBMFont* m_shaderResLabel = nullptr;
	cocos2d::CCLabelBMFont* m_obsPacerLabel = nullptr;
	cocos2d::CCLabelBMFont* m_particleScaleLabel = nullptr;
	cocos2d::CCLabelBMFont* m_rcasLabel = nullptr;
	cocos2d::CCLabelBMFont* m_anisoLabel = nullptr;
	cocos2d::CCLabelBMFont* m_benchPreviewLabel = nullptr;

	inline static CapybaraPopup* s_active = nullptr;
};

} // namespace capybara
