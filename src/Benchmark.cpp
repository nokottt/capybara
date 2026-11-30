#include "Benchmark.hpp"
#include "Config.hpp"
#include "GLAccelerator.hpp"
#include "HardwareRouter.hpp"
#include "SimdMath.hpp"
#include "WorkerPool.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <fmt/format.h>

using namespace geode::prelude;

namespace capybara {

namespace {

// Self-contained A/B Stress Test Scene (Stock OFF vs Capybara ON)
class CapybaraBenchLayer : public CCLayer {
public:
	static CCScene* createScene() {
		auto* scene = CCScene::create();
		auto* layer = new CapybaraBenchLayer();
		if (layer && layer->init()) {
			layer->autorelease();
			scene->addChild(layer);
			return scene;
		}
		CC_SAFE_DELETE(layer);
		return nullptr;
	}

protected:
	bool init() override {
		if (!CCLayer::init()) {
			return false;
		}

		auto winSize = CCDirector::sharedDirector()->getWinSize();

		auto* bg = CCLayerColor::create(ccc4(12, 16, 26, 255), winSize.width, winSize.height);
		this->addChild(bg, -10);

		// Create heavy sprite batch node (12,000 visible moving + 16,000 hidden/zero-alpha sprites)
		auto* tex = CCTextureCache::sharedTextureCache()->addImage("GJ_button_01.png", false);
		if (!tex) {
			tex = CCTextureCache::sharedTextureCache()->addImage("square02_small.png", false);
		}
		if (tex) {
			constexpr int kStaticCount = 12000;
			constexpr int kMovingCount = 8000;
			constexpr int kHiddenCount = 12000;
			m_batch = CCSpriteBatchNode::createWithTexture(tex, kStaticCount + kMovingCount + kHiddenCount + 64);
			this->addChild(m_batch, 1);

			m_visibleSprites.reserve(kMovingCount);
			m_hiddenSprites.reserve(kHiddenCount);

			// 12,000 static visible background sprites (tests Fast Batch Traverse + Prefetch!)
			for (int i = 0; i < kStaticCount; ++i) {
				auto* sp = CCSprite::createWithTexture(tex);
				sp->setScale(0.14f);
				sp->setOpacity(140);
				float rx = static_cast<float>((i * 59) % static_cast<int>(winSize.width));
				float ry = static_cast<float>((i * 113) % static_cast<int>(winSize.height));
				sp->setPosition({ rx, ry });
				m_batch->addChild(sp);
			}
			// 8,000 moving dynamic sprites (tests GL4.4 Persistent Ring + AVX2 streaming!)
			for (int i = 0; i < kMovingCount; ++i) {
				auto* sp = CCSprite::createWithTexture(tex);
				sp->setScale(0.18f);
				float rx = static_cast<float>((i * 73) % static_cast<int>(winSize.width));
				float ry = static_cast<float>((i * 137) % static_cast<int>(winSize.height));
				sp->setPosition({ rx, ry });
				m_batch->addChild(sp);
				m_visibleSprites.push_back(sp);
			}
			// 12,000 zero-alpha sprites inside moving groups (tests Zero-Alpha Cull + Redundant Opacity Skip!)
			for (int i = 0; i < kHiddenCount; ++i) {
				auto* sp = CCSprite::createWithTexture(tex);
				sp->setScale(0.18f);
				sp->setOpacity(0);
				sp->setPosition({ winSize.width * 0.5f, winSize.height * 0.5f });
				m_batch->addChild(sp);
				m_hiddenSprites.push_back(sp);
			}
		}

		// Create 20 heavy active particle systems (240 particles each -> tests GPU Instancing!) + 36 sleeping systems
		for (int i = 0; i < 20; ++i) {
			auto* ps = CCParticleSystemQuad::createWithTotalParticles(240, false);
			if (ps) {
				if (tex) ps->setTexture(tex);
				ps->setDuration(-1.f);
				ps->setLife(1.4f);
				ps->setEmissionRate(160.f);
				ps->setStartSize(10.f);
				ps->setEndSize(2.f);
				ps->setSpeed(65.f);
				ps->setPosition({
					winSize.width * (0.12f + 0.76f * (static_cast<float>(i % 5) / 4.f)),
					winSize.height * (0.22f + 0.56f * (static_cast<float>(i / 5) / 3.f))
				});
				this->addChild(ps, 2);
				m_particles.push_back(ps);
			}
		}
		for (int i = 0; i < 36; ++i) {
			auto* ps = CCParticleSystemQuad::createWithTotalParticles(64, false);
			if (ps) {
				if (tex) ps->setTexture(tex);
				ps->stopSystem();
				ps->setPosition({ winSize.width * 0.5f, winSize.height * 0.5f });
				this->addChild(ps, 2);
				m_particles.push_back(ps);
			}
		}

		// HUD banner
		auto* hudBg = CCLayerColor::create(ccc4(8, 12, 20, 215), winSize.width, 46.f);
		hudBg->setPosition({ 0.f, winSize.height - 46.f });
		this->addChild(hudBg, 100);

		m_statusLabel = CCLabelBMFont::create("Capybara A/B Stress Benchmark — Initializing...", "goldFont.fnt");
		m_statusLabel->setPosition({ winSize.width * 0.5f, winSize.height - 23.f });
		m_statusLabel->setScale(0.55f);
		this->addChild(m_statusLabel, 101);

		auto* cancelSpr = ButtonSprite::create("Cancel", 60, true, "goldFont.fnt", "GJ_button_06.png", 22.f, 0.5f);
		auto* cancelBtn = CCMenuItemSpriteExtra::create(cancelSpr, this, menu_selector(CapybaraBenchLayer::onCancel));
		auto* menu = CCMenu::create();
		menu->setPosition({ winSize.width - 44.f, winSize.height - 23.f });
		menu->addChild(cancelBtn);
		this->addChild(menu, 102);

		m_stockSamples.reserve(2048);
		m_capySamples.reserve(2048);

		// Start with Phase 0: Stock Warmup
		m_phase = 0;
		m_phaseTime = 0.0;
		Settings::forceStockMode.store(true, std::memory_order_relaxed);
		s_activeBenchLayer = this;

		this->scheduleUpdate();
		return true;
	}

