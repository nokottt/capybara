#pragma once

#include <Geode/Geode.hpp>
#include <algorithm>
#include <atomic>
#include <cstdint>

namespace capybara {

struct Settings {
	inline static std::atomic<bool> profilerOverlay{true};
	inline static std::atomic<bool> profilerCompact{false};
	inline static std::atomic<bool> gpuRingBuffer{true};
	inline static std::atomic<bool> batchFastDraw{true};
	inline static std::atomic<bool> mvpUniformCache{true};
	inline static std::atomic<bool> fastZSort{true};
	inline static std::atomic<bool> batchFastPath{true};
	inline static std::atomic<bool> invisibleCull{true};
	inline static std::atomic<bool> particleCull{true};
	inline static std::atomic<bool> simdParticles{true};
	inline static std::atomic<bool> redundantStateSkip{true};
	inline static std::atomic<int> particleScale{100};
	inline static std::atomic<int> rcasSharpening{0};
	inline static std::atomic<int> anisotropyLevel{8};

	// Temporary override used during automated A/B benchmark ("Stock OFF" pass)
	inline static std::atomic<bool> forceStockMode{false};

	static bool useGpuRing() {
		return !forceStockMode.load(std::memory_order_relaxed) && gpuRingBuffer.load(std::memory_order_relaxed);
	}
	static bool useBatchFastDraw() {
		return !forceStockMode.load(std::memory_order_relaxed) && batchFastDraw.load(std::memory_order_relaxed);
	}
	static bool useMvpUniformCache() {
		return !forceStockMode.load(std::memory_order_relaxed) && mvpUniformCache.load(std::memory_order_relaxed);
	}
	static bool useFastZSort() {
		return !forceStockMode.load(std::memory_order_relaxed) && fastZSort.load(std::memory_order_relaxed);
	}
	static bool useBatchFastPath() {
		return !forceStockMode.load(std::memory_order_relaxed) && batchFastPath.load(std::memory_order_relaxed);
	}
	static bool useInvisibleCull() {
		return !forceStockMode.load(std::memory_order_relaxed) && invisibleCull.load(std::memory_order_relaxed);
	}
	static bool useParticleCull() {
		return !forceStockMode.load(std::memory_order_relaxed) && particleCull.load(std::memory_order_relaxed);
	}
	static bool useSimdParticles() {
		return !forceStockMode.load(std::memory_order_relaxed) && simdParticles.load(std::memory_order_relaxed);
	}
	static bool useRedundantStateSkip() {
		return !forceStockMode.load(std::memory_order_relaxed) && redundantStateSkip.load(std::memory_order_relaxed);
	}

