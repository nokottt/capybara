#include "telemetry/Profiler.hpp"
#include "core/Config.hpp"
#include "core/HardwareInfo.hpp"
#include "telemetry/Benchmark.hpp"
#include "telemetry/DeviceMonitor.hpp"
#include "telemetry/LevelTelemetry.hpp"

#include <algorithm>
#include <fmt/format.h>

using namespace geode::prelude;

namespace capybara {

Profiler& Profiler::get() {
	static Profiler instance;
	return instance;
}

bool Profiler::beginGameUpdateRoot(Clock::time_point& outRootStart) {
	if (m_phaseDepth != 0) {
		return false;
	}
	auto now = Clock::now();
	outRootStart = now;
	m_phaseStack[0] = PhaseStackEntry{ UpdatePhase::UpdateOther, now };
	m_phaseDepth = 1;
	return true;
}

void Profiler::endGameUpdateRoot(Clock::time_point rootStart) {
	if (m_phaseDepth == 0) {
		return;
	}
	auto now = Clock::now();
	auto& top = m_phaseStack[m_phaseDepth - 1];
	m_cur.phaseMs[static_cast<size_t>(top.phase)] +=
		std::chrono::duration<double, std::milli>(now - top.resumeTime).count();
	m_phaseDepth = 0;
	m_cur.gameUpdateMs += std::chrono::duration<double, std::milli>(now - rootStart).count();
}

bool Profiler::pushUpdatePhase(UpdatePhase phase) {
	if (m_phaseDepth == 0 || m_phaseDepth >= MAX_PHASE_DEPTH) {
		return false;
	}
	auto now = Clock::now();
	auto& parent = m_phaseStack[m_phaseDepth - 1];
	const double dtMs = std::chrono::duration<double, std::milli>(now - parent.resumeTime).count();
	m_cur.phaseMs[static_cast<size_t>(parent.phase)] += dtMs;
	if (parent.phase == UpdatePhase::MoveActions) {
		if (m_curMoveStepVisible) m_cur.moveVisMs += dtMs; else m_cur.moveInterMs += dtMs;
	} else if (parent.phase == UpdatePhase::RotateActions) {
		if (m_curMoveStepVisible) m_cur.rotVisMs += dtMs; else m_cur.rotInterMs += dtMs;
	} else if (parent.phase == UpdatePhase::TransformActions) {
		if (m_curMoveStepVisible) m_cur.xformVisMs += dtMs; else m_cur.xformInterMs += dtMs;
	}
	m_phaseStack[m_phaseDepth] = PhaseStackEntry{ phase, now };
	m_phaseDepth++;
	return true;
}

void Profiler::popUpdatePhase() {
	if (m_phaseDepth <= 1) {
		return;
	}
	auto now = Clock::now();
	auto& top = m_phaseStack[m_phaseDepth - 1];
	const double dtMs = std::chrono::duration<double, std::milli>(now - top.resumeTime).count();
	m_cur.phaseMs[static_cast<size_t>(top.phase)] += dtMs;
	if (top.phase == UpdatePhase::MoveActions) {
		if (m_curMoveStepVisible) m_cur.moveVisMs += dtMs; else m_cur.moveInterMs += dtMs;
	} else if (top.phase == UpdatePhase::RotateActions) {
		if (m_curMoveStepVisible) m_cur.rotVisMs += dtMs; else m_cur.rotInterMs += dtMs;
	} else if (top.phase == UpdatePhase::TransformActions) {
		if (m_curMoveStepVisible) m_cur.xformVisMs += dtMs; else m_cur.xformInterMs += dtMs;
	}
	m_phaseDepth--;
	m_phaseStack[m_phaseDepth - 1].resumeTime = now;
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
	lerp(m_smooth.threadCpuMs, m_cur.threadCpuMs);
	lerp(m_smooth.gameUpdateMs, m_cur.gameUpdateMs);
	for (size_t i = 0; i < kUpdatePhaseCount; ++i) {
		lerp(m_smooth.phaseMs[i], m_cur.phaseMs[i]);
	}
	lerp(m_smooth.batchDrawMs, m_cur.batchDrawMs);
	lerp(m_smooth.particleUpdateMs, m_cur.particleUpdateMs);
	lerp(m_smooth.particleDrawMs, m_cur.particleDrawMs);
	lerp(m_smooth.shadersMs, m_cur.shadersMs);

	m_smooth.commandSubsteps = m_cur.commandSubsteps;
	m_smooth.drawCalls = m_cur.drawCalls;
	m_smooth.quadsDrawn = m_cur.quadsDrawn;
	m_smooth.culledBatches = m_cur.culledBatches;
	m_smooth.culledParticles = m_cur.culledParticles;
	m_smooth.gpuRingUploads = m_cur.gpuRingUploads;

	if (m_cur.frameMs > 0.0 && m_cur.frameMs < 1000.0) {
		BenchmarkManager::get().recordFrameSample(FrameSample{
			m_cur.frameMs,
			m_cur.gameUpdateMs,
			m_cur.totalMoveMs(),
			m_cur.areaMs(),
			m_cur.visibilityMs(),
			m_cur.batchDrawMs,
			m_cur.particleUpdateMs + m_cur.particleDrawMs,
			m_cur.shadersMs,
			m_cur.drawCalls,
			m_cur.quadsDrawn
		});

		if (LevelTelemetry::get().isActive()) {
			double netDrawScene = std::max(0.0, m_cur.drawSceneMs - m_cur.swapBuffersMs - m_cur.postProcessMs);
			TelemetryFrame tf{};
			tf.frameMs = m_cur.frameMs;
			tf.drawSceneMs = netDrawScene;
			tf.threadCpuMs = m_cur.threadCpuMs;
			tf.postProcessMs = m_cur.postProcessMs;
			tf.swapBuffersMs = m_cur.swapBuffersMs;
			tf.pacerMs = m_cur.pacerMs;
			tf.gameUpdateMs = m_cur.gameUpdateMs;
			tf.phaseMs = m_cur.phaseMs;
			tf.commandSubsteps = m_cur.commandSubsteps;
			tf.moveVisMs = m_cur.moveVisMs;
			tf.moveInterMs = m_cur.moveInterMs;
			tf.rotVisMs = m_cur.rotVisMs;
			tf.rotInterMs = m_cur.rotInterMs;
			tf.xformVisMs = m_cur.xformVisMs;
			tf.xformInterMs = m_cur.xformInterMs;
			tf.visMoveSteps = m_cur.visMoveSteps;
			tf.interMoveSteps = m_cur.interMoveSteps;
			tf.batchDrawMs = m_cur.batchDrawMs;
			tf.particleUpdateMs = m_cur.particleUpdateMs;
			tf.particleDrawMs = m_cur.particleDrawMs;
			tf.shadersMs = m_cur.shadersMs;
			tf.drawCalls = m_cur.drawCalls;
			tf.quadsDrawn = m_cur.quadsDrawn;
			tf.culledBatches = m_cur.culledBatches;
			tf.culledParticles = m_cur.culledParticles;
			tf.gpuRingUploads = m_cur.gpuRingUploads;
			LevelTelemetry::get().recordFrame(tf);
		}
	}

	m_cur = FrameMetrics{};
	m_phaseDepth = 0;
	m_curMoveStepVisible = true;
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

	m_overlayBg = CCLayerColor::create(ccc4(10, 14, 22, 190), 240.f, 180.f);
	m_overlayBg->setID("capybara-profiler-overlay"_spr);
	m_overlayBg->setZOrder(99999);
	m_overlayBg->setPosition({ 6.f, winSize.height - 186.f });
	m_overlayBg->setVisible(Settings::profilerOverlay.load(std::memory_order_relaxed));

	m_overlayLabel = CCLabelBMFont::create("Capybara v1.1.0", "chatFont.fnt");
	m_overlayLabel->setAnchorPoint({ 0.f, 1.f });
	m_overlayLabel->setPosition({ 6.f, 176.f });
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

	constexpr float graphW = 226.f;
	constexpr float graphH = 26.f;
	constexpr float maxMs = 33.33f;

	CCPoint bgVerts[4] = {
		{ 0.f, 0.f }, { graphW, 0.f }, { graphW, graphH }, { 0.f, graphH }
	};
	m_graphNode->drawPolygon(bgVerts, 4, ccc4f(0.03f, 0.05f, 0.09f, 0.85f), 0.5f, ccc4f(0.25f, 0.35f, 0.50f, 0.5f));
	m_graphNode->drawSegment({ 0.f, graphH * 0.5f }, { graphW, graphH * 0.5f }, 0.4f, ccc4f(0.95f, 0.85f, 0.25f, 0.4f));

	if (m_historyCount == 0) {
		return;
	}

	constexpr size_t kBars = 74;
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

	const char* tier = HardwareInfo::get().tierName();
	const bool compact = Settings::profilerCompact.load(std::memory_order_relaxed);
	const bool benching = BenchmarkManager::get().isLevelBenchActive();
	auto winSize = CCDirector::sharedDirector()->getWinSize();

	std::string header = benching
		? fmt::format("REC BENCH {:.1f}s | {}", BenchmarkManager::get().levelBenchRemainingSec(), tier)
		: (Settings::isStockBypass()
			? fmt::format("Capybara v1.1 [STOCK] | LOG")
			: fmt::format("Capybara v1.1 | {}", tier));

	if (compact) {
		m_overlayBg->setContentSize({ 220.f, 48.f });
		m_overlayBg->setPosition({ 6.f, winSize.height - 54.f });
		m_overlayLabel->setPosition({ 6.f, 44.f });
		if (m_graphNode) {
			m_graphNode->setVisible(false);
		}

		std::string text = fmt::format(
			"{}\n"
			"FPS: {:.0f} (1%: {:.0f}) | Draws: {}\n"
			"{}",
			header, fps, onePercentLow, m_smooth.drawCalls,
			DeviceMonitor::get().formatCompactHudLine()
		);
		m_overlayLabel->setString(text.c_str());
		return;
	}

	m_overlayBg->setContentSize({ 240.f, 180.f });
	m_overlayBg->setPosition({ 6.f, winSize.height - 186.f });
	m_overlayLabel->setPosition({ 6.f, 176.f });
	if (m_graphNode) {
		m_graphNode->setVisible(true);
		redrawFrametimeGraph();
	}

	auto ph = [&](UpdatePhase p) { return m_smooth.phaseMs[static_cast<size_t>(p)]; };
	double effSpw = ph(UpdatePhase::Effects) + ph(UpdatePhase::SpawnTriggers);
	double othUpd = ph(UpdatePhase::UpdateOther) + ph(UpdatePhase::CommandsOther) +
	                ph(UpdatePhase::PostUpdate) + ph(UpdatePhase::Camera);

	std::string text = fmt::format(
		"{}\n"
		"FPS: {:.0f} (1%: {:.0f}) | {:.2f}ms (CPU {:.2f})\n"
		"{}\n"
		"Draws: {} | Quads: {} | Sub: {}\n"
		"Upd: {:.2f}ms | Move: {:.2f}ms\n"
		"Vis: {:.2f}ms | Area: {:.2f}ms\n"
		"Eff/Spw: {:.2f} | Coll: {:.2f} | Oth: {:.2f}\n"
		"Batch: {:.2f}ms | Shdr: {:.2f}ms\n"
		"Part: {:.2f}/{:.2f}ms | FSR: {}%",
		header,
		fps, onePercentLow, avgMs, m_smooth.threadCpuMs,
		DeviceMonitor::get().formatCompactHudLine(),
		m_smooth.drawCalls, m_smooth.quadsDrawn, m_smooth.commandSubsteps,
		m_smooth.gameUpdateMs, m_smooth.totalMoveMs(),
		ph(UpdatePhase::Visibility), ph(UpdatePhase::AreaActions),
		effSpw, ph(UpdatePhase::Collisions), othUpd,
		m_smooth.batchDrawMs, m_smooth.shadersMs,
		m_smooth.particleUpdateMs, m_smooth.particleDrawMs, Settings::effectiveRenderScale()
	);

	m_overlayLabel->setString(text.c_str());
}

} // namespace capybara