	~CapybaraBenchLayer() override {
		Settings::forceStockMode.store(false, std::memory_order_relaxed);
		if (s_activeBenchLayer == this) {
			s_activeBenchLayer = nullptr;
		}
	}

	void update(float dt) override {
		m_animTime += dt;
		m_phaseTime += dt;

		// Animate sprites (forces realistic dirty-atlas + transform churn!)
		auto winSize = CCDirector::sharedDirector()->getWinSize();
		float dx = std::sin(m_animTime * 2.5f) * 2.0f;
		float dy = std::cos(m_animTime * 2.0f) * 1.5f;
		float rot = m_animTime * 45.0f;

		for (size_t i = 0; i < m_visibleSprites.size(); ++i) {
			auto* sp = m_visibleSprites[i];
			auto p = sp->getPosition();
			p.x += dx;
			p.y += dy;
			if (p.x < 0.f) p.x += winSize.width;
			if (p.x > winSize.width) p.x -= winSize.width;
			if (p.y < 0.f) p.y += winSize.height;
			if (p.y > winSize.height) p.y -= winSize.height;
			sp->setPosition(p);
			if ((i & 3u) == 0) {
				sp->setRotation(rot);
			}
		}

		// Touch hidden sprites with redundant opacity/position updates (just like GD Move/Alpha groups!)
		for (size_t i = 0; i < m_hiddenSprites.size(); ++i) {
			auto* sp = m_hiddenSprites[i];
			sp->setOpacity(0);
			sp->setPosition({ winSize.width * 0.5f + dx, winSize.height * 0.5f + dy });
		}

		// Phase state machine:
		// 0: Stock warmup (0.6s) -> 1: Stock measure (4.0s) -> 2: Capybara warmup (0.6s) -> 3: Capybara measure (4.0s) -> 4: Done
		if (m_phase == 0) {
			m_statusLabel->setString("Capybara Bench [1/2]: Warming up STOCK GD...");
			if (m_phaseTime >= 0.6) {
				m_phase = 1;
				m_phaseTime = 0.0;
				m_stockSamples.clear();
			}
		} else if (m_phase == 1) {
			double left = std::max(0.0, 4.0 - m_phaseTime);
			m_statusLabel->setString(fmt::format("Capybara Bench [1/2]: Measuring STOCK GD ({:.1f}s)...", left).c_str());
			if (m_phaseTime >= 4.0) {
				m_phase = 2;
				m_phaseTime = 0.0;
				Settings::forceStockMode.store(false, std::memory_order_relaxed);
			}
		} else if (m_phase == 2) {
			m_statusLabel->setString("Capybara Bench [2/2]: Warming up CAPYBARA ON...");
			if (m_phaseTime >= 0.6) {
				m_phase = 3;
				m_phaseTime = 0.0;
				m_capySamples.clear();
			}
		} else if (m_phase == 3) {
			double left = std::max(0.0, 4.0 - m_phaseTime);
			m_statusLabel->setString(fmt::format("Capybara Bench [2/2]: Measuring CAPYBARA ON ({:.1f}s)...", left).c_str());
			if (m_phaseTime >= 4.0) {
				m_phase = 4;
				finishAndPop();
			}
		}
	}

