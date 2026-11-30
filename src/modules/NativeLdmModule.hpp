#pragma once

#include "core/ModuleRegistry.hpp"

namespace capybara {

class NativeLdmModule : public IOptimizationModule {
public:
	static NativeLdmModule& get();

	char const* id() const override { return "native-ldm"; }
	char const* displayName() const override { return "Native Force LDM"; }
	bool isActive() const override;

private:
	NativeLdmModule() = default;
};

} // namespace capybara
