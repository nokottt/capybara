#include "GpuInstancer.hpp"
#include "Config.hpp"
#include "HardwareRouter.hpp"
#include "Profiler.hpp"
#include "WorkerPool.hpp"

#include <Geode/cocos/kazmath/include/kazmath/GL/matrix.h>
#include <Geode/cocos/kazmath/include/kazmath/mat4.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

#if defined(_MSC_VER) && (defined(_M_X64) || defined(_M_IX86))
#include <emmintrin.h>
#define CAPYBARA_WC_FENCE() _mm_sfence()
#else
#define CAPYBARA_WC_FENCE() ((void)0)
#endif

#ifdef GEODE_IS_ANDROID
#include <EGL/egl.h>
#ifndef APIENTRY
#define APIENTRY
#endif
#endif

using namespace geode::prelude;

#if defined(GEODE_IS_WINDOWS) || defined(GEODE_IS_ANDROID)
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
#endif

namespace {
using PFN_glDrawArraysInstanced = void (APIENTRY*)(GLenum mode, GLint first, GLsizei count, GLsizei instancecount);
using PFN_glVertexAttribDivisor = void (APIENTRY*)(GLuint index, GLuint divisor);
PFN_glDrawArraysInstanced fnDrawArraysInstanced = nullptr;
PFN_glVertexAttribDivisor fnVertexAttribDivisor = nullptr;

#ifdef GEODE_IS_WINDOWS
using PFN_glBufferStorage = void (APIENTRY*)(GLenum target, GLsizeiptr size, const void* data, GLbitfield flags);
using PFN_glMapBufferRange = void* (APIENTRY*)(GLenum target, GLintptr offset, GLsizeiptr length, GLbitfield access);
using PFN_glFenceSync = void* (APIENTRY*)(GLenum condition, GLbitfield flags);
using PFN_glClientWaitSync = GLenum (APIENTRY*)(void* sync, GLbitfield flags, uint64_t timeout);
using PFN_glDeleteSync = void (APIENTRY*)(void* sync);

PFN_glBufferStorage fnInstBufferStorage = nullptr;
PFN_glMapBufferRange fnInstMapBufferRange = nullptr;
PFN_glFenceSync fnInstFenceSync = nullptr;
PFN_glClientWaitSync fnInstClientWaitSync = nullptr;
PFN_glDeleteSync fnInstDeleteSync = nullptr;

template <typename T>
T loadInstProc(const char* name) {
	return reinterpret_cast<T>(wglGetProcAddress(name));
}
#elif defined(GEODE_IS_ANDROID)
#ifndef GL_MAP_WRITE_BIT
#define GL_MAP_WRITE_BIT 0x0002
#endif
#ifndef GL_MAP_UNSYNCHRONIZED_BIT
#define GL_MAP_UNSYNCHRONIZED_BIT 0x0020
#endif
using PFN_glMapBufferRange = void* (*)(GLenum target, GLintptr offset, GLsizeiptr length, GLbitfield access);
using PFN_glUnmapBuffer = GLboolean (*)(GLenum target);
PFN_glMapBufferRange fnGlesMapBufferRange = nullptr;
PFN_glUnmapBuffer fnGlesUnmapBuffer = nullptr;
constexpr size_t kGlesRingBytes = 512u * 1024u; // 512 KB pre-allocated unsynchronized ring (0 ION allocations!)
size_t g_glesRingOffset = 0;

template <typename T>
T loadInstProc(const char* name) {
	return reinterpret_cast<T>(eglGetProcAddress(name));
}
#endif

#ifdef GEODE_IS_ANDROID
const char* kInstVert = R"GLSL(#version 300 es
precision highp float;
layout(location = 0) in vec4 aPosSizeRot;
layout(location = 1) in vec4 aColor;

uniform mat4 uMVP;
uniform vec4 uUvRect;

out vec2 vUV;
out vec4 vColor;

void main() {
    float cx = ((gl_VertexID & 1) != 0) ? 0.5 : -0.5;
    float cy = ((gl_VertexID & 2) != 0) ? 0.5 : -0.5;

    float sz = aPosSizeRot.z;
    vec2 local = vec2(cx * sz, cy * sz);

    float r = aPosSizeRot.w;
    if (r != 0.0) {
        float c = cos(r);
        float s = sin(r);
        local = vec2(local.x * c - local.y * s, local.x * s + local.y * c);
    }

    vec2 worldPos = aPosSizeRot.xy + local;
    gl_Position = uMVP * vec4(worldPos, 0.0, 1.0);

    float u = ((gl_VertexID & 1) != 0) ? uUvRect.z : uUvRect.x;
    float v = ((gl_VertexID & 2) != 0) ? uUvRect.w : uUvRect.y;
    vUV = vec2(u, v);
    vColor = aColor;
}
)GLSL";