	void onCancel(CCObject*) {
		Settings::forceStockMode.store(false, std::memory_order_relaxed);
		s_activeBenchLayer = nullptr;
		CCDirector::sharedDirector()->popScene();
	}

	void finishAndPop() {
		Settings::forceStockMode.store(false, std::memory_order_relaxed);
		s_activeBenchLayer = nullptr;

		auto stock = BenchmarkManager::summarize("STOCK GD (OFF)", m_stockSamples);
		auto capy = BenchmarkManager::summarize("CAPYBARA (ON)", m_capySamples);

		double fpsGain = (stock.avgFps > 0.01) ? ((capy.avgFps - stock.avgFps) / stock.avgFps * 100.0) : 0.0;
		double lowGain = (stock.onePercentLow > 0.01) ? ((capy.onePercentLow - stock.onePercentLow) / stock.onePercentLow * 100.0) : 0.0;

		std::string shortText = fmt::format(
			"Stress A/B (32k sprites + 48 particles)\n"
			"STOCK: {:.1f} FPS (1% low: {:.1f})\n"
			"CAPYBARA: {:.1f} FPS (1% low: {:.1f})\n"
			"Gain: {:+.1f}% FPS | {:+.1f}% 1% Low",
			stock.avgFps, stock.onePercentLow,
			capy.avgFps, capy.onePercentLow,
			fpsGain, lowGain
		);

		auto& gl = GLAccelerator::get();
		auto& hw = HardwareRouter::get();
		std::string fullReport = fmt::format(
			"=== Capybara v0.6.2 Full-Throttle Hybrid A/B Stress Benchmark ===\n"
			"GPU: {} | OpenGL: {}\n"
			"Tier: {} | Backend: {} | Workers: {} | SIMD: {}\n"
			"Workload: 12k static + 8k moving + 12k zero-alpha sprites, 20x240 active + 36 idle particles\n\n"
			"[STOCK GD (OFF)] Frames: {}\n"
			"  Avg FPS: {:.1f} | 1% Low: {:.1f} | 0.1% Low: {:.1f} | Frame: {:.2f} ms\n"
			"  BatchDraw: {:.2f} ms | Particles: {:.2f} ms | Draws: {:.0f} | Quads: {:.0f}\n\n"
			"[CAPYBARA (ON)] Frames: {}\n"
			"  Avg FPS: {:.1f} | 1% Low: {:.1f} | 0.1% Low: {:.1f} | Frame: {:.2f} ms\n"
			"  BatchDraw: {:.2f} ms | Particles: {:.2f} ms | Draws: {:.0f} | Quads: {:.0f}\n\n"
			"DELTA: {:+.1f}% Avg FPS | {:+.1f}% 1% Low FPS\n",
			gl.gpuRenderer(), gl.glVersion(),
			hw.tierName(), gl.backendName(), hw.recommendedWorkers(), SimdMath::simdName(),
			stock.frameCount, stock.avgFps, stock.onePercentLow, stock.zeroPointOneLow, stock.avgFrameMs,
			stock.avgBatchMs, stock.avgParticleMs, stock.avgDrawCalls, stock.avgQuads,
			capy.frameCount, capy.avgFps, capy.onePercentLow, capy.zeroPointOneLow, capy.avgFrameMs,
			capy.avgBatchMs, capy.avgParticleMs, capy.avgDrawCalls, capy.avgQuads,
			fpsGain, lowGain
		);

		CCDirector::sharedDirector()->popScene();
		BenchmarkManager::get().publishReport(shortText, fullReport, true);
	}

public:
	void onSample(FrameSample const& s) {
		if (m_phase == 1) {
			m_stockSamples.push_back(s);
		} else if (m_phase == 3) {
			m_capySamples.push_back(s);
		}
	}

