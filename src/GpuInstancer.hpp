#pragma once

#include <Geode/Geode.hpp>
#include <array>
#include <cstddef>
#include <cstdint>

namespace capybara {

class GpuInstancer {
public:
	static GpuInstancer& get();

	void ensureInitialized();
	void beginFrame();
	void endFrame();

	bool isReady() const { return m_ready; }

	// Offloads particle quad expansion & rotation onto GPU Vertex Shader via glDrawArraysInstanced
	bool tryDrawParticles(cocos2d::CCParticleSystemQuad* ps);

private:
	GpuInstancer() = default;
	bool compileProgram();

	struct alignas(16) ParticleInstance {
		float x;
		float y;
		float size;
		float rotRad;
		float r;
		float g;
		float b;
		float a;
	};
	static_assert(sizeof(ParticleInstance) == 32, "ParticleInstance must be tightly packed 32 bytes");

	static constexpr size_t RING_FRAMES = 3;
	static constexpr size_t MAX_INSTANCES_PER_FRAME = 131072; // 4 MB per frame slot, 12 MB total VRAM
	static constexpr size_t SLOT_BYTES = MAX_INSTANCES_PER_FRAME * sizeof(ParticleInstance);
	static constexpr size_t TOTAL_BYTES = RING_FRAMES * SLOT_BYTES;

	bool m_initialized = false;
	bool m_ready = false;
	bool m_persistent = false;

	GLuint m_program = 0;
	GLint m_uMvpLoc = -1;
	GLint m_uTexLoc = -1;
	GLint m_uUvRectLoc = -1;

	GLuint m_vbo = 0;
	uint8_t* m_mappedBase = nullptr;
	size_t m_frameIdx = 0;
	size_t m_slotOffset = 0;
	std::array<void*, RING_FRAMES> m_fences{};
};

} // namespace capybara
