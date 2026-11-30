#include "modules/ParticleModule.hpp"
#include "core/Config.hpp"
#include "modules/DesktopGLRingModule.hpp"
#include "telemetry/Profiler.hpp"

#include <Geode/modify/CCParticleSystem.hpp>
#include <Geode/modify/CCParticleSystemQuad.hpp>

using namespace geode::prelude;

namespace capybara {

ParticleModule& ParticleModule::get() {
	static ParticleModule instance;
	return instance;
}

bool ParticleModule::isActive() const {
	return Settings::useParticleCull() || Settings::effectiveParticleScale() < 100;
}

} // namespace capybara

class $modify(CapybaraParticleSystem, CCParticleSystem) {
	bool initWithTotalParticles(unsigned int numberOfParticles, bool noRotation) {
		int scale = capybara::Settings::effectiveParticleScale();
		if (scale < 100 && numberOfParticles > 8) {
			unsigned int scaled = static_cast<unsigned int>((numberOfParticles * static_cast<unsigned int>(scale)) / 100u);
			if (scaled < 4u) scaled = 4u;
			numberOfParticles = scaled;
		}
		return CCParticleSystem::initWithTotalParticles(numberOfParticles, noRotation);
	}

	void update(float dt) {
		if (capybara::Settings::effectiveParticleScale() == 0) {
			capybara::Profiler::get().incCulledParticle();
			return;
		}
		if (capybara::Settings::useParticleCull()) {
			if ((!m_bIsActive || !m_bVisible) && m_uParticleCount == 0) {
				capybara::Profiler::get().incCulledParticle();
				return;
			}
		}

		capybara::ScopedTimer t(&capybara::Profiler::addParticleUpdate);
		CCParticleSystem::update(dt);
	}
};

class $modify(CapybaraParticleQuad, CCParticleSystemQuad) {
	struct Fields {
		bool skippedPostStep = false;
	};

	void postStep() {
		if (capybara::Settings::effectiveParticleScale() == 0) {
			return;
		}
#ifdef GEODE_IS_WINDOWS
		if (m_pBatchNode == nullptr && m_uParticleIdx <= 16383u && capybara::DesktopGLRingModule::get().isPersistentActive()) {
			m_fields->skippedPostStep = true;
			return;
		}
#endif
		m_fields->skippedPostStep = false;
		CCParticleSystemQuad::postStep();
	}

	void draw() {
		if (capybara::Settings::effectiveParticleScale() == 0) {
			capybara::Profiler::get().incCulledParticle();
			return;
		}
		if (capybara::Settings::useParticleCull()) {
			if (!m_bVisible || m_uParticleCount == 0 || m_uOpacity == 0) {
				capybara::Profiler::get().incCulledParticle();
				return;
			}
		}

		capybara::ScopedTimer t(&capybara::Profiler::addParticleDraw);

#ifdef GEODE_IS_WINDOWS
		if (capybara::DesktopGLRingModule::get().tryDrawParticleQuads(this)) {
			return;
		}
		if (m_fields->skippedPostStep) {
			m_fields->skippedPostStep = false;
			CCParticleSystemQuad::postStep();
		}
#endif
		CCParticleSystemQuad::draw();
	}
};
