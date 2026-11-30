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
	inline static std::atomic<bool> dirtyRangeUpload{true};
	inline static std::atomic<bool> gpuInstancing{true};
	inline static std::atomic<bool> cpuMultiThread{true};
	inline static std::atomic<bool> batchFastDraw{true};
	inline static std::atomic<bool> hsvColorCache{true};
	inline static std::atomic<bool> fastZSort{true};
	inline static std::atomic<bool> batchFastPath{true};
	inline static std::atomic<bool> particleCull{true};
	inline static std::atomic<bool> simdParticles{true};
	inline static std::atomic<bool> bgDynamicFps{true};
	inline static std::atomic<bool> antiSlowMo{false};
	inline static std::atomic<bool> bigCorePin{true};
	inline static std::atomic<bool> smartVis60Hz{false};
	inline static std::atomic<bool> hideMenuButtons{false};

	// Optional Turbo FPS visual trim toggles (ALL OFF by default -> 0% LDM out of the box!)
	inline static std::atomic<bool> turboNoGlow{false};
	inline static std::atomic<bool> turboNoAdditive{false};
	inline static std::atomic<bool> turboForceLdm{false};
	inline static std::atomic<bool> turboNoFade{false};

	inline static std::atomic<int> decoCullLevel{0};      // 0 = Off, 1 = -50% static deco, 2 = -100% static deco
	inline static std::atomic<int> renderScale{100};      // 50..100 (100 = Native)
	inline static std::atomic<int> shaderResScale{100};   // -1 = Disabled, 0 = Vanilla 2608px, 50/75/100 = Scaled/Native
	inline static std::atomic<int> obsFramePacerFps{0};   // 0 = Off, 60/90/120/144/240
	inline static std::atomic<int> particleScale{100};    // 0 = Off, 25/50/75/100
	inline static std::atomic<int> rcasSharpening{0};     // 0..100
	inline static std::atomic<int> anisotropyLevel{8};    // 0/4/8/16

	// Temporary override used during automated A/B benchmark ("Stock OFF" pass) or user Stock comparison
	inline static std::atomic<bool> forceStockMode{false};
	inline static std::atomic<bool> stockBypass{false};

	static bool isStockBypass() {
		return forceStockMode.load(std::memory_order_relaxed) || stockBypass.load(std::memory_order_relaxed);
	}

	static bool useGpuRing() {
		return !isStockBypass() && gpuRingBuffer.load(std::memory_order_relaxed);
	}
	static bool useDirtyRangeUpload() {
		return !isStockBypass() && dirtyRangeUpload.load(std::memory_order_relaxed);
	}
	static bool useGpuInstancing() {
		return !isStockBypass() && gpuInstancing.load(std::memory_order_relaxed);
	}
	static bool useCpuMultiThread() {
		return !isStockBypass() && cpuMultiThread.load(std::memory_order_relaxed);
	}
	static bool useBatchFastDraw() {
		return !isStockBypass() && batchFastDraw.load(std::memory_order_relaxed);
	}
	static bool useHsvCache() {
		return !isStockBypass() && hsvColorCache.load(std::memory_order_relaxed);
	}
	static bool useFastZSort() {
		return !isStockBypass() && fastZSort.load(std::memory_order_relaxed);
	}
	static bool useBatchFastPath() {
		return !isStockBypass() && batchFastPath.load(std::memory_order_relaxed);
	}
	static bool useParticleCull() {
		return !isStockBypass() && particleCull.load(std::memory_order_relaxed);
	}
	static bool useSimdParticles() {
		return !isStockBypass() && simdParticles.load(std::memory_order_relaxed);
	}
	static bool useBgDynamicFps() {
		return !isStockBypass() && bgDynamicFps.load(std::memory_order_relaxed);
	}
	static bool useAntiSlowMo() {
		return !isStockBypass() && antiSlowMo.load(std::memory_order_relaxed);
	}
	static bool useBigCorePin() {
		return !isStockBypass() && bigCorePin.load(std::memory_order_relaxed);
	}
	static bool useSmartVis60Hz() {
		return !isStockBypass() && smartVis60Hz.load(std::memory_order_relaxed);
	}
	static int effectiveDecoCullLevel() {
		return isStockBypass() ? 0 : decoCullLevel.load(std::memory_order_relaxed);
	}
	static bool useTurboNoGlow() {
		return !isStockBypass() && turboNoGlow.load(std::memory_order_relaxed);
	}
	static bool useTurboNoAdditive() {
		return !isStockBypass() && turboNoAdditive.load(std::memory_order_relaxed);
	}
	static bool useTurboForceLdm() {
		return !isStockBypass() && turboForceLdm.load(std::memory_order_relaxed);
	}
	static bool useTurboNoFade() {
		return !isStockBypass() && turboNoFade.load(std::memory_order_relaxed);
	}
	static int effectiveRenderScale() {
		return isStockBypass() ? 100 : renderScale.load(std::memory_order_relaxed);
	}
	static int effectiveShaderResScale() {
		return isStockBypass() ? 0 : shaderResScale.load(std::memory_order_relaxed);
	}
	static int effectiveParticleScale() {
		return isStockBypass() ? 100 : particleScale.load(std::memory_order_relaxed);
	}
	static int effectiveRcasSharpening() {
		return isStockBypass() ? 0 : rcasSharpening.load(std::memory_order_relaxed);
	}
	static int effectivePacerFps() {
		return isStockBypass() ? 0 : obsFramePacerFps.load(std::memory_order_relaxed);
	}

	static void reload() {
		auto* mod = geode::Mod::get();
		if (!mod) return;
		profilerOverlay.store(mod->getSettingValue<bool>("profiler-overlay"), std::memory_order_relaxed);
		profilerCompact.store(mod->getSettingValue<bool>("profiler-compact"), std::memory_order_relaxed);
		gpuRingBuffer.store(mod->getSettingValue<bool>("gpu-ring-buffer"), std::memory_order_relaxed);
		dirtyRangeUpload.store(mod->getSettingValue<bool>("dirty-range-upload"), std::memory_order_relaxed);
		gpuInstancing.store(mod->getSettingValue<bool>("gpu-instancing"), std::memory_order_relaxed);
		cpuMultiThread.store(mod->getSettingValue<bool>("cpu-multithread"), std::memory_order_relaxed);
		batchFastDraw.store(mod->getSettingValue<bool>("batch-fastdraw"), std::memory_order_relaxed);
		hsvColorCache.store(mod->getSettingValue<bool>("hsv-color-cache"), std::memory_order_relaxed);
		fastZSort.store(mod->getSettingValue<bool>("fast-z-sort"), std::memory_order_relaxed);
		batchFastPath.store(mod->getSettingValue<bool>("batch-fastpath"), std::memory_order_relaxed);
		particleCull.store(mod->getSettingValue<bool>("particle-cull"), std::memory_order_relaxed);
		simdParticles.store(mod->getSettingValue<bool>("simd-particles"), std::memory_order_relaxed);
		bgDynamicFps.store(mod->getSettingValue<bool>("bg-dynamic-fps"), std::memory_order_relaxed);
		antiSlowMo.store(mod->getSettingValue<bool>("anti-slowmo"), std::memory_order_relaxed);
		bigCorePin.store(mod->getSettingValue<bool>("big-core-pin"), std::memory_order_relaxed);
		smartVis60Hz.store(mod->getSettingValue<bool>("smart-vis-60hz"), std::memory_order_relaxed);
		hideMenuButtons.store(mod->getSettingValue<bool>("hide-menu-buttons"), std::memory_order_relaxed);
		turboNoGlow.store(mod->getSettingValue<bool>("turbo-no-glow"), std::memory_order_relaxed);
		turboNoAdditive.store(mod->getSettingValue<bool>("turbo-no-additive"), std::memory_order_relaxed);
		turboForceLdm.store(mod->getSettingValue<bool>("turbo-force-ldm"), std::memory_order_relaxed);
		turboNoFade.store(mod->getSettingValue<bool>("turbo-no-fade"), std::memory_order_relaxed);
		decoCullLevel.store(
			static_cast<int>(std::clamp<int64_t>(mod->getSettingValue<int64_t>("deco-cull-level"), 0, 2)),
			std::memory_order_relaxed
		);
		renderScale.store(
			static_cast<int>(std::clamp<int64_t>(mod->getSettingValue<int64_t>("render-scale"), 50, 100)),
			std::memory_order_relaxed
		);
		shaderResScale.store(
			static_cast<int>(std::clamp<int64_t>(mod->getSettingValue<int64_t>("shader-res-scale"), -1, 100)),
			std::memory_order_relaxed
		);
		obsFramePacerFps.store(
			static_cast<int>(std::clamp<int64_t>(mod->getSettingValue<int64_t>("obs-frame-pacer"), 0, 240)),
			std::memory_order_relaxed
		);
		particleScale.store(
			static_cast<int>(std::clamp<int64_t>(mod->getSettingValue<int64_t>("particle-scale"), 0, 100)),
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
	}

	static void init() {
		reload();

#ifdef GEODE_IS_ANDROID
		// On Android big.LITTLE CPUs, single-threaded NEON batch fast-path beats cross-core spin-waits.
		if (auto* mod = geode::Mod::get()) {
			if (!mod->getSavedValue<bool>("android-v081-mt-default", false)) {
				mod->setSavedValue<bool>("android-v081-mt-default", true);
				setBool("cpu-multithread", cpuMultiThread, false);
			}
		}
#endif

		if (auto* mod = geode::Mod::get()) {
			// Clean one-time migration: revert anti-slowmo default to OFF so GD SmoothFix isn't overridden unexpectedly
			if (!mod->getSavedValue<bool>("v095-antislowmo-off", false)) {
				mod->setSavedValue<bool>("v095-antislowmo-off", true);
				setBool("anti-slowmo", antiSlowMo, false);
			}
		}

		geode::listenForSettingChanges<bool>("profiler-overlay", [](bool v) { profilerOverlay.store(v, std::memory_order_relaxed); });
		geode::listenForSettingChanges<bool>("profiler-compact", [](bool v) { profilerCompact.store(v, std::memory_order_relaxed); });
		geode::listenForSettingChanges<bool>("gpu-ring-buffer", [](bool v) { gpuRingBuffer.store(v, std::memory_order_relaxed); });
		geode::listenForSettingChanges<bool>("dirty-range-upload", [](bool v) { dirtyRangeUpload.store(v, std::memory_order_relaxed); });
		geode::listenForSettingChanges<bool>("gpu-instancing", [](bool v) { gpuInstancing.store(v, std::memory_order_relaxed); });
		geode::listenForSettingChanges<bool>("cpu-multithread", [](bool v) { cpuMultiThread.store(v, std::memory_order_relaxed); });
		geode::listenForSettingChanges<bool>("batch-fastdraw", [](bool v) { batchFastDraw.store(v, std::memory_order_relaxed); });
		geode::listenForSettingChanges<bool>("hsv-color-cache", [](bool v) { hsvColorCache.store(v, std::memory_order_relaxed); });
		geode::listenForSettingChanges<bool>("fast-z-sort", [](bool v) { fastZSort.store(v, std::memory_order_relaxed); });
		geode::listenForSettingChanges<bool>("batch-fastpath", [](bool v) { batchFastPath.store(v, std::memory_order_relaxed); });
		geode::listenForSettingChanges<bool>("particle-cull", [](bool v) { particleCull.store(v, std::memory_order_relaxed); });
		geode::listenForSettingChanges<bool>("simd-particles", [](bool v) { simdParticles.store(v, std::memory_order_relaxed); });
		geode::listenForSettingChanges<bool>("bg-dynamic-fps", [](bool v) { bgDynamicFps.store(v, std::memory_order_relaxed); });
		geode::listenForSettingChanges<bool>("anti-slowmo", [](bool v) { antiSlowMo.store(v, std::memory_order_relaxed); });
		geode::listenForSettingChanges<bool>("big-core-pin", [](bool v) { bigCorePin.store(v, std::memory_order_relaxed); });
		geode::listenForSettingChanges<bool>("smart-vis-60hz", [](bool v) { smartVis60Hz.store(v, std::memory_order_relaxed); });
		geode::listenForSettingChanges<bool>("hide-menu-buttons", [](bool v) { hideMenuButtons.store(v, std::memory_order_relaxed); });
		geode::listenForSettingChanges<bool>("turbo-no-glow", [](bool v) { turboNoGlow.store(v, std::memory_order_relaxed); });
		geode::listenForSettingChanges<bool>("turbo-no-additive", [](bool v) { turboNoAdditive.store(v, std::memory_order_relaxed); });
		geode::listenForSettingChanges<bool>("turbo-force-ldm", [](bool v) { turboForceLdm.store(v, std::memory_order_relaxed); });
		geode::listenForSettingChanges<bool>("turbo-no-fade", [](bool v) { turboNoFade.store(v, std::memory_order_relaxed); });
		geode::listenForSettingChanges<int64_t>("deco-cull-level", [](int64_t v) {
			decoCullLevel.store(static_cast<int>(std::clamp<int64_t>(v, 0, 2)), std::memory_order_relaxed);
		});
		geode::listenForSettingChanges<int64_t>("render-scale", [](int64_t v) {
			renderScale.store(static_cast<int>(std::clamp<int64_t>(v, 50, 100)), std::memory_order_relaxed);
		});
		geode::listenForSettingChanges<int64_t>("shader-res-scale", [](int64_t v) {
			shaderResScale.store(static_cast<int>(std::clamp<int64_t>(v, -1, 100)), std::memory_order_relaxed);
		});
		geode::listenForSettingChanges<int64_t>("obs-frame-pacer", [](int64_t v) {
			obsFramePacerFps.store(static_cast<int>(std::clamp<int64_t>(v, 0, 240)), std::memory_order_relaxed);
		});
		geode::listenForSettingChanges<int64_t>("particle-scale", [](int64_t v) {
			particleScale.store(static_cast<int>(std::clamp<int64_t>(v, 0, 100)), std::memory_order_relaxed);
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
		setBool("dirty-range-upload", dirtyRangeUpload, true);
		setBool("gpu-instancing", gpuInstancing, true);
#ifdef GEODE_IS_ANDROID
		setBool("cpu-multithread", cpuMultiThread, false);
#else
		setBool("cpu-multithread", cpuMultiThread, true);
#endif
		setBool("batch-fastdraw", batchFastDraw, true);
		setBool("hsv-color-cache", hsvColorCache, true);
		setBool("fast-z-sort", fastZSort, true);
		setBool("batch-fastpath", batchFastPath, true);
		setBool("particle-cull", particleCull, true);
		setBool("simd-particles", simdParticles, true);
		setBool("bg-dynamic-fps", bgDynamicFps, true);
		setBool("anti-slowmo", antiSlowMo, false);
		setBool("big-core-pin", bigCorePin, true);
		setBool("smart-vis-60hz", smartVis60Hz, false);
		setBool("hide-menu-buttons", hideMenuButtons, false);
		setBool("turbo-no-glow", turboNoGlow, false);
		setBool("turbo-no-additive", turboNoAdditive, false);
		setBool("turbo-force-ldm", turboForceLdm, false);
		setBool("turbo-no-fade", turboNoFade, false);
		setInt("deco-cull-level", decoCullLevel, 0, 0, 2);
		setInt("render-scale", renderScale, 100, 50, 100);
		setInt("shader-res-scale", shaderResScale, 100, -1, 100);
		setInt("obs-frame-pacer", obsFramePacerFps, 0, 0, 240);
		setInt("particle-scale", particleScale, 100, 0, 100);
		setInt("rcas-sharpening", rcasSharpening, 0, 0, 100);
		setInt("anisotropy-level", anisotropyLevel, 8, 0, 16);
	}
};

} // namespace capybara
