#include "modules/DesktopGLRingModule.hpp"
#include "core/Config.hpp"
#include "core/HardwareInfo.hpp"
#include "core/SimdMath.hpp"
#include "modules/FsrScalerModule.hpp"
#include "telemetry/Profiler.hpp"

#include <Geode/modify/CCTextureAtlas.hpp>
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

DesktopGLRingModule& DesktopGLRingModule::get() {
	static DesktopGLRingModule instance;
	return instance;
}

bool DesktopGLRingModule::isPersistentActive() const {
#ifdef GEODE_IS_WINDOWS
	return Settings::useGpuRing() && m_mode == GLBackendMode::PersistentRingGL44 && m_mappedBase != nullptr && m_ringVBO != 0;
#else
	return false;
#endif
}

const char* DesktopGLRingModule::backendName() const {
	switch (m_mode) {
		case GLBackendMode::PersistentRingGL44: return "GL4.4 Ring";
		case GLBackendMode::StockGL:            return "Native GL";
		default:                                return "Init";
	}
}

void DesktopGLRingModule::ensureInitialized() {
	if (m_mode != GLBackendMode::Uninitialized) return;

	HardwareInfo::get().detectGL();
	m_gpuRenderer = HardwareInfo::get().gpuRenderer();
	m_glVersion = HardwareInfo::get().glVersion();

#ifdef GEODE_IS_WINDOWS
	fnBufferStorage = loadGLProc<PFN_glBufferStorage>("glBufferStorage");
	if (!fnBufferStorage) fnBufferStorage = loadGLProc<PFN_glBufferStorage>("glBufferStorageARB");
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
					log::info("[Capybara] DesktopGLRingModule ready ({} MB VRAM)", TOTAL_BYTES / (1024 * 1024));
					return;
				}
			}
			glBindBuffer(GL_ARRAY_BUFFER, 0);
			glDeleteBuffers(1, &m_ringVBO);
			m_ringVBO = 0;
		}
	}
#endif

	m_mode = GLBackendMode::StockGL;
}

void DesktopGLRingModule::beginFrame() {
	m_frameCounter++;
#ifdef GEODE_IS_WINDOWS
	if (m_mode != GLBackendMode::PersistentRingGL44) return;
	m_frameIdx = (m_frameIdx + 1) % RING_FRAMES;
	m_slotOffset = 0;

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

void DesktopGLRingModule::endFrame() {
#ifdef GEODE_IS_WINDOWS
	if (m_mode != GLBackendMode::PersistentRingGL44) return;
	if (m_fences[m_frameIdx] != nullptr) fnDeleteSync(m_fences[m_frameIdx]);
	m_fences[m_frameIdx] = fnFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
#endif
}

bool DesktopGLRingModule::isDynamicAtlas(CCTextureAtlas* atlas) {
	const uintptr_t key = reinterpret_cast<uintptr_t>(atlas);
	const size_t hashIdx = ((key >> 4) ^ (key >> 12)) & (TRACK_SLOTS - 1u);
	auto& entry = m_atlasTrack[hashIdx];

	const GLuint curVboId = atlas->m_pBuffersVBO[0];
	if (entry.ptr == key) {
		if (entry.lastCapacity != atlas->m_uCapacity || entry.lastVboId != curVboId) {
			entry.lastCapacity = atlas->m_uCapacity;
			entry.lastVboId = curVboId;
			entry.streak = 1u;
			entry.lastDirtyFrame = m_frameCounter;
			return false;
		}
		if (entry.lastDirtyFrame == m_frameCounter) return entry.streak >= 2u;
		if (m_frameCounter - entry.lastDirtyFrame <= 4u) {
			entry.streak = (entry.streak < 100u) ? (entry.streak + 1u) : 100u;
		} else {
			entry.streak = 1u;
		}
		entry.lastDirtyFrame = m_frameCounter;
		return entry.streak >= 2u;
	}

	entry.ptr = key;
	entry.lastDirtyFrame = m_frameCounter;
	entry.streak = 1u;
	entry.lastCapacity = atlas->m_uCapacity;
	entry.lastVboId = curVboId;
	return false;
}

bool DesktopGLRingModule::tryDrawAtlas(CCTextureAtlas* atlas, unsigned int n, unsigned int start) {
#ifdef GEODE_IS_WINDOWS
	if (!Settings::useGpuRing() || !atlas || !atlas->m_bDirty || n < 32 || n > 16383) return false;
	ensureInitialized();
	if (m_mode != GLBackendMode::PersistentRingGL44 || !m_mappedBase || m_ringVBO == 0) return false;
	if (!atlas->m_pQuads || !atlas->m_pTexture || atlas->m_pBuffersVBO[1] == 0) return false;
	if (start + n > atlas->m_uCapacity || n > atlas->m_uCapacity) return false;
	if (!isDynamicAtlas(atlas)) return false;

	constexpr size_t quadSize = sizeof(ccV3F_C4B_T2F_Quad);
	const size_t bytesNeeded = static_cast<size_t>(n) * quadSize;
	const size_t alignedOffset = (m_slotOffset + 63u) & ~63u;
	if (alignedOffset + bytesNeeded > SLOT_BYTES) return false;

	const size_t globalByteOffset = m_frameIdx * SLOT_BYTES + alignedOffset;
	SimdMath::fastCopyQuads(m_mappedBase + globalByteOffset, atlas->m_pQuads + start, bytesNeeded);
	m_slotOffset = alignedOffset + bytesNeeded;

	ccGLEnableVertexAttribs(kCCVertexAttribFlag_PosColorTex);
	ccGLBindTexture2D(atlas->m_pTexture->getName());

	glBindBuffer(GL_ARRAY_BUFFER, m_ringVBO);
	constexpr GLsizei stride = static_cast<GLsizei>(sizeof(ccV3F_C4B_T2F));
	const auto basePtr = static_cast<uintptr_t>(globalByteOffset);

	glVertexAttribPointer(kCCVertexAttrib_Position, 3, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<const void*>(basePtr + offsetof(ccV3F_C4B_T2F, vertices)));
	glVertexAttribPointer(kCCVertexAttrib_Color, 4, GL_UNSIGNED_BYTE, GL_TRUE, stride, reinterpret_cast<const void*>(basePtr + offsetof(ccV3F_C4B_T2F, colors)));
	glVertexAttribPointer(kCCVertexAttrib_TexCoords, 2, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<const void*>(basePtr + offsetof(ccV3F_C4B_T2F, texCoords)));

	glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, atlas->m_pBuffersVBO[1]);
	glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(n * 6), GL_UNSIGNED_SHORT, nullptr);

	glBindBuffer(GL_ARRAY_BUFFER, 0);
	glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);

	Profiler::get().incGpuRingUpload();
	return true;
