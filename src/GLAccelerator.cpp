#include "GLAccelerator.hpp"
#include "Config.hpp"
#include "HardwareRouter.hpp"
#include "Profiler.hpp"
#include "SimdMath.hpp"
#include "WorkerPool.hpp"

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

bool GLAccelerator::isPersistentActive() const {
	return Settings::useGpuRing() && m_mode == GLBackendMode::PersistentRingGL44 && m_mappedBase != nullptr && m_ringVBO != 0;
}

const char* GLAccelerator::backendName() const {
	switch (m_mode) {
		case GLBackendMode::PersistentRingGL44: return "GL4.4 Ring";
		case GLBackendMode::OrphaningFallback:  return "GL Orphan";
		case GLBackendMode::Disabled:           return "Stock GL";
		default:                                return "Init";
	}
}

void GLAccelerator::setPendingDirtyRange(CCTextureAtlas* atlas, uint32_t minIdx, uint32_t maxIdx) {
	m_pendingAtlas = atlas;
	m_pendingMinIdx = minIdx;
	m_pendingMaxIdx = maxIdx;
}

void GLAccelerator::clearPendingDirtyRange() {
	m_pendingAtlas = nullptr;
	m_pendingMinIdx = 0;
	m_pendingMaxIdx = 0;
}

void GLAccelerator::ensureInitialized() {
	if (m_mode != GLBackendMode::Uninitialized) {
		return;
	}

	HardwareRouter::get().detectGL();
	m_gpuRenderer = HardwareRouter::get().gpuRenderer();
	m_glVersion = HardwareRouter::get().glVersion();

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
	m_frameCounter++;
	clearPendingDirtyRange();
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

bool GLAccelerator::isDynamicAtlas(CCTextureAtlas* atlas, bool& outNativeVboReady) {
	// Static atlases upload ONCE via stock VBO (setting nativeVboReady=true) and stay clean (0 bytes/frame!).
	// Dynamic atlases (dirty 2+ frames within 4 frames) stream through Dirty-Range or Persistent Ring!
	const uintptr_t key = reinterpret_cast<uintptr_t>(atlas);
	const size_t hashIdx = ((key >> 4) ^ (key >> 12)) & (TRACK_SLOTS - 1u);
	auto& entry = m_atlasTrack[hashIdx];

	const GLuint curVboId = atlas->m_pBuffersVBO[0];
	if (entry.ptr == key) {
		if (entry.lastCapacity != atlas->m_uCapacity || entry.lastVboId != curVboId) {
			entry.lastCapacity = atlas->m_uCapacity;
			entry.lastVboId = curVboId;
			entry.streak = 1u;
			entry.nativeVboReady = true;
			entry.lastDirtyFrame = m_frameCounter;
			outNativeVboReady = false;
			return false;
		}
		outNativeVboReady = entry.nativeVboReady;
		if (entry.lastDirtyFrame == m_frameCounter) {
			return entry.streak >= 2u;
		}
		if (m_frameCounter - entry.lastDirtyFrame <= 4u) {
			entry.streak = (entry.streak < 100u) ? (entry.streak + 1u) : 100u;
		} else {
			entry.streak = 1u;
			entry.nativeVboReady = true;
		}
		entry.lastDirtyFrame = m_frameCounter;
		return entry.streak >= 2u;
	}

	entry.ptr = key;
	entry.lastDirtyFrame = m_frameCounter;
	entry.streak = 1u;
	entry.lastCapacity = atlas->m_uCapacity;
	entry.lastVboId = curVboId;
	entry.nativeVboReady = true; // First frame falls through to stock drawNumberOfQuads, which fills native VBO!
	outNativeVboReady = false;
	return false;
}

bool GLAccelerator::tryDrawDirtyRangeNative(
	CCTextureAtlas* atlas,
	unsigned int n,
	unsigned int start,
	uint32_t minIdx,
	uint32_t maxIdx
) {
	if (!Settings::useDirtyRangeUpload() || start != 0) {
		return false;
	}
	if (atlas->m_pBuffersVBO[0] == 0 || atlas->m_pBuffersVBO[1] == 0) {
		return false;
	}
	if (minIdx > maxIdx || maxIdx >= atlas->m_uCapacity || n > 16383u) {
		return false;
	}

	const uint32_t span = (maxIdx - minIdx) + 1u;
	// Only worth surgical sub-upload when < 35% of the batch changed (otherwise full ring stream wins!)
	if (span * 3u >= n) {
		return false;
	}

	constexpr size_t quadSize = sizeof(ccV3F_C4B_T2F_Quad);
	const GLintptr byteOffset = static_cast<GLintptr>(minIdx) * static_cast<GLintptr>(quadSize);
	const GLsizeiptr byteSize = static_cast<GLsizeiptr>(span) * static_cast<GLsizeiptr>(quadSize);

	ccGLEnableVertexAttribs(kCCVertexAttribFlag_PosColorTex);
	ccGLBindTexture2D(atlas->m_pTexture->getName());

	glBindBuffer(GL_ARRAY_BUFFER, atlas->m_pBuffersVBO[0]);
	glBufferSubData(GL_ARRAY_BUFFER, byteOffset, byteSize, atlas->m_pQuads + minIdx);
	atlas->m_bDirty = false;

	constexpr GLsizei stride = static_cast<GLsizei>(sizeof(ccV3F_C4B_T2F));
	glVertexAttribPointer(
		kCCVertexAttrib_Position, 3, GL_FLOAT, GL_FALSE, stride,
		reinterpret_cast<const void*>(offsetof(ccV3F_C4B_T2F, vertices))
	);
	glVertexAttribPointer(
		kCCVertexAttrib_Color, 4, GL_UNSIGNED_BYTE, GL_TRUE, stride,
		reinterpret_cast<const void*>(offsetof(ccV3F_C4B_T2F, colors))
	);
	glVertexAttribPointer(
		kCCVertexAttrib_TexCoords, 2, GL_FLOAT, GL_FALSE, stride,
		reinterpret_cast<const void*>(offsetof(ccV3F_C4B_T2F, texCoords))
	);

	glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, atlas->m_pBuffersVBO[1]);
	glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(n * 6), GL_UNSIGNED_SHORT, nullptr);

	glBindBuffer(GL_ARRAY_BUFFER, 0);
	glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);

	Profiler::get().incDirtyRangeUpload();
	return true;
}

