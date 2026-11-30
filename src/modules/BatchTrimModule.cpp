#include "modules/BatchTrimModule.hpp"
#include "core/Config.hpp"
#include "telemetry/Profiler.hpp"

#include <Geode/modify/CCSpriteBatchNode.hpp>

using namespace geode::prelude;

namespace capybara {

namespace {
inline bool isPlayLayerGlowBatch(PlayLayer* pl, CCSpriteBatchNode* b) {
	return b == pl->m_glowLayerT4 || b == pl->m_glowLayerT3 || b == pl->m_glowLayerT2 ||
	       b == pl->m_glowLayerT1 || b == pl->m_glowLayerB1 || b == pl->m_glowLayerB2 ||
	       b == pl->m_glowLayerB3 || b == pl->m_glowLayerB4 || b == pl->m_glowLayerB5;
}
} // namespace

BatchTrimModule& BatchTrimModule::get() {
	static BatchTrimModule instance;
	return instance;
}

bool BatchTrimModule::isActive() const {
	return Settings::useBatchFastPath() || Settings::useTurboNoGlow();
}

} // namespace capybara

class $modify(CapybaraBatchTrimNode, CCSpriteBatchNode) {
	void draw() {
		if (capybara::Settings::useBatchFastPath()) {
			if (!m_bVisible || !m_pobTextureAtlas || m_pobTextureAtlas->getTotalQuads() == 0) {
				capybara::Profiler::get().incCulledBatch();
				return;
			}
		}

		if (capybara::Settings::useTurboNoGlow()) {
			if (auto* pl = PlayLayer::get()) {
				if (capybara::isPlayLayerGlowBatch(pl, this)) {
					capybara::Profiler::get().incCulledBatch();
					return;
				}
			}
		}

		capybara::ScopedTimer t(&capybara::Profiler::addBatchDraw);
		CCSpriteBatchNode::draw();
	}
};