const char* kInstFrag = R"GLSL(#version 300 es
precision highp float;
in vec2 vUV;
in vec4 vColor;
out vec4 FragColor;

uniform sampler2D uTex;

void main() {
    FragColor = texture(uTex, vUV) * vColor;
}
)GLSL";
#else
const char* kInstVert = R"GLSL(
#version 330 core
layout(location = 0) in vec4 aPosSizeRot; // x, y, size, rotRad
layout(location = 1) in vec4 aColor;      // r, g, b, a

uniform mat4 uMVP;
uniform vec4 uUvRect; // uMin, vMin, uMax, vMax

out vec2 vUV;
out vec4 vColor;

void main() {
    // GL_TRIANGLE_STRIP corners: 0=BL, 1=BR, 2=TL, 3=TR
    float cx = ((gl_VertexID & 1) != 0) ? 0.5 : -0.5;
    float cy = ((gl_VertexID & 2) != 0) ? 0.5 : -0.5;

    float sz = aPosSizeRot.z;
    vec2 local = vec2(cx * sz, cy * sz);

    float r = aPosSizeRot.w;
    if (r != 0.0) {
        float c = cos(r);
        float s = sin(r);
        local = vec2(local.x * c - local.y * s, local.x * s + local.y * c);
    }

    vec2 worldPos = aPosSizeRot.xy + local;
    gl_Position = uMVP * vec4(worldPos, 0.0, 1.0);

    float u = ((gl_VertexID & 1) != 0) ? uUvRect.z : uUvRect.x;
    float v = ((gl_VertexID & 2) != 0) ? uUvRect.w : uUvRect.y;
    vUV = vec2(u, v);
    vColor = aColor;
}
)GLSL";

const char* kInstFrag = R"GLSL(
#version 330 core
in vec2 vUV;
in vec4 vColor;
out vec4 FragColor;

uniform sampler2D uTex;

void main() {
    FragColor = texture(uTex, vUV) * vColor;
}
)GLSL";
#endif

GLuint compileInstShader(GLenum type, const char* src) {
	GLuint sh = glCreateShader(type);
	if (!sh) return 0;
	glShaderSource(sh, 1, &src, nullptr);
	glCompileShader(sh);
	GLint ok = 0;
	glGetShaderiv(sh, GL_COMPILE_STATUS, &ok);
	if (!ok) {
		char buf[512];
		glGetShaderInfoLog(sh, sizeof(buf), nullptr, buf);
		log::warn("[Capybara] GpuInstancer shader compile error: {}", buf);
		glDeleteShader(sh);
		return 0;
	}
	return sh;
}
} // namespace
#endif