bool GLAccelerator::tryDrawAtlas(CCTextureAtlas* atlas, unsigned int n, unsigned int start) {
	if (!atlas || !atlas->m_bDirty || n < 32 || n > 16383) {
		return false;
	}
	if (!atlas->m_pQuads || !atlas->m_pTexture || atlas->m_pBuffersVBO[1] == 0) {
		return false;
	}
	if (start + n > atlas->m_uCapacity || n > atlas->m_uCapacity) {
		return false;
	}

	bool nativeVboReady = false;
	const bool dynamic = isDynamicAtlas(atlas, nativeVboReady);

	// Fast Path A: Surgical Dirty-Range Upload (uploads ONLY the tiny changed slice [minIdx..maxIdx]!)
	if (nativeVboReady && m_pendingAtlas == atlas && m_pendingMinIdx <= m_pendingMaxIdx) {
		if (tryDrawDirtyRangeNative(atlas, n, start, m_pendingMinIdx, m_pendingMaxIdx)) {
			return true;
		}
	}

	if (!Settings::useGpuRing()) {
		return false;
	}
	ensureInitialized();

	if (m_mode != GLBackendMode::PersistentRingGL44 || !m_mappedBase || m_ringVBO == 0) {
		return false;
	}

	// Let one-shot static atlases populate their native VBO once and clear m_bDirty
	if (!dynamic) {
		return false;
	}

	// Fast Path B: Full Persistent Mapped VRAM Ring + Multi-Threaded AVX2 non-temporal streaming
	constexpr size_t quadSize = sizeof(ccV3F_C4B_T2F_Quad);
	const size_t bytesNeeded = static_cast<size_t>(n) * quadSize;

	const size_t alignedOffset = (m_slotOffset + 63u) & ~63u;
	if (alignedOffset + bytesNeeded > SLOT_BYTES) {
		return false;
	}

	// Since we bypassed native VBO, mark nativeVboReady=false so we don't try partial sub-updates on stale VBO later
	const uintptr_t key = reinterpret_cast<uintptr_t>(atlas);
	m_atlasTrack[((key >> 4) ^ (key >> 12)) & (TRACK_SLOTS - 1u)].nativeVboReady = false;

	const size_t globalByteOffset = m_frameIdx * SLOT_BYTES + alignedOffset;
	uint8_t* dstBase = m_mappedBase + globalByteOffset;
	auto const* srcBase = reinterpret_cast<uint8_t const*>(atlas->m_pQuads + start);

	if (n >= 1024u && Settings::useCpuMultiThread()) {
		WorkerPool::get().parallelFor(n, 512u, [&](size_t begin, size_t end, uint32_t) {
			const size_t byteOff = begin * quadSize;
			const size_t byteLen = (end - begin) * quadSize;
			SimdMath::fastCopyQuads(dstBase + byteOff, srcBase + byteOff, byteLen);
		});
	} else {
		SimdMath::fastCopyQuads(dstBase, srcBase, bytesNeeded);
	}
	m_slotOffset = alignedOffset + bytesNeeded;

	// GD on Windows runs with CC_TEXTURE_ATLAS_USE_VAO == 0 (default VAO 0).
	// Always sync Cocos2d-x vertex attrib flags and unbind BOTH VBO and EBO after drawing!
	ccGLEnableVertexAttribs(kCCVertexAttribFlag_PosColorTex);
	ccGLBindTexture2D(atlas->m_pTexture->getName());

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

	glBindBuffer(GL_ARRAY_BUFFER, 0);
	glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);

	Profiler::get().incGpuRingUpload();
	return true;
}

