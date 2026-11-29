#include "Profiler.hpp"
#include "Benchmark.hpp"
#include "Config.hpp"
#include "GLAccelerator.hpp"
#include "SimdMath.hpp"

#include <algorithm>
#include <fmt/format.h>

using namespace geode::prelude;

namespace capybara {

Profiler& Profiler::get() {
	static Profiler instance;
	return instance;
}

void Profiler::beginFrame() {
	auto now = Clock::now();
	if (m_hasFrameStart) {
		double dtMs = std::chrono::duration<double, std::milli>(now - m_frameStart).count();
		if (dtMs > 0.0 && dtMs < 1000.0) {
			m_frameHistory[m_historyPos] = dtMs;
			m_historyPos = (m_historyPos + 1) % HISTORY_SIZE;
			if (m_historyCount < HISTORY_SIZE) {
				m_historyCount++;
			}
			m_cur.frameMs = dtMs;
		}
	}
	m_frameStart = now;
	m_hasFrameStart = true;

	constexpr double alpha = 0.12;
	auto lerp = [&](double& dst, double src) {
		dst = dst + alpha * (src - dst);
	};

	lerp(m_smooth.frameMs, m_cur.frameMs);
	lerp(m_smooth.gameUpdateMs, m_cur.gameUpdateMs);
	lerp(m_smooth.moveActionsMs, m_cur.moveActionsMs);
	lerp(m_smooth.areaActionsMs, m_cur.areaActionsMs);
	lerp(m_smooth.visibilityMs, m_cur.visibilityMs);
	lerp(m_smooth.batchDrawMs, m_cur.batchDrawMs);
	lerp(m_smooth.particleUpdateMs, m_cur.particleUpdateMs);
	lerp(m_smooth.particleDrawMs, m_cur.particleDrawMs);

	m_smooth.drawCalls = m_cur.drawCalls;
	m_smooth.quadsDrawn = m_cur.quadsDrawn;
	m_smooth.culledBatches = m_cur.culledBatches;
	m_smooth.culledSprites = m_cur.culledSprites;
	m_smooth.culledParticles = m_cur.culledParticles;
	m_smooth.gpuRingUploads = m_cur.gpuRingUploads;
	m_smooth.gpuOrphanUploads = m_cur.gpuOrphanUploads;
	m_smooth.skippedVirt = m_cur.skippedVirt;
	m_smooth.skippedMvp = m_cur.skippedMvp;

	if (m_cur.frameMs > 0.0 && m_cur.frameMs < 1000.0) {
		BenchmarkManager::get().recordFrameSample(FrameSample{
			m_cur.frameMs,
			m_cur.gameUpdateMs,
			m_cur.moveActionsMs,
			m_cur.areaActionsMs,
			m_cur.visibilityMs,
			m_cur.batchDrawMs,
			m_cur.particleUpdateMs + m_cur.particleDrawMs,
			m_cur.drawCalls,
			m_cur.quadsDrawn
		});
	}

	m_cur = FrameMetrics{};
}

void Profiler::endFrame() {
	if (!m_overlayBg || !m_overlayLabel) {
		return;
	}
	bool visible = Settings::profilerOverlay.load(std::memory_order_relaxed);
	m_overlayBg->setVisible(visible);
	if (!visible) {
		return;
	}

	auto now = Clock::now();
	double elapsedMs = std::chrono::duration<double, std::milli>(now - m_lastHudUpdate).count();
	if (elapsedMs >= 180.0) {
		m_lastHudUpdate = now;
		updateOverlayText();
	}
}

void Profiler::attachOverlay(CCNode* parent) {
	detachOverlay();
	if (!parent) {
		return;
	}

	auto winSize = CCDirector::sharedDirector()->getWinSize();

	m_overlayBg = CCLayerColor::create(ccc4(10, 14, 22, 175), 205.f, 118.f);
	m_overlayBg->setID("capybara-profiler-overlay"_spr);
	m_overlayBg->setZOrder(99999);
	m_overlayBg->setPosition({ 6.f, winSize.height - 124.f });
	m_overlayBg->setVisible(Settings::profilerOverlay.load(std::memory_order_relaxed));

	m_overlayLabel = CCLabelBMFont::create("Capybara v0.1 [F8/F9]", "chatFont.fnt");
	m_overlayLabel->setAnchorPoint({ 0.f, 1.f });
	m_overlayLabel->setPosition({ 6.f, 114.f });
	m_overlayLabel->setScale(0.46f);
	m_overlayBg->addChild(m_overlayLabel);

	parent->addChild(m_overlayBg);
	m_lastHudUpdate = Clock::now();
	updateOverlayText();
}

void Profiler::detachOverlay() {
	m_overlayBg = nullptr;
	m_overlayLabel = nullptr;
}

void Profiler::toggleOverlay() {
	bool next = !Settings::profilerOverlay.load(std::memory_order_relaxed);
	Settings::setBool("profiler-overlay", Settings::profilerOverlay, next);
	if (m_overlayBg) {
		m_overlayBg->setVisible(next);
		if (next) {
			updateOverlayText();
		}
	}
}

void Profiler::updateOverlayText() {
	if (!m_overlayLabel || !m_overlayBg) {
		return;
	}

	double avgMs = m_smooth.frameMs > 0.001 ? m_smooth.frameMs : 16.66;
	double fps = 1000.0 / avgMs;

	double onePercentLow = fps;
	if (m_historyCount >= 10) {
		std::array<double, HISTORY_SIZE> sorted = m_frameHistory;
		std::sort(sorted.begin(), sorted.begin() + m_historyCount, std::greater<double>());
		size_t topCount = std::max<size_t>(1, m_historyCount / 50);
		double sumSlow = 0.0;
		for (size_t i = 0; i < topCount; ++i) {
			sumSlow += sorted[i];
		}
		double slowMs = sumSlow / static_cast<double>(topCount);
		if (slowMs > 0.001) {
			onePercentLow = 1000.0 / slowMs;
		}
	}

	const char* backend = GLAccelerator::get().backendName();
	const bool compact = Settings::profilerCompact.load(std::memory_order_relaxed);
	const bool benching = BenchmarkManager::get().isLevelBenchActive();
	auto winSize = CCDirector::sharedDirector()->getWinSize();

	std::string header = benching
		? fmt::format("REC BENCH {:.1f}s [F10] | {}", BenchmarkManager::get().levelBenchRemainingSec(), backend)
		: fmt::format("Capybara v0.3 [F8/F9/F10] | {}", backend);

	if (compact) {
		m_overlayBg->setContentSize({ 200.f, 38.f });
		m_overlayBg->setPosition({ 6.f, winSize.height - 44.f });
		m_overlayLabel->setPosition({ 6.f, 34.f });

		std::string text = fmt::format(
			"{}\n"
			"FPS: {:.0f} (1%: {:.0f}) | Draws: {}",
			header, fps, onePercentLow, m_smooth.drawCalls
		);
		m_overlayLabel->setString(text.c_str());
		return;
	}

	m_overlayBg->setContentSize({ 220.f, 130.f });
	m_overlayBg->setPosition({ 6.f, winSize.height - 136.f });
	m_overlayLabel->setPosition({ 6.f, 126.f });

	std::string text = fmt::format(
		"{}\n"
		"FPS: {:.0f} (1% low: {:.0f}) | {:.2f}ms\n"
		"Draws: {} | Quads: {}\n"
		"Update: {:.2f}ms | Move: {:.2f}ms\n"
		"Area: {:.2f}ms | Vis: {:.2f}ms\n"
		"Batch: {:.2f}ms | Part: {:.2f}/{:.2f}ms\n"
		"Cull B/S/P: {}/{}/{} | Ring: {}\n"
		"SkipVirt: {} | SkipMVP: {}",
		header,
		fps, onePercentLow, avgMs,
		m_smooth.drawCalls, m_smooth.quadsDrawn,
		m_smooth.gameUpdateMs, m_smooth.moveActionsMs,
		m_smooth.areaActionsMs, m_smooth.visibilityMs,
		m_smooth.batchDrawMs, m_smooth.particleUpdateMs, m_smooth.particleDrawMs,
		m_smooth.culledBatches, m_smooth.culledSprites, m_smooth.culledParticles,
		m_smooth.gpuRingUploads,
		m_smooth.skippedVirt, m_smooth.skippedMvp
	);

	m_overlayLabel->setString(text.c_str());
}

} // namespace capybara
