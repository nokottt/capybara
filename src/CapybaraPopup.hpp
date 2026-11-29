#pragma once

#include <Geode/Geode.hpp>
#include <Geode/ui/Popup.hpp>

namespace capybara {

class CapybaraPopup : public geode::Popup {
public:
	static CapybaraPopup* create();
	static void toggleOpen();

protected:
	bool init();
	~CapybaraPopup() override;

private:
	void addToggleRow(
		cocos2d::CCMenu* menu,
		float x,
		float y,
		char const* label,
		bool initialVal,
		cocos2d::SEL_MenuHandler toggleCb,
		int infoTag
	);

	void onToggleGpuRing(cocos2d::CCObject* sender);
	void onToggleBatchFast(cocos2d::CCObject* sender);
	void onToggleInvisibleCull(cocos2d::CCObject* sender);
	void onToggleParticleCull(cocos2d::CCObject* sender);
	void onToggleProfiler(cocos2d::CCObject* sender);
	void onToggleCompact(cocos2d::CCObject* sender);
	void onCycleParticleScale(cocos2d::CCObject* sender);
	void onResetDefaults(cocos2d::CCObject* sender);
	void onInfoButton(cocos2d::CCObject* sender);

	void refreshParticleScaleLabel();

	cocos2d::CCLabelBMFont* m_particleScaleLabel = nullptr;

	inline static CapybaraPopup* s_active = nullptr;
};

} // namespace capybara
