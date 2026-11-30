#include "core/ModuleRegistry.hpp"

#include <algorithm>

using namespace geode::prelude;

namespace capybara {

ModuleRegistry& ModuleRegistry::get() {
	static ModuleRegistry instance;
	return instance;
}

void ModuleRegistry::registerModule(IOptimizationModule* mod) {
	if (!mod) {
		return;
	}
	if (std::find(m_modules.begin(), m_modules.end(), mod) == m_modules.end()) {
		m_modules.push_back(mod);
	}
}

void ModuleRegistry::dispatchGLReady() {
	for (auto* m : m_modules) {
		m->onGLReady();
	}
}

void ModuleRegistry::dispatchFrameBegin() {
	for (auto* m : m_modules) {
		m->onFrameBegin();
	}
}

void ModuleRegistry::dispatchFrameEnd() {
	for (auto* m : m_modules) {
		m->onFrameEnd();
	}
}

void ModuleRegistry::dispatchLevelEnter(PlayLayer* pl) {
	for (auto* m : m_modules) {
		m->onLevelEnter(pl);
	}
}

void ModuleRegistry::dispatchLevelExit() {
	for (auto* m : m_modules) {
		m->onLevelExit();
	}
}

std::string ModuleRegistry::activeModulesSummary() const {
	std::string out;
	for (auto* m : m_modules) {
		if (m->isActive()) {
			if (!out.empty()) out += ", ";
			out += m->id();
		}
	}
	return out.empty() ? "none (STOCK)" : out;
}

} // namespace capybara
