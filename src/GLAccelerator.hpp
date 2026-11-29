#pragma once

#include <Geode/Geode.hpp>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

namespace capybara {

enum class GLBackendMode {
	Uninitialized,
	PersistentRingGL44,
	OrphaningFallback,
	Disabled
};

class GLAccelerator {
public:
	static GLAccelerator& get();

	void ensureInitialized();
	void beginFrame();
	void endFrame();

	bool tryDrawAtlas(cocos2d::CCTextureAtlas* atlas, unsigned int n, unsigned int start);
	void tryOrphanAtlas(cocos2d::CCTextureAtlas* atlas);

	const char* backendName() const;
	std::string const& gpuRenderer() const { return m_gpuRenderer; }
	std::string const& glVersion() const { return m_glVersion; }

private:
	GLAccelerator() = default;

	static constexpr size_t RING_FRAMES = 3;
	static constexpr size_t SLOT_BYTES = 16u * 1024u * 1024u; // 16 MB per frame slot (48 MB total VRAM)
	static constexpr size_t TOTAL_BYTES = RING_FRAMES * SLOT_BYTES;

	GLBackendMode m_mode = GLBackendMode::Uninitialized;

	GLuint m_ringVBO = 0;
	GLuint m_ringVAO = 0;
	uint8_t* m_mappedBase = nullptr;

	size_t m_frameIdx = 0;
	size_t m_slotOffset = 0;
	std::array<void*, RING_FRAMES> m_fences{};

	std::string m_gpuRenderer = "Detecting...";
	std::string m_glVersion = "OpenGL";
};

} // namespace capybara
