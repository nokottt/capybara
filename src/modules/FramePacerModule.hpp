#pragma once

#include "core/ModuleRegistry.hpp"
#include <chrono>
#include <cstdint>

namespace capybara {

class FramePacerModule : public IOptimizationModule {
public:
	static FramePacerModule& get();
	~FramePacerModule() override;

	char const* id() const override { return "frame-pacer"; }
	char const* displayName() const override { return "FPS Limiter / OBS Frame Pacer"; }
	bool isActive() const override;

	void init();
	void shutdown();
	void paceFrame();

	bool isBackgroundThrottled() const { return m_bgThrottled; }

private:
	FramePacerModule() = default;
	bool isGameWindowFocused();

	using Clock = std::chrono::steady_clock;
	Clock::time_point m_lastFrameEnd{};
	bool m_hasLastFrame = false;
	bool m_initialized = false;
	bool m_timerRaised = false;
	bool m_bgThrottled = false;

	uint32_t m_focusCheckCounter = 0;
	bool m_cachedFocused = true;
};

} // namespace capybara