bool GLAccelerator::tryDrawParticleQuads(CCParticleSystemQuad* ps) {
	if (!isPersistentActive() || !ps) {
		return false;
	}
	if (ps->m_pBatchNode != nullptr || !ps->m_pQuads || !ps->m_pTexture || !ps->m_pShaderProgram) {
		return false;
	}
	const unsigned int count = ps->m_uParticleIdx;
	if (count == 0 || count > 16383u || ps->m_pBuffersVBO[1] == 0) {
		return false;
	}

	constexpr size_t quadSize = sizeof(ccV3F_C4B_T2F_Quad);
	const size_t bytesNeeded = static_cast<size_t>(count) * quadSize;
	const size_t alignedOffset = (m_slotOffset + 63u) & ~63u;
	if (alignedOffset + bytesNeeded > SLOT_BYTES) {
		return false;
	}

	const size_t globalByteOffset = m_frameIdx * SLOT_BYTES + alignedOffset;
	SimdMath::fastCopyQuads(m_mappedBase + globalByteOffset, ps->m_pQuads, bytesNeeded);
	m_slotOffset = alignedOffset + bytesNeeded;

	ccGLEnable(ps->m_eGLServerState);
	ps->m_pShaderProgram->use();
	ps->m_pShaderProgram->setUniformsForBuiltins();

	ccGLBindTexture2D(ps->m_pTexture->getName());
	ccGLBlendFunc(ps->m_tBlendFunc.src, ps->m_tBlendFunc.dst);
	ccGLEnableVertexAttribs(kCCVertexAttribFlag_PosColorTex);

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

	glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ps->m_pBuffersVBO[1]);
	glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(count * 6), GL_UNSIGNED_SHORT, nullptr);

	glBindBuffer(GL_ARRAY_BUFFER, 0);
	glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);

	Profiler::get().incGpuRingUpload();
	return true;
}

void GLAccelerator::tryOrphanAtlas(CCTextureAtlas* atlas) {
#ifdef GEODE_IS_ANDROID
	// Never re-allocate large VBOs via glBufferData(nullptr) on mobile tiled GPUs (Adreno/Mali):
	// it causes ~300+ MB/s ION/DMA allocations and severe driver stalls! Use Dirty-Range SubData instead.
	(void)atlas;
	return;
#else
	if (!Settings::useGpuRing()) {
		return;
	}
	ensureInitialized();

	if (m_mode != GLBackendMode::OrphaningFallback || !atlas || !atlas->m_bDirty) {
		return;
	}
	if (atlas->m_pBuffersVBO[0] == 0 || atlas->m_uCapacity < 32) {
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
#endif
}

} // namespace capybara
