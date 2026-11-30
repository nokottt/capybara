#include "modules/ShaderFixModule.hpp"
#include "core/Config.hpp"
#include "modules/FsrScalerModule.hpp"
#include "telemetry/Profiler.hpp"

#include <Geode/modify/ShaderLayer.hpp>
#include <algorithm>

using namespace geode::prelude;

namespace capybara {

ShaderFixModule& ShaderFixModule::get() {
	static ShaderFixModule instance;
	return instance;
}

bool ShaderFixModule::isActive() const {
	return Settings::effectiveShaderResScale() != 0;
}

} // namespace capybara

class $modify(CapybaraShaderFixLayer, ShaderLayer) {
	struct Fields {
		float appliedScale = 0.0f;
	};

	void setupShader(bool reset) {
		m_fields->appliedScale = 0.0f;
		const int scalePct = capybara::Settings::effectiveShaderResScale();
		if (scalePct > 0) {
			auto* director = CCDirector::sharedDirector();
			auto* glView = director ? director->getOpenGLView() : nullptr;
			if (director && glView) {
				const float saved = director->m_fContentScaleFactor;
				const float winH = director->getWinSize().height;
				const float frameH = glView->getFrameSize().height;
				if (winH > 1.0f && frameH > 1.0f) {
					const float nativeScale = frameH / winH;
					float targetScale = std::min(saved, nativeScale) * (static_cast<float>(scalePct) / 100.0f);
					targetScale = std::clamp(targetScale, 1.0f, saved);
					if (targetScale < saved - 0.05f) {
						director->m_fContentScaleFactor = targetScale;
						ShaderLayer::setupShader(reset);
						director->m_fContentScaleFactor = saved;
						m_fields->appliedScale = targetScale;
						return;
					}
				}
			}
		}
		ShaderLayer::setupShader(reset);
	}

	void visit() {
		capybara::ScopedTimer t(&capybara::Profiler::addShaders);
		capybara::FsrScalerModule::get().beginShaderLayerPass();

		const int scalePct = capybara::Settings::effectiveShaderResScale();
		if (scalePct < 0) {
			const bool savedUses = m_state.m_usesShaders;
			m_state.m_usesShaders = false;
			ShaderLayer::visit();
			m_state.m_usesShaders = savedUses;
			capybara::FsrScalerModule::get().endShaderLayerPass();
			return;
		}

		const float applied = m_fields->appliedScale;
		if (applied > 0.0f) {
			auto* director = CCDirector::sharedDirector();
			const float saved = director->m_fContentScaleFactor;
			director->m_fContentScaleFactor = applied;
			ShaderLayer::visit();
			director->m_fContentScaleFactor = saved;
			capybara::FsrScalerModule::get().endShaderLayerPass();
			return;
		}

		ShaderLayer::visit();
		capybara::FsrScalerModule::get().endShaderLayerPass();
	}
};