	inline static CapybaraBenchLayer* s_activeBenchLayer = nullptr;

private:
	CCSpriteBatchNode* m_batch = nullptr;
	CCLabelBMFont* m_statusLabel = nullptr;
	std::vector<CCSprite*> m_visibleSprites;
	std::vector<CCSprite*> m_hiddenSprites;
	std::vector<CCParticleSystemQuad*> m_particles;

	int m_phase = 0;
	double m_phaseTime = 0.0;
	float m_animTime = 0.0f;

	std::vector<FrameSample> m_stockSamples;
	std::vector<FrameSample> m_capySamples;
};

} // namespace

BenchmarkManager& BenchmarkManager::get() {
	static BenchmarkManager instance;
	return instance;
}

void BenchmarkManager::startStressBenchmark() {
	if (CapybaraBenchLayer::s_activeBenchLayer != nullptr) {
		return;
	}
	if (auto* scene = CapybaraBenchLayer::createScene()) {
		CCDirector::sharedDirector()->pushScene(scene);
	}
}

void BenchmarkManager::toggleLevelBenchmark() {
	if (m_levelBenchActive) {
		finishLevelBenchmark();
		return;
	}

	auto* pl = PlayLayer::get();
	if (!pl) {
		FLAlertLayer::create(
			"Capybara Benchmark",
			"Open any level first to run a <cg>15-second Level Benchmark</c> (or press <cy>F10</c> while playing)!\n\nFrom menus, use <cb>Quick Stress Bench (A/B)</c> instead.",
			"OK"
		)->show();
		return;
	}

	m_levelSamples.clear();
	m_levelSamples.reserve(4096);
	m_levelBenchElapsed = 0.0;
	m_levelBenchActive = true;

	if (pl->m_level) {
		m_levelName = pl->m_level->m_levelName;
		m_levelId = pl->m_level->m_levelID.value();
		m_levelObjects = pl->m_level->m_objectCount.value();
	} else {
		m_levelName = "Unknown Level";
		m_levelId = 0;
		m_levelObjects = 0;
	}

	// Ensure profiler HUD is visible so user sees recording timer
	Settings::profilerOverlay.store(true, std::memory_order_relaxed);
	log::info("[Capybara] Started 15s level benchmark on '{}' (ID: {}, Objects: {})", m_levelName, m_levelId, m_levelObjects);
}

bool BenchmarkManager::isBusy() const {
	return m_levelBenchActive || (CapybaraBenchLayer::s_activeBenchLayer != nullptr);
}

double BenchmarkManager::levelBenchRemainingSec() const {
	if (!m_levelBenchActive) return 0.0;
	return std::max(0.0, LEVEL_BENCH_DURATION - m_levelBenchElapsed);
}

void BenchmarkManager::abortLevelBenchmark() {
	m_levelBenchActive = false;
	m_levelSamples.clear();
}

void BenchmarkManager::recordFrameSample(FrameSample const& sample) {
	if (CapybaraBenchLayer::s_activeBenchLayer != nullptr) {
		CapybaraBenchLayer::s_activeBenchLayer->onSample(sample);
	}

	if (m_levelBenchActive) {
		m_levelSamples.push_back(sample);
		m_levelBenchElapsed += (sample.frameMs * 0.001);
		if (m_levelBenchElapsed >= LEVEL_BENCH_DURATION) {
			finishLevelBenchmark();
		}
	}
}

BenchSummary BenchmarkManager::summarize(std::string const& label, std::vector<FrameSample> const& samples) {
	BenchSummary out;
	out.label = label;
	out.frameCount = static_cast<uint32_t>(samples.size());
	if (samples.empty()) {
		return out;
	}

	std::vector<double> frameTimes;
	frameTimes.reserve(samples.size());

	double sumFrame = 0.0, sumUpd = 0.0, sumMove = 0.0, sumArea = 0.0;
	double sumVis = 0.0, sumBatch = 0.0, sumPart = 0.0, sumShaders = 0.0, sumDraws = 0.0, sumQuads = 0.0;

	for (auto const& s : samples) {
		frameTimes.push_back(s.frameMs);
		sumFrame += s.frameMs;
		sumUpd += s.updateMs;
		sumMove += s.moveMs;
		sumArea += s.areaMs;
		sumVis += s.visMs;
		sumBatch += s.batchMs;
		sumPart += s.particleMs;
		sumShaders += s.shadersMs;
		sumDraws += s.drawCalls;
		sumQuads += s.quads;
	}

	double invN = 1.0 / static_cast<double>(samples.size());
	out.avgFrameMs = sumFrame * invN;
	out.avgFps = out.avgFrameMs > 0.001 ? (1000.0 / out.avgFrameMs) : 0.0;
	out.avgUpdateMs = sumUpd * invN;
	out.avgMoveMs = sumMove * invN;
	out.avgAreaMs = sumArea * invN;
	out.avgVisMs = sumVis * invN;
	out.avgBatchMs = sumBatch * invN;
	out.avgParticleMs = sumPart * invN;
	out.avgShadersMs = sumShaders * invN;
	out.avgDrawCalls = sumDraws * invN;
	out.avgQuads = sumQuads * invN;

	std::sort(frameTimes.begin(), frameTimes.end(), std::greater<double>());
	auto calcLow = [&](size_t denom) {
		size_t cnt = std::max<size_t>(1, frameTimes.size() / denom);
		double s = 0.0;
		for (size_t i = 0; i < cnt; ++i) s += frameTimes[i];
		double ms = s / static_cast<double>(cnt);
		return ms > 0.001 ? (1000.0 / ms) : 0.0;
	};
	out.onePercentLow = calcLow(100);
	out.zeroPointOneLow = calcLow(1000);

	return out;
}

void BenchmarkManager::finishLevelBenchmark() {
	m_levelBenchActive = false;
	auto sum = summarize(m_levelName, m_levelSamples);
	auto& gl = GLAccelerator::get();
	auto& hw = HardwareRouter::get();

	std::string shortText = fmt::format(
		"Level: {} ({} objs)\n"
		"Avg: {:.1f} FPS | 1% Low: {:.1f} | 0.1%: {:.1f}\n"
		"Draws: {:.0f} | Vis: {:.2f}ms | Batch: {:.2f}ms\n"
		"Move: {:.2f}ms | Part: {:.2f}ms | Shd: {:.2f}ms",
		m_levelName, m_levelObjects,
		sum.avgFps, sum.onePercentLow, sum.zeroPointOneLow,
		sum.avgDrawCalls, sum.avgVisMs, sum.avgBatchMs,
		sum.avgMoveMs, sum.avgParticleMs, sum.avgShadersMs
	);

	std::string fullReport = fmt::format(
		"=== Capybara v0.6.2 Full-Throttle Hybrid Level Benchmark ===\n"
		"Level: {} (ID: {}, Objects: {})\n"
		"GPU: {} | OpenGL: {}\n"
		"Tier: {} | Backend: {} | Workers: {} | SIMD: {}\n"
		"Settings: Ring={}, DirtyRange={}, GpuInst={}, MT={}, FastXform={}, HSV={}, ZSort={}, ShdRes={}%, OBS={}fps, RCAS={}%, Aniso={}x\n"
		"Frames Captured: {} ({:.1f}s)\n"
		"Avg FPS: {:.1f} | 1% Low: {:.1f} | 0.1% Low: {:.1f} | Avg Frame: {:.2f} ms\n"
		"Avg Draw Calls: {:.0f} | Avg Quads/Frame: {:.0f}\n"
		"Phase Breakdown (ms/frame):\n"
		"  GameUpdate:  {:.2f} ms\n"
		"  MoveActions: {:.2f} ms\n"
		"  AreaActions: {:.2f} ms\n"
		"  Visibility:  {:.2f} ms\n"
		"  BatchDraw:   {:.2f} ms\n"
		"  Shaders2.2:  {:.2f} ms\n"
		"  Particles:   {:.2f} ms\n",
		m_levelName, m_levelId, m_levelObjects,
		gl.gpuRenderer(), gl.glVersion(),
		hw.tierName(), gl.backendName(), hw.recommendedWorkers(), SimdMath::simdName(),
		Settings::gpuRingBuffer.load(), Settings::dirtyRangeUpload.load(), Settings::gpuInstancing.load(),
		Settings::cpuMultiThread.load(), Settings::batchFastDraw.load(), Settings::hsvColorCache.load(),
		Settings::fastZSort.load(), Settings::shaderResScale.load(),
		Settings::obsFramePacerFps.load(), Settings::rcasSharpening.load(), Settings::anisotropyLevel.load(),
		sum.frameCount, m_levelBenchElapsed,
		sum.avgFps, sum.onePercentLow, sum.zeroPointOneLow, sum.avgFrameMs,
		sum.avgDrawCalls, sum.avgQuads,
		sum.avgUpdateMs, sum.avgMoveMs, sum.avgAreaMs, sum.avgVisMs, sum.avgBatchMs, sum.avgShadersMs, sum.avgParticleMs
	);

	publishReport(shortText, fullReport, true);
}

void BenchmarkManager::publishReport(std::string const& shortSummary, std::string const& fullReport, bool showAlert) {
	m_lastReportShort = shortSummary;
	m_lastReportFull = fullReport;

	// Save report to Geode config directory using Geode's cross-platform file API
	auto dir = Mod::get()->getConfigDir();
	(void)geode::utils::file::createDirectoryAll(dir);
	(void)geode::utils::file::writeString(dir / "benchmark_latest.txt", fullReport);

	// Copy full report directly to clipboard for easy sharing!
	geode::utils::clipboard::write(fullReport);
	log::info("\n{}", fullReport);

	if (showAlert) {
		std::string alertBody = fmt::format(
			"{}\n\n<cg>Full report copied to clipboard</c> & saved to:\n<cy>geode/config/nokottt.capybara/benchmark_latest.txt</c>",
			shortSummary
		);
		FLAlertLayer::create("Capybara Benchmark Complete", alertBody, "Awesome!")->show();
	}
}

void BenchmarkManager::copyLastReportToClipboard() {
	if (m_lastReportFull.empty()) {
		FLAlertLayer::create("Capybara Benchmark", "No benchmark report recorded yet! Run a Quick Stress Bench or press <cy>F10</c> inside a level.", "OK")->show();
		return;
	}
	geode::utils::clipboard::write(m_lastReportFull);
	FLAlertLayer::create("Copied!", "Full benchmark report copied to your clipboard.", "OK")->show();
}

} // namespace capybara
