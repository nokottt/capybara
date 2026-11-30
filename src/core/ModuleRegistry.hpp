#pragma once

#include <Geode/Geode.hpp>
#include <string>
#include <vector>

namespace capybara {

// Clean interface implemented by every self-contained optimization module in src/modules/
class IOptimizationModule {
public:
	virtual ~IOptimizationModule() = default;

	virtual char const* id() const = 0;
	virtual char const* displayName() const = 0;
	virtual bool isActive() const = 0;

	// Optional lifecycle hooks (override only what the module needs)
	virtual void onGLReady() {}
	virtual void onFrameBegin() {}
	virtual void onFrameEnd() {}
	virtual void onLevelEnter(PlayLayer* pl) { (void)pl; }
	virtual void onLevelExit() {}
};

class ModuleRegistry {
public:
	static ModuleRegistry& get();

	void registerModule(IOptimizationModule* mod);

	void dispatchGLReady();
	void dispatchFrameBegin();
	void dispatchFrameEnd();
	void dispatchLevelEnter(PlayLayer* pl);
	void dispatchLevelExit();

	std::string activeModulesSummary() const;
	std::vector<IOptimizationModule*> const& modules() const { return m_modules; }

private:
	ModuleRegistry() = default;
	std::vector<IOptimizationModule*> m_modules;
};

} // namespace capybara