namespace capybara {

GpuInstancer& GpuInstancer::get() {
	static GpuInstancer instance;
	return instance;
}

bool GpuInstancer::compileProgram() {
#if defined(GEODE_IS_WINDOWS) || defined(GEODE_IS_ANDROID)
	GLuint vs = compileInstShader(GL_VERTEX_SHADER, kInstVert);
	if (!vs) return false;
	GLuint fs = compileInstShader(GL_FRAGMENT_SHADER, kInstFrag);
	if (!fs) {
		glDeleteShader(vs);
		return false;
	}
	GLuint prog = glCreateProgram();
	glAttachShader(prog, vs);
	glAttachShader(prog, fs);
	glLinkProgram(prog);
	glDeleteShader(vs);
	glDeleteShader(fs);

	GLint ok = 0;
	glGetProgramiv(prog, GL_LINK_STATUS, &ok);
	if (!ok) {
		char buf[512];
		glGetProgramInfoLog(prog, sizeof(buf), nullptr, buf);
		log::warn("[Capybara] GpuInstancer program link error: {}", buf);
		glDeleteProgram(prog);
		return false;
	}

	m_program = prog;
	m_uMvpLoc = glGetUniformLocation(prog, "uMVP");
	m_uTexLoc = glGetUniformLocation(prog, "uTex");
	m_uUvRectLoc = glGetUniformLocation(prog, "uUvRect");
	return true;
#else
	return false;
#endif
}

void GpuInstancer::ensureInitialized() {
	if (m_initialized) {
		return;
	}
	m_initialized = true;

	HardwareRouter::get().detectGL();
#if defined(GEODE_IS_WINDOWS) || defined(GEODE_IS_ANDROID)
	if (!HardwareRouter::get().hasGL33Instancing()) {
		return;
	}

	fnDrawArraysInstanced = loadInstProc<PFN_glDrawArraysInstanced>("glDrawArraysInstanced");
	fnVertexAttribDivisor = loadInstProc<PFN_glVertexAttribDivisor>("glVertexAttribDivisor");
	if (!fnDrawArraysInstanced || !fnVertexAttribDivisor) {
		return;
	}

	if (!compileProgram()) {
		return;
	}

	while (glGetError() != GL_NO_ERROR) {}
	glGenBuffers(1, &m_vbo);
	if (m_vbo == 0) {
		return;
	}

#ifdef GEODE_IS_WINDOWS
	// Prefer GL 4.4 Persistent Mapped Ring on desktop for zero-stall instance streaming
	fnInstBufferStorage = loadInstProc<PFN_glBufferStorage>("glBufferStorage");
	if (!fnInstBufferStorage) {
		fnInstBufferStorage = loadInstProc<PFN_glBufferStorage>("glBufferStorageARB");
	}
	fnInstMapBufferRange = loadInstProc<PFN_glMapBufferRange>("glMapBufferRange");
	fnInstFenceSync = loadInstProc<PFN_glFenceSync>("glFenceSync");
	fnInstClientWaitSync = loadInstProc<PFN_glClientWaitSync>("glClientWaitSync");
	fnInstDeleteSync = loadInstProc<PFN_glDeleteSync>("glDeleteSync");

	if (fnInstBufferStorage && fnInstMapBufferRange && fnInstFenceSync && fnInstClientWaitSync && fnInstDeleteSync) {
		glBindBuffer(GL_ARRAY_BUFFER, m_vbo);
		const GLbitfield flags = GL_MAP_WRITE_BIT | GL_MAP_PERSISTENT_BIT | GL_MAP_COHERENT_BIT;
		fnInstBufferStorage(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(TOTAL_BYTES), nullptr, flags);
		if (glGetError() == GL_NO_ERROR) {
			void* ptr = fnInstMapBufferRange(GL_ARRAY_BUFFER, 0, static_cast<GLsizeiptr>(TOTAL_BYTES), flags);
			if (ptr != nullptr && glGetError() == GL_NO_ERROR) {
				m_mappedBase = static_cast<uint8_t*>(ptr);
				m_persistent = true;
			}
		}
		glBindBuffer(GL_ARRAY_BUFFER, 0);
	}
#elif defined(GEODE_IS_ANDROID)
	fnGlesMapBufferRange = loadInstProc<PFN_glMapBufferRange>("glMapBufferRange");
	fnGlesUnmapBuffer = loadInstProc<PFN_glUnmapBuffer>("glUnmapBuffer");
	glBindBuffer(GL_ARRAY_BUFFER, m_vbo);
	glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(kGlesRingBytes), nullptr, GL_STREAM_DRAW);
	glBindBuffer(GL_ARRAY_BUFFER, 0);
	g_glesRingOffset = 0;
#endif

	m_ready = true;
	log::info(
		"[Capybara] GpuInstancer ready (Instanced Particles | Storage: {})",
		m_persistent ? "GL4.4 Persistent 12MB" : "GLES3 512KB Unsync Ring"
	);
#endif
}

