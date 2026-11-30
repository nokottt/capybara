#include <Geode/Geode.hpp>
#include <Geode/modify/CCKeyboardDispatcher.hpp>
#include <Geode/modify/MenuLayer.hpp>
#include <Geode/modify/OptionsLayer.hpp>
#include <Geode/modify/PauseLayer.hpp>

#include <algorithm>

#include "core/Config.hpp"
#include "telemetry/Benchmark.hpp"
#include "telemetry/Profiler.hpp"
#include "ui/CapybaraPopup.hpp"

using namespace geode::prelude;
using namespace capybara;

namespace {
CCNode* createCapybaraCircleSprite(CircleBaseSize size, float extraScale = 1.0f) {
	CCSprite* icon = CCSprite::create("capybara_icon.png"_spr);
	if (!icon) icon = CCSprite::createWithSpriteFrameName("capybara_icon.png"_spr);
	if (!icon) icon = CCSprite::createWithSpriteFrameName("GJ_optionsBtn02_001.png");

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
	if (!root || !menuId || !btn) return false;
	if (auto* target = root->getChildByID(menuId)) {
		target->addChild(btn);
		target->updateLayout();
		return true;
	}
	return false;
}
} // namespace

class $modify(CapybaraMenuLayer, MenuLayer) {
	bool init() {
		if (!MenuLayer::init()) return false;
		if (Settings::hideMenuButtons.load(std::memory_order_relaxed)) return true;

		auto* btnSpr = createCapybaraCircleSprite(CircleBaseSize::MediumAlt);
		auto* btn = CCMenuItemSpriteExtra::create(btnSpr, this, menu_selector(CapybaraMenuLayer::onCapybaraBtn));
		btn->setID("capybara-menu-btn"_spr);

		if (tryAttachToNamedMenu(this, "bottom-menu", btn)) return true;
		if (tryAttachToNamedMenu(this, "right-side-menu", btn)) return true;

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
		if (Settings::hideMenuButtons.load(std::memory_order_relaxed)) return;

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
		if (Settings::hideMenuButtons.load(std::memory_order_relaxed)) return;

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
