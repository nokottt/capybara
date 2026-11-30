#pragma once

#include "core/ModuleRegistry.hpp"

namespace capybara {

class BatchTrimModule : public IOptimizationModule {
public:
	static BatchTrimModule& get();

	char const* id() const override { return "batch-trim"; }
	char const* displayName() const override { return "Empty Batch Fast-Path & Optional NoGlow"; }
	bool isActive() const override;

private:
	BatchTrimModule() = default;
};

} // namespace capybara
