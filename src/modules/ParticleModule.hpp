#pragma once

#include "core/ModuleRegistry.hpp"

namespace capybara {

class ParticleModule : public IOptimizationModule {
public:
	static ParticleModule& get();

	char const* id() const override { return "particles"; }
	char const* displayName() const override { return "Particle Density Scale & Smart Culling"; }
	bool isActive() const override;

private:
	ParticleModule() = default;
};

} // namespace capybara
