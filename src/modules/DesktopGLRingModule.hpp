#pragma once

#include "core/ModuleRegistry.hpp"
#include <Geode/Geode.hpp>
#include <array>
#include <cstdint>
#include <string>

namespace capybara {

enum class GLBackendMode {
	Uninitialized,
	PersistentRingGL44,
	StockGL
};

class DesktopGLRingModule : public IOptimizationModule {
public:
	static DesktopGLRingModule& get();

	char const* id() const override { return "gl44-ring"; }
	char const* displayName() const override { return "Windows GL 4.4 Persistent Ring"; }
	bool isActive() const override { return isPersistentActive(); }

	void onGLReady() override { ensureInitialized(); }
	void onFrameBegin() override { beginFrame(); }
	void onFrameEnd() override { endFrame(); }

	void ensureInitialized();
	void beginFrame();
	void endFrame();

	bool tryDrawAtlas(cocos2d::CCTextureAtlas* atlas, unsigned int n, unsigned int start);
	bool tryDrawParticleQuads(cocos2d::CCParticleSystemQuad* ps);

	bool isPersistentActive() const;
	GLBackendMode mode() const { return m_mode; }
	const char* backendName() const;
	std::string const& gpuRenderer() const { return m_gpuRenderer; }
	std::string const& glVersion() const { return m_glVersion; }

private:
	DesktopGLRingModule() = default;
	bool isDynamicAtlas(cocos2d::CCTextureAtlas* atlas);

	static constexpr size_t RING_FRAMES = 3;
	static constexpr size_t SLOT_BYTES = 16 * 1024 * 1024;
	static constexpr size_t TOTAL_BYTES = RING_FRAMES * SLOT_BYTES;

	GLBackendMode m_mode = GLBackendMode::Uninitialized;
	GLuint m_ringVBO = 0;
	uint8_t* m_mappedBase = nullptr;
	std::array<void*, RING_FRAMES> m_fences{};
	size_t m_frameIdx = 0;
	size_t m_slotOffset = 0;
	uint64_t m_frameCounter = 0;

	struct AtlasTrack {
		uintptr_t ptr = 0;
		uint64_t lastDirtyFrame = 0;
		uint32_t streak = 0;
		uint32_t lastCapacity = 0;
		GLuint lastVboId = 0;
	};
	static constexpr size_t TRACK_SLOTS = 256;
	std::array<AtlasTrack, TRACK_SLOTS> m_atlasTrack{};

	std::string m_gpuRenderer = "Unknown GPU";
	std::string m_glVersion = "OpenGL";
};

} // namespace capybara
