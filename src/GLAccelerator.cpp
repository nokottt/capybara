#include "GLAccelerator.hpp"
#include "Config.hpp"
#include "Profiler.hpp"

#include <cstring>

using namespace geode::prelude;

#ifdef GEODE_IS_WINDOWS
#ifndef GL_MAP_WRITE_BIT
#define GL_MAP_WRITE_BIT 0x0002
#endif
#ifndef GL_MAP_PERSISTENT_BIT
#define GL_MAP_PERSISTENT_BIT 0x0040
#endif
#ifndef GL_MAP_COHERENT_BIT
#define GL_MAP_COHERENT_BIT 0x0080
#endif
#ifndef GL_SYNC_GPU_COMMANDS_COMPLETE
#define GL_SYNC_GPU_COMMANDS_COMPLETE 0x9117
#endif
#ifndef GL_SYNC_FLUSH_COMMANDS_BIT
#define GL_SYNC_FLUSH_COMMANDS_BIT 0x00000001
#endif
#ifndef GL_ALREADY_SIGNALED
#define GL_ALREADY_SIGNALED 0x911A
#endif
#ifndef GL_CONDITION_SATISFIED
#define GL_CONDITION_SATISFIED 0x911C
#endif

namespace {
using PFN_glBufferStorage = void (APIENTRY*)(GLenum target, GLsizeiptr size, const void* data, GLbitfield flags);
using PFN_glMapBufferRange = void* (APIENTRY*)(GLenum target, GLintptr offset, GLsizeiptr length, GLbitfield access);
using PFN_glFenceSync = void* (APIENTRY*)(GLenum condition, GLbitfield flags);
using PFN_glClientWaitSync = GLenum (APIENTRY*)(void* sync, GLbitfield flags, uint64_t timeout);
using PFN_glDeleteSync = void (APIENTRY*)(void* sync);

PFN_glBufferStorage fnBufferStorage = nullptr;
PFN_glMapBufferRange fnMapBufferRange = nullptr;
PFN_glFenceSync fnFenceSync = nullptr;
PFN_glClientWaitSync fnClientWaitSync = nullptr;
PFN_glDeleteSync fnDeleteSync = nullptr;

template <typename T>
T loadGLProc(const char* name) {
	return reinterpret_cast<T>(wglGetProcAddress(name));
}
} // namespace
#endif

