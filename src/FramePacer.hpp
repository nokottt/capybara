#pragma once

#include <chrono>
#include <cstdint>

namespace capybara {

class FramePacer {
public:
	static FramePacer& get();

	void init();
	void shutdown();

	// Called at the end of CCDirector::drawScene() to enforce smooth OBS frame pacing or background idle throttle
	void paceFrame();

	bool isBackgroundThrottled() const { return m_bgThrottled; }

private:
	FramePacer() = default;
	~FramePacer();

	bool isGameWindowFocused();

	bool m_initialized = false;
	bool m_timerRaised = false;
	bool m_bgThrottled = false;

	std::chrono::steady_clock::time_point m_lastFrameEnd{};
	bool m_hasLastFrame = false;
	uint32_t m_focusCheckCounter = 0;
	bool m_cachedFocused = true;
};

} // namespace capybara
