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
	inline static std::atomic<bool> invisibleCull{true};
	inline static std::atomic<bool> particleCull{true};
	inline static std::atomic<int> particleScale{100};

	static void init() {
		auto* mod = geode::Mod::get();
		profilerOverlay.store(mod->getSettingValue<bool>("profiler-overlay"), std::memory_order_relaxed);
		profilerCompact.store(mod->getSettingValue<bool>("profiler-compact"), std::memory_order_relaxed);
		gpuRingBuffer.store(mod->getSettingValue<bool>("gpu-ring-buffer"), std::memory_order_relaxed);
		batchFastPath.store(mod->getSettingValue<bool>("batch-fastpath"), std::memory_order_relaxed);
		invisibleCull.store(mod->getSettingValue<bool>("invisible-cull"), std::memory_order_relaxed);
		particleCull.store(mod->getSettingValue<bool>("particle-cull"), std::memory_order_relaxed);
		particleScale.store(
			static_cast<int>(std::clamp<int64_t>(mod->getSettingValue<int64_t>("particle-scale"), 25, 100)),
			std::memory_order_relaxed
		);

		geode::listenForSettingChanges<bool>("profiler-overlay", [](bool v) {
			profilerOverlay.store(v, std::memory_order_relaxed);
		});
		geode::listenForSettingChanges<bool>("profiler-compact", [](bool v) {
			profilerCompact.store(v, std::memory_order_relaxed);
		});
		geode::listenForSettingChanges<bool>("gpu-ring-buffer", [](bool v) {
			gpuRingBuffer.store(v, std::memory_order_relaxed);
		});
		geode::listenForSettingChanges<bool>("batch-fastpath", [](bool v) {
			batchFastPath.store(v, std::memory_order_relaxed);
		});
		geode::listenForSettingChanges<bool>("invisible-cull", [](bool v) {
			invisibleCull.store(v, std::memory_order_relaxed);
		});
		geode::listenForSettingChanges<bool>("particle-cull", [](bool v) {
			particleCull.store(v, std::memory_order_relaxed);
		});
		geode::listenForSettingChanges<int64_t>("particle-scale", [](int64_t v) {
			particleScale.store(static_cast<int>(std::clamp<int64_t>(v, 25, 100)), std::memory_order_relaxed);
		});
	}

	static void setBool(char const* key, std::atomic<bool>& field, bool value) {
		field.store(value, std::memory_order_relaxed);
		geode::Mod::get()->setSettingValue<bool>(key, value);
	}

	static void setParticleScale(int value) {
		int clamped = std::clamp(value, 25, 100);
		particleScale.store(clamped, std::memory_order_relaxed);
		geode::Mod::get()->setSettingValue<int64_t>("particle-scale", static_cast<int64_t>(clamped));
	}

	static void resetDefaults() {
		setBool("profiler-overlay", profilerOverlay, true);
		setBool("profiler-compact", profilerCompact, false);
		setBool("gpu-ring-buffer", gpuRingBuffer, true);
		setBool("batch-fastpath", batchFastPath, true);
		setBool("invisible-cull", invisibleCull, true);
		setBool("particle-cull", particleCull, true);
		setParticleScale(100);
	}
};

} // namespace capybara