namespace capybara {

GLAccelerator& GLAccelerator::get() {
	static GLAccelerator instance;
	return instance;
}

const char* GLAccelerator::backendName() const {
	switch (m_mode) {
		case GLBackendMode::PersistentRingGL44: return "GL4.4 Ring";
		case GLBackendMode::OrphaningFallback:  return "GL Orphan";
		case GLBackendMode::Disabled:           return "Stock GL";
		default:                                return "Init";
	}
}

void GLAccelerator::ensureInitialized() {
	if (m_mode != GLBackendMode::Uninitialized) {
		return;
	}

	if (auto* r = reinterpret_cast<const char*>(glGetString(GL_RENDERER))) {
		m_gpuRenderer = r;
	}
	if (auto* v = reinterpret_cast<const char*>(glGetString(GL_VERSION))) {
		m_glVersion = v;
	}

#ifdef GEODE_IS_WINDOWS
	fnBufferStorage = loadGLProc<PFN_glBufferStorage>("glBufferStorage");
	if (!fnBufferStorage) {
		fnBufferStorage = loadGLProc<PFN_glBufferStorage>("glBufferStorageARB");
	}
	fnMapBufferRange = loadGLProc<PFN_glMapBufferRange>("glMapBufferRange");
	fnFenceSync = loadGLProc<PFN_glFenceSync>("glFenceSync");
	fnClientWaitSync = loadGLProc<PFN_glClientWaitSync>("glClientWaitSync");
	fnDeleteSync = loadGLProc<PFN_glDeleteSync>("glDeleteSync");

	if (fnBufferStorage && fnMapBufferRange && fnFenceSync && fnClientWaitSync && fnDeleteSync) {
		while (glGetError() != GL_NO_ERROR) {}

		glGenBuffers(1, &m_ringVBO);
		if (m_ringVBO != 0) {
			glBindBuffer(GL_ARRAY_BUFFER, m_ringVBO);
			const GLbitfield flags = GL_MAP_WRITE_BIT | GL_MAP_PERSISTENT_BIT | GL_MAP_COHERENT_BIT;
			fnBufferStorage(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(TOTAL_BYTES), nullptr, flags);
			if (glGetError() == GL_NO_ERROR) {
				void* ptr = fnMapBufferRange(GL_ARRAY_BUFFER, 0, static_cast<GLsizeiptr>(TOTAL_BYTES), flags);
				if (ptr != nullptr && glGetError() == GL_NO_ERROR) {
					m_mappedBase = static_cast<uint8_t*>(ptr);

					glGenVertexArrays(1, &m_ringVAO);
					ccGLBindVAO(m_ringVAO);
					glBindBuffer(GL_ARRAY_BUFFER, m_ringVBO);
					glEnableVertexAttribArray(kCCVertexAttrib_Position);
					glEnableVertexAttribArray(kCCVertexAttrib_Color);
					glEnableVertexAttribArray(kCCVertexAttrib_TexCoords);
					ccGLBindVAO(0);
					glBindBuffer(GL_ARRAY_BUFFER, 0);

					m_mode = GLBackendMode::PersistentRingGL44;
					log::info("[Capybara] GPU: {} | GL: {} | Persistent Ring ({} MB VRAM)", m_gpuRenderer, m_glVersion, TOTAL_BYTES / (1024 * 1024));
					return;
				}
			}
			glBindBuffer(GL_ARRAY_BUFFER, 0);
			glDeleteBuffers(1, &m_ringVBO);
			m_ringVBO = 0;
		}
	}

	m_mode = GLBackendMode::OrphaningFallback;
	log::info("[Capybara] GPU: {} | GL: {} | Universal Buffer Orphaning fallback", m_gpuRenderer, m_glVersion);
#else
	m_mode = GLBackendMode::OrphaningFallback;
#endif
}

void GLAccelerator::beginFrame() {
	if (m_mode != GLBackendMode::PersistentRingGL44) {
		return;
	}

	m_frameIdx = (m_frameIdx + 1) % RING_FRAMES;
	m_slotOffset = 0;

#ifdef GEODE_IS_WINDOWS
	void* fence = m_fences[m_frameIdx];
	if (fence != nullptr) {
		GLenum res = fnClientWaitSync(fence, 0, 0);
		if (res != GL_ALREADY_SIGNALED && res != GL_CONDITION_SATISFIED) {
			fnClientWaitSync(fence, GL_SYNC_FLUSH_COMMANDS_BIT, 50'000'000ull);
		}
		fnDeleteSync(fence);
		m_fences[m_frameIdx] = nullptr;
	}
#endif
}

void GLAccelerator::endFrame() {
	if (m_mode != GLBackendMode::PersistentRingGL44) {
		return;
	}

#ifdef GEODE_IS_WINDOWS
	if (m_fences[m_frameIdx] != nullptr) {
		fnDeleteSync(m_fences[m_frameIdx]);
	}
	m_fences[m_frameIdx] = fnFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
#endif
}

bool GLAccelerator::tryDrawAtlas(CCTextureAtlas* atlas, unsigned int n, unsigned int start) {
	if (!Settings::gpuRingBuffer.load(std::memory_order_relaxed)) {
		return false;
	}
	ensureInitialized();

	if (m_mode != GLBackendMode::PersistentRingGL44 || !m_mappedBase || m_ringVAO == 0) {
		return false;
	}

	if (!atlas || !atlas->m_bDirty || n < 16) {
		return false;
	}
	if (!atlas->m_pQuads || !atlas->m_pTexture || atlas->m_pBuffersVBO[1] == 0) {
		return false;
	}
	if (start + n > atlas->m_uCapacity || n > atlas->m_uCapacity) {
		return false;
	}

	constexpr size_t quadSize = sizeof(ccV3F_C4B_T2F_Quad);
	const size_t bytesNeeded = static_cast<size_t>(n) * quadSize;

	const size_t alignedOffset = (m_slotOffset + 63u) & ~63u;
	if (alignedOffset + bytesNeeded > SLOT_BYTES) {
		return false;
	}

	const size_t globalByteOffset = m_frameIdx * SLOT_BYTES + alignedOffset;
	std::memcpy(m_mappedBase + globalByteOffset, atlas->m_pQuads + start, bytesNeeded);
	m_slotOffset = alignedOffset + bytesNeeded;

	ccGLBindTexture2D(atlas->m_pTexture->getName());
	ccGLBindVAO(m_ringVAO);

	glBindBuffer(GL_ARRAY_BUFFER, m_ringVBO);
	constexpr GLsizei stride = static_cast<GLsizei>(sizeof(ccV3F_C4B_T2F));
	const auto basePtr = static_cast<uintptr_t>(globalByteOffset);

	glVertexAttribPointer(
		kCCVertexAttrib_Position, 3, GL_FLOAT, GL_FALSE, stride,
		reinterpret_cast<const void*>(basePtr + offsetof(ccV3F_C4B_T2F, vertices))
	);
	glVertexAttribPointer(
		kCCVertexAttrib_Color, 4, GL_UNSIGNED_BYTE, GL_TRUE, stride,
		reinterpret_cast<const void*>(basePtr + offsetof(ccV3F_C4B_T2F, colors))
	);
	glVertexAttribPointer(
		kCCVertexAttrib_TexCoords, 2, GL_FLOAT, GL_FALSE, stride,
		reinterpret_cast<const void*>(basePtr + offsetof(ccV3F_C4B_T2F, texCoords))
	);

	glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, atlas->m_pBuffersVBO[1]);
	glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(n * 6), GL_UNSIGNED_SHORT, nullptr);

	ccGLBindVAO(0);

	Profiler::get().incGpuRingUpload();
	return true;
}

void GLAccelerator::tryOrphanAtlas(CCTextureAtlas* atlas) {
	if (!Settings::gpuRingBuffer.load(std::memory_order_relaxed)) {
		return;
	}
	ensureInitialized();

	if (m_mode != GLBackendMode::OrphaningFallback || !atlas || !atlas->m_bDirty) {
		return;
	}
	if (atlas->m_pBuffersVBO[0] == 0 || atlas->m_uCapacity < 16) {
		return;
	}

	glBindBuffer(GL_ARRAY_BUFFER, atlas->m_pBuffersVBO[0]);
	glBufferData(
		GL_ARRAY_BUFFER,
		static_cast<GLsizeiptr>(sizeof(ccV3F_C4B_T2F_Quad) * (atlas->m_uCapacity + 1)),
		nullptr,
		GL_STREAM_DRAW
	);
	glBindBuffer(GL_ARRAY_BUFFER, 0);
	Profiler::get().incGpuOrphanUpload();
}

} // namespace capybara
