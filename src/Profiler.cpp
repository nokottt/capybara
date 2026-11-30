#include "Profiler.hpp"
#include "Benchmark.hpp"
#include "Config.hpp"
#include "GLAccelerator.hpp"
#include "HardwareRouter.hpp"
#include "LevelTelemetry.hpp"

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
	lerp(m_smooth.shadersMs, m_cur.shadersMs);

	m_smooth.drawCalls = m_cur.drawCalls;
	m_smooth.quadsDrawn = m_cur.quadsDrawn;
	m_smooth.culledBatches = m_cur.culledBatches;
	m_smooth.culledParticles = m_cur.culledParticles;
	m_smooth.gpuRingUploads = m_cur.gpuRingUploads;
	m_smooth.gpuOrphanUploads = m_cur.gpuOrphanUploads;
	m_smooth.dirtyRangeUploads = m_cur.dirtyRangeUploads;
	m_smooth.gpuInstanced = m_cur.gpuInstanced;
	m_smooth.skippedVirt = m_cur.skippedVirt;
	m_smooth.fastTransforms = m_cur.fastTransforms;
	m_smooth.hsvHits = m_cur.hsvHits;
	m_smooth.mtJobs = m_cur.mtJobs;

	if (m_cur.frameMs > 0.0 && m_cur.frameMs < 1000.0) {
		BenchmarkManager::get().recordFrameSample(FrameSample{
			m_cur.frameMs,
			m_cur.gameUpdateMs,
			m_cur.moveActionsMs,
			m_cur.areaActionsMs,
			m_cur.visibilityMs,
			m_cur.batchDrawMs,
			m_cur.particleUpdateMs + m_cur.particleDrawMs,
			m_cur.shadersMs,
			m_cur.drawCalls,
			m_cur.quadsDrawn
		});

		if (LevelTelemetry::get().isActive()) {
			double netDrawScene = std::max(0.0, m_cur.drawSceneMs - m_cur.swapBuffersMs - m_cur.postProcessMs);
			LevelTelemetry::get().recordFrame(TelemetryFrame{
				m_cur.frameMs,
				netDrawScene,
				m_cur.postProcessMs,
				m_cur.swapBuffersMs,
				m_cur.pacerMs,
				m_cur.gameUpdateMs,
				m_cur.moveActionsMs,
				m_cur.areaActionsMs,
				m_cur.visibilityMs,
				m_cur.batchDrawMs,
				m_cur.particleUpdateMs,
				m_cur.particleDrawMs,
				m_cur.shadersMs,
				m_cur.drawCalls,
				m_cur.quadsDrawn,
				m_cur.culledBatches,
				m_cur.culledParticles,
				m_cur.fastTransforms,
				m_cur.fallbackTransforms,
				m_cur.skippedVirt,
				m_cur.dirtyRangeUploads,
				m_cur.gpuRingUploads,
				m_cur.gpuInstanced,
				m_cur.hsvHits,
				m_cur.hsvMisses
			});
		}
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
	if (elapsedMs >= 160.0) {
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

	m_overlayBg = CCLayerColor::create(ccc4(10, 14, 22, 185), 228.f, 168.f);
	m_overlayBg->setID("capybara-profiler-overlay"_spr);
	m_overlayBg->setZOrder(99999);
	m_overlayBg->setPosition({ 6.f, winSize.height - 174.f });
	m_overlayBg->setVisible(Settings::profilerOverlay.load(std::memory_order_relaxed));

	m_overlayLabel = CCLabelBMFont::create("Capybara v0.5 [F8/F9/F10]", "chatFont.fnt");
	m_overlayLabel->setAnchorPoint({ 0.f, 1.f });
	m_overlayLabel->setPosition({ 6.f, 164.f });
	m_overlayLabel->setScale(0.45f);
	m_overlayBg->addChild(m_overlayLabel);

	m_graphNode = CCDrawNode::create();
	m_graphNode->setPosition({ 6.f, 5.f });
	m_overlayBg->addChild(m_graphNode, 2);

	parent->addChild(m_overlayBg);
	m_lastHudUpdate = Clock::now();
	updateOverlayText();
}

void Profiler::detachOverlay() {
	m_overlayBg = nullptr;
	m_overlayLabel = nullptr;
	m_graphNode = nullptr;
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

void Profiler::redrawFrametimeGraph() {
	if (!m_graphNode) {
		return;
	}
	m_graphNode->clear();

	constexpr float graphW = 216.f;
	constexpr float graphH = 26.f;
	constexpr float maxMs = 33.33f; // 30 FPS ceiling on graph

	// Subtle graph background + 16.67ms (60 FPS) reference line
	CCPoint bgVerts[4] = {
		{ 0.f, 0.f }, { graphW, 0.f }, { graphW, graphH }, { 0.f, graphH }
	};
	m_graphNode->drawPolygon(bgVerts, 4, ccc4f(0.03f, 0.05f, 0.09f, 0.85f), 0.5f, ccc4f(0.25f, 0.35f, 0.50f, 0.5f));
	m_graphNode->drawSegment({ 0.f, graphH * 0.5f }, { graphW, graphH * 0.5f }, 0.4f, ccc4f(0.95f, 0.85f, 0.25f, 0.4f));

	if (m_historyCount == 0) {
		return;
	}

	constexpr size_t kBars = 72;
	const size_t count = std::min(m_historyCount, kBars);
	const float barStep = graphW / static_cast<float>(kBars);

	for (size_t i = 0; i < count; ++i) {
		size_t idx = (m_historyPos + HISTORY_SIZE - count + i) % HISTORY_SIZE;
		double ms = m_frameHistory[idx];
		float norm = static_cast<float>(std::clamp(ms / maxMs, 0.04, 1.0));
		float h = norm * (graphH - 2.f);
		float x = static_cast<float>(kBars - count + i) * barStep + 1.f;

		ccColor4F col = (ms <= 9.0)
			? ccc4f(0.22f, 0.92f, 0.48f, 0.95f)
			: (ms <= 17.2 ? ccc4f(0.98f, 0.82f, 0.22f, 0.95f) : ccc4f(0.98f, 0.28f, 0.28f, 0.95f));

		m_graphNode->drawSegment({ x, 1.f }, { x, 1.f + h }, 1.0f, col);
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

	const char* tier = HardwareRouter::get().tierName();
	const bool compact = Settings::profilerCompact.load(std::memory_order_relaxed);
	const bool benching = BenchmarkManager::get().isLevelBenchActive();
	auto winSize = CCDirector::sharedDirector()->getWinSize();

	std::string header = benching
		? fmt::format("REC BENCH {:.1f}s | {}", BenchmarkManager::get().levelBenchRemainingSec(), tier)
		: (Settings::isStockBypass()
			? fmt::format("Capybara v0.9.1 [STOCK] | LOG")
			: fmt::format("Capybara v0.9.1 | {}", tier));

	if (compact) {
		m_overlayBg->setContentSize({ 206.f, 38.f });
		m_overlayBg->setPosition({ 6.f, winSize.height - 44.f });
		m_overlayLabel->setPosition({ 6.f, 34.f });
		if (m_graphNode) {
			m_graphNode->setVisible(false);
		}

		std::string text = fmt::format(
			"{}\n"
			"FPS: {:.0f} (1%: {:.0f}) | Draws: {}",
			header, fps, onePercentLow, m_smooth.drawCalls
		);
		m_overlayLabel->setString(text.c_str());
		return;
	}

	m_overlayBg->setContentSize({ 234.f, 178.f });
	m_overlayBg->setPosition({ 6.f, winSize.height - 184.f });
	m_overlayLabel->setPosition({ 6.f, 174.f });
	if (m_graphNode) {
		m_graphNode->setVisible(true);
		redrawFrametimeGraph();
	}

	std::string text = fmt::format(
		"{}\n"
		"FPS: {:.0f} (1% low: {:.0f}) | {:.2f}ms\n"
		"Draws: {} | Quads: {}\n"
		"Update: {:.2f}ms | Move: {:.2f}ms\n"
		"Area: {:.2f}ms | Vis: {:.2f}ms\n"
		"Batch: {:.2f}ms | Shaders: {:.2f}ms\n"
		"Part: {:.2f}/{:.2f}ms | GpuInst: {}\n"
		"Ring/DR: {}/{} | FastX: {} | MT: {}\n"
		"SkipVirt: {} | HSVHit: {}",
		header,
		fps, onePercentLow, avgMs,
		m_smooth.drawCalls, m_smooth.quadsDrawn,
		m_smooth.gameUpdateMs, m_smooth.moveActionsMs,
		m_smooth.areaActionsMs, m_smooth.visibilityMs,
		m_smooth.batchDrawMs, m_smooth.shadersMs,
		m_smooth.particleUpdateMs, m_smooth.particleDrawMs, m_smooth.gpuInstanced,
		m_smooth.gpuRingUploads, m_smooth.dirtyRangeUploads, m_smooth.fastTransforms, m_smooth.mtJobs,
		m_smooth.skippedVirt, m_smooth.hsvHits
	);

	m_overlayLabel->setString(text.c_str());
}

} // namespace capybara