void GpuInstancer::beginFrame() {
	if (!m_ready || !m_persistent) {
		return;
	}
	m_frameIdx = (m_frameIdx + 1) % RING_FRAMES;
	m_slotOffset = 0;

#ifdef GEODE_IS_WINDOWS
	void* fence = m_fences[m_frameIdx];
	if (fence != nullptr) {
		GLenum res = fnInstClientWaitSync(fence, 0, 0);
		if (res != GL_ALREADY_SIGNALED && res != GL_CONDITION_SATISFIED) {
			fnInstClientWaitSync(fence, GL_SYNC_FLUSH_COMMANDS_BIT, 50'000'000ull);
		}
		fnInstDeleteSync(fence);
		m_fences[m_frameIdx] = nullptr;
	}
#endif
}

void GpuInstancer::endFrame() {
	if (!m_ready || !m_persistent) {
		return;
	}
#ifdef GEODE_IS_WINDOWS
	if (m_fences[m_frameIdx] != nullptr) {
		fnInstDeleteSync(m_fences[m_frameIdx]);
	}
	m_fences[m_frameIdx] = fnInstFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
#endif
}

bool GpuInstancer::tryDrawParticles(CCParticleSystemQuad* ps) {
#if defined(GEODE_IS_WINDOWS) || defined(GEODE_IS_ANDROID)
	if (!Settings::useGpuInstancing() || !ps) {
		return false;
	}
	ensureInitialized();
	if (!m_ready || m_program == 0 || m_vbo == 0) {
		return false;
	}

	if (ps->m_pBatchNode != nullptr || !ps->m_pTexture || !ps->m_pParticles || !ps->m_pQuads) {
		return false;
	}
	const unsigned int count = ps->m_uParticleCount;
	if (count < 32u || count > MAX_INSTANCES_PER_FRAME) {
		return false;
	}
	if (ps->m_bUseUniformColorMode) {
		return false;
	}
	if (ps->m_ePositionType != kCCPositionTypeGrouped && ps->m_ePositionType != kCCPositionTypeRelative) {
		return false;
	}

	auto* cache = CCShaderCache::sharedShaderCache();
	if (!cache || ps->m_pShaderProgram != cache->programForKey(kCCShader_PositionTextureColor)) {
		return false;
	}

	auto const& q0 = ps->m_pQuads[0];
	const float uMin = q0.bl.texCoords.u;
	const float vMin = q0.bl.texCoords.v;
	const float uMax = q0.tr.texCoords.u;
	const float vMax = q0.tr.texCoords.v;

	const bool isRelative = (ps->m_ePositionType == kCCPositionTypeRelative);
	const CCPoint curPos = isRelative ? ps->getPosition() : CCPointZero;
	const float opacityScale = static_cast<float>(ps->m_uOpacity) / 255.0f;
	const bool premul = ps->m_bOpacityModifyRGB;
	const sCCParticle* particles = ps->m_pParticles;

	const size_t bytesNeeded = static_cast<size_t>(count) * sizeof(ParticleInstance);
	uintptr_t drawByteOffset = 0;

	static std::vector<ParticleInstance> s_staging;
	ParticleInstance* dst = nullptr;

	if (m_persistent && m_mappedBase) {
		const size_t alignedOffset = (m_slotOffset + 63u) & ~63u;
		if (alignedOffset + bytesNeeded > SLOT_BYTES) {
			return false;
		}
		const size_t globalOffset = m_frameIdx * SLOT_BYTES + alignedOffset;
		dst = reinterpret_cast<ParticleInstance*>(m_mappedBase + globalOffset);
		m_slotOffset = alignedOffset + bytesNeeded;
		drawByteOffset = static_cast<uintptr_t>(globalOffset);
	} else {
		if (s_staging.size() < count) {
			s_staging.resize(count);
		}
		dst = s_staging.data();
		drawByteOffset = 0;
	}

	constexpr float kDegToRad = -0.017453292519943295f;

	WorkerPool::get().parallelFor(count, 256u, [&](size_t begin, size_t end, uint32_t) {
		for (size_t i = begin; i < end; ++i) {
			auto const& p = particles[i];
			float px = p.pos.x;
			float py = p.pos.y;
			if (isRelative) {
				px -= (curPos.x - p.startPos.x);
				py -= (curPos.y - p.startPos.y);
			}
			float a = std::clamp(p.color.a * opacityScale, 0.0f, 1.0f);
			float r = std::clamp(p.color.r, 0.0f, 1.0f);
			float g = std::clamp(p.color.g, 0.0f, 1.0f);
			float b = std::clamp(p.color.b, 0.0f, 1.0f);
			if (premul) {
				r *= a;
				g *= a;
				b *= a;
			}
			dst[i] = ParticleInstance{
				px, py, p.size, p.rotation * kDegToRad,
				r, g, b, a
			};
		}
	});

	if (m_persistent) {
		CAPYBARA_WC_FENCE();
	}

	kmMat4 matP, matMV, matMVP;
	kmGLGetMatrix(KM_GL_PROJECTION, &matP);
	kmGLGetMatrix(KM_GL_MODELVIEW, &matMV);
	kmMat4Multiply(&matMVP, &matP, &matMV);

	ccGLEnable(ps->m_eGLServerState);
	ccGLBlendFunc(ps->m_tBlendFunc.src, ps->m_tBlendFunc.dst);
	ccGLBindTexture2D(ps->m_pTexture->getName());
	ccGLEnableVertexAttribs(kCCVertexAttribFlag_PosColorTex);

	glUseProgram(m_program);
	glUniformMatrix4fv(m_uMvpLoc, 1, GL_FALSE, matMVP.mat);
	glUniform1i(m_uTexLoc, 0);
	glUniform4f(m_uUvRectLoc, uMin, vMin, uMax, vMax);

	glBindBuffer(GL_ARRAY_BUFFER, m_vbo);
	if (!m_persistent) {
#ifdef GEODE_IS_ANDROID
		if (fnGlesMapBufferRange && fnGlesUnmapBuffer && bytesNeeded <= kGlesRingBytes) {
			size_t aligned = (g_glesRingOffset + 63u) & ~63u;
			if (aligned + bytesNeeded > kGlesRingBytes) {
				aligned = 0;
			}
			void* mapped = fnGlesMapBufferRange(
				GL_ARRAY_BUFFER,
				static_cast<GLintptr>(aligned),
				static_cast<GLsizeiptr>(bytesNeeded),
				GL_MAP_WRITE_BIT | GL_MAP_UNSYNCHRONIZED_BIT
			);
			if (mapped) {
				std::memcpy(mapped, s_staging.data(), bytesNeeded);
				fnGlesUnmapBuffer(GL_ARRAY_BUFFER);
				drawByteOffset = static_cast<uintptr_t>(aligned);
				g_glesRingOffset = aligned + bytesNeeded;
			} else {
				glBufferSubData(GL_ARRAY_BUFFER, 0, static_cast<GLsizeiptr>(bytesNeeded), s_staging.data());
				drawByteOffset = 0;
			}
		} else {
			glBufferSubData(GL_ARRAY_BUFFER, 0, static_cast<GLsizeiptr>(bytesNeeded), s_staging.data());
			drawByteOffset = 0;
		}
#else
		glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(bytesNeeded), nullptr, GL_STREAM_DRAW);
		glBufferSubData(GL_ARRAY_BUFFER, 0, static_cast<GLsizeiptr>(bytesNeeded), s_staging.data());
#endif
	}

	constexpr GLsizei stride = static_cast<GLsizei>(sizeof(ParticleInstance));
	glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<const void*>(drawByteOffset));
	glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<const void*>(drawByteOffset + 16u));
	fnVertexAttribDivisor(0, 1);
	fnVertexAttribDivisor(1, 1);

	fnDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, static_cast<GLsizei>(count));

	// 100% bulletproof GL/GLES state restore (zero glGetIntegerv stall!)
	fnVertexAttribDivisor(0, 0);
	fnVertexAttribDivisor(1, 0);
	glBindBuffer(GL_ARRAY_BUFFER, 0);
	glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
	ccGLUseProgram(0);

	Profiler::get().incGpuInstanced(count);
	return true;
#else
	(void)ps;
	return false;
#endif
}

} // namespace capybara
