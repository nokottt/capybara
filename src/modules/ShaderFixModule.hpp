#pragma once

#include "core/ModuleRegistry.hpp"

namespace capybara {

class ShaderFixModule : public IOptimizationModule {
public:
	static ShaderFixModule& get();

	char const* id() const override { return "shader-fix"; }
	char const* displayName() const override { return "GD 2.2 ShaderLayer Resolution Fix"; }
	bool isActive() const override;

private:
	ShaderFixModule() = default;
};

} // namespace capybara