	static void init() {
		auto* mod = geode::Mod::get();
		profilerOverlay.store(mod->getSettingValue<bool>("profiler-overlay"), std::memory_order_relaxed);
		profilerCompact.store(mod->getSettingValue<bool>("profiler-compact"), std::memory_order_relaxed);
		gpuRingBuffer.store(mod->getSettingValue<bool>("gpu-ring-buffer"), std::memory_order_relaxed);
		batchFastDraw.store(mod->getSettingValue<bool>("batch-fastdraw"), std::memory_order_relaxed);
		mvpUniformCache.store(mod->getSettingValue<bool>("mvp-uniform-cache"), std::memory_order_relaxed);
		fastZSort.store(mod->getSettingValue<bool>("fast-z-sort"), std::memory_order_relaxed);
		batchFastPath.store(mod->getSettingValue<bool>("batch-fastpath"), std::memory_order_relaxed);
		invisibleCull.store(mod->getSettingValue<bool>("invisible-cull"), std::memory_order_relaxed);
		particleCull.store(mod->getSettingValue<bool>("particle-cull"), std::memory_order_relaxed);
		simdParticles.store(mod->getSettingValue<bool>("simd-particles"), std::memory_order_relaxed);
		redundantStateSkip.store(mod->getSettingValue<bool>("redundant-state-skip"), std::memory_order_relaxed);
		particleScale.store(
			static_cast<int>(std::clamp<int64_t>(mod->getSettingValue<int64_t>("particle-scale"), 25, 100)),
			std::memory_order_relaxed
		);
		rcasSharpening.store(
			static_cast<int>(std::clamp<int64_t>(mod->getSettingValue<int64_t>("rcas-sharpening"), 0, 100)),
			std::memory_order_relaxed
		);
		anisotropyLevel.store(
			static_cast<int>(std::clamp<int64_t>(mod->getSettingValue<int64_t>("anisotropy-level"), 0, 16)),
			std::memory_order_relaxed
		);

		geode::listenForSettingChanges<bool>("profiler-overlay", [](bool v) { profilerOverlay.store(v, std::memory_order_relaxed); });
		geode::listenForSettingChanges<bool>("profiler-compact", [](bool v) { profilerCompact.store(v, std::memory_order_relaxed); });
		geode::listenForSettingChanges<bool>("gpu-ring-buffer", [](bool v) { gpuRingBuffer.store(v, std::memory_order_relaxed); });
		geode::listenForSettingChanges<bool>("batch-fastdraw", [](bool v) { batchFastDraw.store(v, std::memory_order_relaxed); });
		geode::listenForSettingChanges<bool>("mvp-uniform-cache", [](bool v) { mvpUniformCache.store(v, std::memory_order_relaxed); });
		geode::listenForSettingChanges<bool>("fast-z-sort", [](bool v) { fastZSort.store(v, std::memory_order_relaxed); });
		geode::listenForSettingChanges<bool>("batch-fastpath", [](bool v) { batchFastPath.store(v, std::memory_order_relaxed); });
		geode::listenForSettingChanges<bool>("invisible-cull", [](bool v) { invisibleCull.store(v, std::memory_order_relaxed); });
		geode::listenForSettingChanges<bool>("particle-cull", [](bool v) { particleCull.store(v, std::memory_order_relaxed); });
		geode::listenForSettingChanges<bool>("simd-particles", [](bool v) { simdParticles.store(v, std::memory_order_relaxed); });
		geode::listenForSettingChanges<bool>("redundant-state-skip", [](bool v) { redundantStateSkip.store(v, std::memory_order_relaxed); });
		geode::listenForSettingChanges<int64_t>("particle-scale", [](int64_t v) {
			particleScale.store(static_cast<int>(std::clamp<int64_t>(v, 25, 100)), std::memory_order_relaxed);
		});
		geode::listenForSettingChanges<int64_t>("rcas-sharpening", [](int64_t v) {
			rcasSharpening.store(static_cast<int>(std::clamp<int64_t>(v, 0, 100)), std::memory_order_relaxed);
		});
		geode::listenForSettingChanges<int64_t>("anisotropy-level", [](int64_t v) {
			anisotropyLevel.store(static_cast<int>(std::clamp<int64_t>(v, 0, 16)), std::memory_order_relaxed);
		});
	}

	static void setBool(char const* key, std::atomic<bool>& field, bool value) {
		field.store(value, std::memory_order_relaxed);
		geode::Mod::get()->setSettingValue<bool>(key, value);
	}

	static void setInt(char const* key, std::atomic<int>& field, int value, int minV, int maxV) {
		int clamped = std::clamp(value, minV, maxV);
		field.store(clamped, std::memory_order_relaxed);
		geode::Mod::get()->setSettingValue<int64_t>(key, static_cast<int64_t>(clamped));
	}

	static void resetDefaults() {
		setBool("profiler-overlay", profilerOverlay, true);
		setBool("profiler-compact", profilerCompact, false);
		setBool("gpu-ring-buffer", gpuRingBuffer, true);
		setBool("batch-fastdraw", batchFastDraw, true);
		setBool("mvp-uniform-cache", mvpUniformCache, true);
		setBool("fast-z-sort", fastZSort, true);
		setBool("batch-fastpath", batchFastPath, true);
		setBool("invisible-cull", invisibleCull, true);
		setBool("particle-cull", particleCull, true);
		setBool("simd-particles", simdParticles, true);
		setBool("redundant-state-skip", redundantStateSkip, true);
		setInt("particle-scale", particleScale, 100, 25, 100);
		setInt("rcas-sharpening", rcasSharpening, 0, 0, 100);
		setInt("anisotropy-level", anisotropyLevel, 8, 0, 16);
	}
};

} // namespace capybara
