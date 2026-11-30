#pragma once

#include <Geode/Geode.hpp>
#include <array>
#include <cstdint>
#include <string>

namespace capybara {

enum class GLBackendMode {
	Uninitialized,
	PersistentRingGL44, // Windows GL 4.4 triple-buffered persistent mapped VRAM ring
	StockGL             // Android GLES / older GL: untouched native path (zero driver stalls!)
};

class GLAccelerator {
public:
	static GLAccelerator& get();

	void ensureInitialized();
	void beginFrame();
	void endFrame();

	// Windows GL 4.4 Persistent Ring fast-paths (strict no-op returning false on Android)
	bool tryDrawAtlas(cocos2d::CCTextureAtlas* atlas, unsigned int n, unsigned int start);
	bool tryDrawParticleQuads(cocos2d::CCParticleSystemQuad* ps);

	bool isPersistentActive() const;
	GLBackendMode mode() const { return m_mode; }
	const char* backendName() const;
	std::string const& gpuRenderer() const { return m_gpuRenderer; }
	std::string const& glVersion() const { return m_glVersion; }

private:
	GLAccelerator() = default;
	bool isDynamicAtlas(cocos2d::CCTextureAtlas* atlas);

	static constexpr size_t RING_FRAMES = 3;
	static constexpr size_t SLOT_BYTES = 16 * 1024 * 1024; // 16 MB per frame slot (48 MB total)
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