#else
	(void)atlas; (void)n; (void)start;
	return false;
#endif
}

bool DesktopGLRingModule::tryDrawParticleQuads(CCParticleSystemQuad* ps) {
#ifdef GEODE_IS_WINDOWS
	if (!isPersistentActive() || !ps) return false;
	if (ps->m_pBatchNode != nullptr || !ps->m_pQuads || !ps->m_pTexture || !ps->m_pShaderProgram) return false;
	const unsigned int count = ps->m_uParticleIdx;
	if (count == 0 || count > 16383u || ps->m_pBuffersVBO[1] == 0) return false;

	constexpr size_t quadSize = sizeof(ccV3F_C4B_T2F_Quad);
	const size_t bytesNeeded = static_cast<size_t>(count) * quadSize;
	const size_t alignedOffset = (m_slotOffset + 63u) & ~63u;
	if (alignedOffset + bytesNeeded > SLOT_BYTES) return false;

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

	glVertexAttribPointer(kCCVertexAttrib_Position, 3, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<const void*>(basePtr + offsetof(ccV3F_C4B_T2F, vertices)));
	glVertexAttribPointer(kCCVertexAttrib_Color, 4, GL_UNSIGNED_BYTE, GL_TRUE, stride, reinterpret_cast<const void*>(basePtr + offsetof(ccV3F_C4B_T2F, colors)));
	glVertexAttribPointer(kCCVertexAttrib_TexCoords, 2, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<const void*>(basePtr + offsetof(ccV3F_C4B_T2F, texCoords)));

	glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ps->m_pBuffersVBO[1]);
	glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(count * 6), GL_UNSIGNED_SHORT, nullptr);

	glBindBuffer(GL_ARRAY_BUFFER, 0);
	glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);

	Profiler::get().incGpuRingUpload();
	return true;
#else
	(void)ps;
	return false;
#endif
}

} // namespace capybara

class $modify(CapybaraTextureAtlas, CCTextureAtlas) {
	void drawNumberOfQuads(unsigned int n, unsigned int start) {
		if (n == 0) return;
		capybara::Profiler::get().incDrawCall(n);

		if (m_pTexture) {
			ccGLBindTexture2D(m_pTexture->getName());
			capybara::FsrScalerModule::get().applyAnisotropy(m_pTexture->getName());
		}

#ifdef GEODE_IS_WINDOWS
		if (capybara::DesktopGLRingModule::get().tryDrawAtlas(this, n, start)) {
			return;
		}
#endif

		CCTextureAtlas::drawNumberOfQuads(n, start);
	}
};
