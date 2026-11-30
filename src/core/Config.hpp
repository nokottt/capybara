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
	inline static std::atomic<bool> batchFastPath{true};
	inline static std::atomic<bool> particleCull{true};
	inline static std::atomic<bool> substepDecoOpt{true};
	inline static std::atomic<bool> bgDynamicFps{true};
	inline static std::atomic<bool> hideMenuButtons{false};

	// Optional visual trims (OFF by default -> 1:1 vanilla visuals out of the box)
	inline static std::atomic<bool> turboNoGlow{false};
	inline static std::atomic<bool> turboForceLdm{false};

	inline static std::atomic<int> renderScale{100};      // 50..100 (100 = Native)
	inline static std::atomic<int> shaderResScale{100};   // -1 = Disabled, 0 = Vanilla 2608px, 50/75/100 = Scaled/Native
	inline static std::atomic<int> obsFramePacerFps{0};   // 0 = Off, 60/90/120/144/240
	inline static std::atomic<int> particleScale{100};    // 0 = Off, 25/50/75/100
	inline static std::atomic<int> rcasSharpening{0};     // 0..100
	inline static std::atomic<int> anisotropyLevel{4};    // 0/4/8/16

	// Temporary override used during automated A/B benchmark or manual Stock comparison
	inline static std::atomic<bool> forceStockMode{false};
	inline static std::atomic<bool> stockBypass{false};

	static bool isStockBypass() {
		return forceStockMode.load(std::memory_order_relaxed) || stockBypass.load(std::memory_order_relaxed);
	}

	static bool useGpuRing() {
#ifdef GEODE_IS_ANDROID
		return false;
#else
		return !isStockBypass() && gpuRingBuffer.load(std::memory_order_relaxed);
#endif
	}
	static bool useBatchFastPath() {
		return !isStockBypass() && batchFastPath.load(std::memory_order_relaxed);
	}
	static bool useParticleCull() {
		return !isStockBypass() && particleCull.load(std::memory_order_relaxed);
	}
	static bool useSubstepDecoOpt() {
		return !isStockBypass() && substepDecoOpt.load(std::memory_order_relaxed);
	}
	static bool useBgDynamicFps() {
#ifdef GEODE_IS_ANDROID
		return false;
#else
		return !isStockBypass() && bgDynamicFps.load(std::memory_order_relaxed);
#endif
	}
	static bool useTurboNoGlow() {
		return !isStockBypass() && turboNoGlow.load(std::memory_order_relaxed);
	}
	static bool useTurboForceLdm() {
		return !isStockBypass() && turboForceLdm.load(std::memory_order_relaxed);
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
		batchFastPath.store(mod->getSettingValue<bool>("batch-fastpath"), std::memory_order_relaxed);
		particleCull.store(mod->getSettingValue<bool>("particle-cull"), std::memory_order_relaxed);
		substepDecoOpt.store(mod->getSettingValue<bool>("substep-deco-opt"), std::memory_order_relaxed);
		bgDynamicFps.store(mod->getSettingValue<bool>("bg-dynamic-fps"), std::memory_order_relaxed);
		hideMenuButtons.store(mod->getSettingValue<bool>("hide-menu-buttons"), std::memory_order_relaxed);
		turboNoGlow.store(mod->getSettingValue<bool>("turbo-no-glow"), std::memory_order_relaxed);
		turboForceLdm.store(mod->getSettingValue<bool>("turbo-force-ldm"), std::memory_order_relaxed);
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

		geode::listenForSettingChanges<bool>("profiler-overlay", [](bool v) { profilerOverlay.store(v, std::memory_order_relaxed); });
		geode::listenForSettingChanges<bool>("profiler-compact", [](bool v) { profilerCompact.store(v, std::memory_order_relaxed); });
		geode::listenForSettingChanges<bool>("gpu-ring-buffer", [](bool v) { gpuRingBuffer.store(v, std::memory_order_relaxed); });
		geode::listenForSettingChanges<bool>("batch-fastpath", [](bool v) { batchFastPath.store(v, std::memory_order_relaxed); });
		geode::listenForSettingChanges<bool>("particle-cull", [](bool v) { particleCull.store(v, std::memory_order_relaxed); });
		geode::listenForSettingChanges<bool>("substep-deco-opt", [](bool v) { substepDecoOpt.store(v, std::memory_order_relaxed); });
		geode::listenForSettingChanges<bool>("bg-dynamic-fps", [](bool v) { bgDynamicFps.store(v, std::memory_order_relaxed); });
		geode::listenForSettingChanges<bool>("hide-menu-buttons", [](bool v) { hideMenuButtons.store(v, std::memory_order_relaxed); });
		geode::listenForSettingChanges<bool>("turbo-no-glow", [](bool v) { turboNoGlow.store(v, std::memory_order_relaxed); });
		geode::listenForSettingChanges<bool>("turbo-force-ldm", [](bool v) { turboForceLdm.store(v, std::memory_order_relaxed); });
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
		setBool("batch-fastpath", batchFastPath, true);
		setBool("particle-cull", particleCull, true);
		setBool("substep-deco-opt", substepDecoOpt, true);
		setBool("bg-dynamic-fps", bgDynamicFps, true);
		setBool("hide-menu-buttons", hideMenuButtons, false);
		setBool("turbo-no-glow", turboNoGlow, false);
		setBool("turbo-force-ldm", turboForceLdm, false);
		setInt("render-scale", renderScale, 100, 50, 100);
		setInt("shader-res-scale", shaderResScale, 100, -1, 100);
		setInt("obs-frame-pacer", obsFramePacerFps, 0, 0, 240);
		setInt("particle-scale", particleScale, 100, 0, 100);
		setInt("rcas-sharpening", rcasSharpening, 0, 0, 100);
#ifdef GEODE_IS_ANDROID
		setInt("anisotropy-level", anisotropyLevel, 4, 0, 16);
#else
		setInt("anisotropy-level", anisotropyLevel, 8, 0, 16);
#endif
	}
};

} // namespace capybara
