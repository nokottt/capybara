#include "modules/FsrScalerModule.hpp"
#include "core/Config.hpp"
#include "core/HardwareInfo.hpp"
#include "telemetry/Benchmark.hpp"
#include "telemetry/Profiler.hpp"

#include <Geode/modify/CCEGLView.hpp>
#include <Geode/modify/CCEGLViewProtocol.hpp>
#include <algorithm>
#include <cmath>
#include <unordered_set>

#ifdef GEODE_IS_ANDROID
#include <EGL/egl.h>
#endif

using namespace geode::prelude;

#ifndef GL_TEXTURE_MAX_ANISOTROPY_EXT
#define GL_TEXTURE_MAX_ANISOTROPY_EXT 0x84FE
#endif
#ifndef GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT
#define GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT 0x84FF
#endif
#ifndef GL_DEPTH24_STENCIL8
#define GL_DEPTH24_STENCIL8 0x88F0
#endif
#ifndef GL_DEPTH_STENCIL_ATTACHMENT
#define GL_DEPTH_STENCIL_ATTACHMENT 0x821A
#endif

namespace capybara {

namespace {
std::unordered_set<GLuint> g_anisoApplied;
int g_lastAnisoSetting = -1;

#ifdef GEODE_IS_ANDROID
using PFN_glInvalidateFramebuffer = void (*)(GLenum target, GLsizei numAttachments, const GLenum* attachments);
PFN_glInvalidateFramebuffer fnInvalidateFramebuffer = nullptr;
#endif

#ifdef GEODE_IS_ANDROID
const char* kRcasVert = R"GLSL(#version 300 es
precision highp float;
out vec2 vUV;
void main() {
    vec2 pos = vec2((gl_VertexID == 1) ? 3.0 : -1.0, (gl_VertexID == 2) ? 3.0 : -1.0);
    vUV = pos * 0.5 + 0.5;
    gl_Position = vec4(pos, 0.0, 1.0);
}
)GLSL";

const char* kRcasFrag = R"GLSL(#version 300 es
precision highp float;
in vec2 vUV;
out vec4 FragColor;

uniform sampler2D uTex;
uniform float uSharpness;
uniform vec2 uTexelSize;

void main() {
    vec3 c = texture(uTex, vUV).rgb;
    if (uSharpness <= 0.001) {
        FragColor = vec4(c, 1.0);
        return;
    }
    vec3 n = texture(uTex, vUV + vec2(0.0, uTexelSize.y)).rgb;
    vec3 s = texture(uTex, vUV - vec2(0.0, uTexelSize.y)).rgb;
    vec3 e = texture(uTex, vUV + vec2(uTexelSize.x, 0.0)).rgb;
    vec3 w = texture(uTex, vUV - vec2(uTexelSize.x, 0.0)).rgb;

    vec3 mnRGB = min(min(min(n, s), min(e, w)), c);
    vec3 mxRGB = max(max(max(n, s), max(e, w)), c);

    vec3 rcpMx = 1.0 / max(mxRGB, vec3(0.0001));
    vec3 amp = clamp(min(mnRGB, 2.0 - mxRGB) * rcpMx, 0.0, 1.0);
    amp = sqrt(amp);

    float peak = -1.0 / mix(8.0, 5.0, clamp(uSharpness, 0.0, 1.0));
    vec3 weight = amp * peak;
    vec3 rcpWeight = 1.0 / (1.0 + 4.0 * weight);

    vec3 outRGB = clamp(((n + s + e + w) * weight + c) * rcpWeight, 0.0, 1.0);
    FragColor = vec4(outRGB, 1.0);
}
)GLSL";
#else
const char* kRcasVert = R"GLSL(
#version 330 core
out vec2 vUV;
void main() {
    vec2 pos = vec2((gl_VertexID == 1) ? 3.0 : -1.0, (gl_VertexID == 2) ? 3.0 : -1.0);
    vUV = pos * 0.5 + 0.5;
    gl_Position = vec4(pos, 0.0, 1.0);
}
)GLSL";

const char* kRcasFrag = R"GLSL(
#version 330 core
in vec2 vUV;
out vec4 FragColor;

uniform sampler2D uTex;
uniform float uSharpness;
uniform vec2 uTexelSize;

void main() {
    vec3 c = texture(uTex, vUV).rgb;
    if (uSharpness <= 0.001) {
        FragColor = vec4(c, 1.0);
        return;
    }
    vec3 n = texture(uTex, vUV + vec2(0.0, uTexelSize.y)).rgb;
    vec3 s = texture(uTex, vUV - vec2(0.0, uTexelSize.y)).rgb;
    vec3 e = texture(uTex, vUV + vec2(uTexelSize.x, 0.0)).rgb;
    vec3 w = texture(uTex, vUV - vec2(uTexelSize.x, 0.0)).rgb;

    vec3 mnRGB = min(min(min(n, s), min(e, w)), c);
    vec3 mxRGB = max(max(max(n, s), max(e, w)), c);

    vec3 rcpMx = 1.0 / max(mxRGB, vec3(0.0001));
    vec3 amp = clamp(min(mnRGB, 2.0 - mxRGB) * rcpMx, 0.0, 1.0);
    amp = sqrt(amp);

    float peak = -1.0 / mix(8.0, 5.0, clamp(uSharpness, 0.0, 1.0));
    vec3 weight = amp * peak;
    vec3 rcpWeight = 1.0 / (1.0 + 4.0 * weight);

    vec3 outRGB = clamp(((n + s + e + w) * weight + c) * rcpWeight, 0.0, 1.0);
    FragColor = vec4(outRGB, 1.0);
}
)GLSL";
#endif

GLuint compileShader(GLenum type, const char* src) {
	GLuint sh = glCreateShader(type);
	if (!sh) return 0;
	glShaderSource(sh, 1, &src, nullptr);
	glCompileShader(sh);
	GLint ok = 0;
	glGetShaderiv(sh, GL_COMPILE_STATUS, &ok);
	if (!ok) {
		char buf[512];
		glGetShaderInfoLog(sh, sizeof(buf), nullptr, buf);
		log::warn("[Capybara] RCAS shader compile error: {}", buf);
		glDeleteShader(sh);
		return 0;
	}
	return sh;
}
} // namespace

FsrScalerModule& FsrScalerModule::get() {
	static FsrScalerModule instance;
	return instance;
}

bool FsrScalerModule::isActive() const {
	return Settings::effectiveRenderScale() < 100;
}

bool FsrScalerModule::compileRcasProgram() {
	GLuint vs = compileShader(GL_VERTEX_SHADER, kRcasVert);
	if (!vs) return false;
	GLuint fs = compileShader(GL_FRAGMENT_SHADER, kRcasFrag);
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
		log::warn("[Capybara] RCAS program link error: {}", buf);
		glDeleteProgram(prog);
		return false;
	}

	m_rcasProgram = prog;
	m_uTexLoc = glGetUniformLocation(prog, "uTex");
	m_uSharpnessLoc = glGetUniformLocation(prog, "uSharpness");
	m_uTexelSizeLoc = glGetUniformLocation(prog, "uTexelSize");

#ifndef GEODE_IS_ANDROID
	glGenTextures(1, &m_copyTex);
#endif
	return true;
}

void FsrScalerModule::destroyScaleFbo() {
	if (m_scaleFbo) {
		glDeleteFramebuffers(1, &m_scaleFbo);
		m_scaleFbo = 0;
	}
	if (m_scaleColorTex) {
		glDeleteTextures(1, &m_scaleColorTex);
		m_scaleColorTex = 0;
	}
	if (m_scaleDepthStencilRbo) {
		glDeleteRenderbuffers(1, &m_scaleDepthStencilRbo);
		m_scaleDepthStencilRbo = 0;
	}
	m_scaledW = 0;
	m_scaledH = 0;
}

bool FsrScalerModule::ensureScaleFbo(GLsizei w, GLsizei h) {
	if (m_scaleFboFailed) return false;
	if (m_scaleFbo != 0 && m_scaledW == w && m_scaledH == h) return true;

	destroyScaleFbo();
	while (glGetError() != GL_NO_ERROR) {}

	GLint prevFbo = 0;
	glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prevFbo);

	glGenFramebuffers(1, &m_scaleFbo);
	glGenTextures(1, &m_scaleColorTex);
	glGenRenderbuffers(1, &m_scaleDepthStencilRbo);

	ccGLBindTexture2D(m_scaleColorTex);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

	glBindRenderbuffer(GL_RENDERBUFFER, m_scaleDepthStencilRbo);
	glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, w, h);
	glBindRenderbuffer(GL_RENDERBUFFER, 0);

	glBindFramebuffer(GL_FRAMEBUFFER, m_scaleFbo);
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_scaleColorTex, 0);
	glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, m_scaleDepthStencilRbo);

	GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
	glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(prevFbo));
	ccGLBindTexture2D(0);

	if (status != GL_FRAMEBUFFER_COMPLETE) {
		log::warn("[Capybara] Render Scale FBO incomplete (status 0x{:X}), disabling FBO scaling.", status);
		destroyScaleFbo();
		m_scaleFboFailed = true;
		return false;
	}

	m_scaledW = w;
	m_scaledH = h;
	log::info("[Capybara] FSR Render Scale FBO ready ({}x{}).", w, h);
	return true;
}

void FsrScalerModule::ensureInitialized() {
	if (m_initialized) return;
	m_initialized = true;

	HardwareInfo::get().detectGL();

	while (glGetError() != GL_NO_ERROR) {}
	GLfloat maxA = 1.0f;
	glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT, &maxA);
	if (glGetError() == GL_NO_ERROR && maxA >= 1.0f) {
		m_maxAniso = maxA;
	}

#if defined(GEODE_IS_WINDOWS) || defined(GEODE_IS_ANDROID)
#ifdef GEODE_IS_ANDROID
	fnInvalidateFramebuffer = reinterpret_cast<PFN_glInvalidateFramebuffer>(eglGetProcAddress("glInvalidateFramebuffer"));
#endif
	if (HardwareInfo::get().glMajor() >= 3) {
		m_rcasReady = compileRcasProgram();
		if (m_rcasReady) {
			log::info("[Capybara] FsrScalerModule ready (max anisotropy: {:.0f}x).", m_maxAniso);
		}
	}
#endif
}

void FsrScalerModule::applyAnisotropy(GLuint textureId) {
	if (textureId == 0) return;
	ensureInitialized();
	if (m_maxAniso <= 1.0f) return;

	int setting = Settings::anisotropyLevel.load(std::memory_order_relaxed);
	if (setting != g_lastAnisoSetting) {
		g_anisoApplied.clear();
		g_lastAnisoSetting = setting;
	}
	if (g_anisoApplied.contains(textureId)) return;
	g_anisoApplied.insert(textureId);

	float target = (setting <= 1) ? 1.0f : std::min(static_cast<float>(setting), m_maxAniso);
	glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT, target);
}

void FsrScalerModule::beginScaledPass() {
	m_scalePassActive = false;
	m_postProcessedThisFrame = false;
	m_shaderLayerDepth = 0;

	int scalePct = Settings::effectiveRenderScale();
	if (scalePct >= 100) return;
	if (PlayLayer::get() == nullptr && !BenchmarkManager::get().isBusy()) return;

	ensureInitialized();
	if (!m_rcasReady || m_rcasProgram == 0) return;

	auto* dir = CCDirector::sharedDirector();
	auto* glView = dir ? dir->getOpenGLView() : nullptr;
	if (!dir || !glView) return;

	auto const& vpRect = glView->getViewPortRect();
	m_fullViewport[0] = static_cast<GLint>(std::lround(vpRect.origin.x));
	m_fullViewport[1] = static_cast<GLint>(std::lround(vpRect.origin.y));
	m_fullViewport[2] = static_cast<GLint>(std::lround(vpRect.size.width));
	m_fullViewport[3] = static_cast<GLint>(std::lround(vpRect.size.height));
	if (m_fullViewport[2] < 320 || m_fullViewport[3] < 180) {
		auto frameSz = glView->getFrameSize();
		m_fullViewport[0] = 0;
		m_fullViewport[1] = 0;
		m_fullViewport[2] = static_cast<GLint>(std::lround(frameSz.width));
		m_fullViewport[3] = static_cast<GLint>(std::lround(frameSz.height));
		if (m_fullViewport[2] < 320 || m_fullViewport[3] < 180) return;
	}

	GLsizei targetW = std::max<GLsizei>(320, (m_fullViewport[2] * scalePct) / 100);
	GLsizei targetH = std::max<GLsizei>(180, (m_fullViewport[3] * scalePct) / 100);
	if (!ensureScaleFbo(targetW, targetH)) return;

	glGetIntegerv(GL_FRAMEBUFFER_BINDING, &m_prevFbo);

	m_scaleRatioX = static_cast<float>(m_scaledW) / static_cast<float>(m_fullViewport[2]);
	m_scaleRatioY = static_cast<float>(m_scaledH) / static_cast<float>(m_fullViewport[3]);

	glBindFramebuffer(GL_FRAMEBUFFER, m_scaleFbo);
	glViewport(0, 0, m_scaledW, m_scaledH);
	glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
	m_scalePassActive = true;
}

void FsrScalerModule::endShaderLayerPass() {
	if (m_shaderLayerDepth > 0) m_shaderLayerDepth--;
	if (m_scalePassActive && m_shaderLayerDepth == 0 && m_scaleFbo != 0) {
		glBindFramebuffer(GL_FRAMEBUFFER, m_scaleFbo);
		glViewport(0, 0, m_scaledW, m_scaledH);
	}
}

bool FsrScalerModule::applyScaledViewportInPoints(CCEGLViewProtocol* view, float x, float y, float w, float h) {
	if (!m_scalePassActive || m_shaderLayerDepth > 0 || m_scaleFbo == 0 || !view) return false;
	auto const& vpRect = view->getViewPortRect();
	const float px = x * view->getScaleX() + vpRect.origin.x;
	const float py = y * view->getScaleY() + vpRect.origin.y;
	const float pw = w * view->getScaleX();
	const float ph = h * view->getScaleY();

	GLint sx = static_cast<GLint>(std::lround((px - static_cast<float>(m_fullViewport[0])) * m_scaleRatioX));
	GLint sy = static_cast<GLint>(std::lround((py - static_cast<float>(m_fullViewport[1])) * m_scaleRatioY));
	GLsizei sw = std::max<GLsizei>(1, static_cast<GLsizei>(std::lround(pw * m_scaleRatioX)));
	GLsizei sh = std::max<GLsizei>(1, static_cast<GLsizei>(std::lround(ph * m_scaleRatioY)));
	glViewport(sx, sy, sw, sh);
	return true;
}

bool FsrScalerModule::applyScaledScissorInPoints(CCEGLViewProtocol* view, float x, float y, float w, float h) {
	if (!m_scalePassActive || m_shaderLayerDepth > 0 || m_scaleFbo == 0 || !view) return false;
	auto const& vpRect = view->getViewPortRect();
	const float px = x * view->getScaleX() + vpRect.origin.x;
	const float py = y * view->getScaleY() + vpRect.origin.y;
	const float pw = w * view->getScaleX();
	const float ph = h * view->getScaleY();

	GLint sx = static_cast<GLint>(std::lround((px - static_cast<float>(m_fullViewport[0])) * m_scaleRatioX));
	GLint sy = static_cast<GLint>(std::lround((py - static_cast<float>(m_fullViewport[1])) * m_scaleRatioY));
	GLsizei sw = std::max<GLsizei>(0, static_cast<GLsizei>(std::lround(pw * m_scaleRatioX)));
	GLsizei sh = std::max<GLsizei>(0, static_cast<GLsizei>(std::lround(ph * m_scaleRatioY)));
	glScissor(sx, sy, sw, sh);
	return true;
}

void FsrScalerModule::endScaledPassAndPostProcess() {
	if (m_postProcessedThisFrame) return;
	m_postProcessedThisFrame = true;

	int sharpPct = Settings::effectiveRcasSharpening();

	if (m_scalePassActive) {
		m_scalePassActive = false;

#ifdef GEODE_IS_ANDROID
		if (fnInvalidateFramebuffer) {
			const GLenum dsAttach = GL_DEPTH_STENCIL_ATTACHMENT;
			fnInvalidateFramebuffer(GL_FRAMEBUFFER, 1, &dsAttach);
		}
#endif

		glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(m_prevFbo));
		glViewport(m_fullViewport[0], m_fullViewport[1], m_fullViewport[2], m_fullViewport[3]);

		GLboolean blendEnabled = glIsEnabled(GL_BLEND);
		GLboolean depthEnabled = glIsEnabled(GL_DEPTH_TEST);
		GLboolean scissorEnabled = glIsEnabled(GL_SCISSOR_TEST);

		if (blendEnabled) glDisable(GL_BLEND);
		if (depthEnabled) glDisable(GL_DEPTH_TEST);
		if (scissorEnabled) glDisable(GL_SCISSOR_TEST);

		glActiveTexture(GL_TEXTURE0);
		ccGLBindTexture2D(m_scaleColorTex);

		float effSharp = static_cast<float>(sharpPct) / 100.0f;

		glUseProgram(m_rcasProgram);
		glUniform1i(m_uTexLoc, 0);
		glUniform1f(m_uSharpnessLoc, effSharp);
		glUniform2f(m_uTexelSizeLoc, 1.0f / static_cast<float>(m_scaledW), 1.0f / static_cast<float>(m_scaledH));

		glBindBuffer(GL_ARRAY_BUFFER, 0);
		glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
		glDrawArrays(GL_TRIANGLES, 0, 3);

		ccGLUseProgram(0);
		if (blendEnabled) glEnable(GL_BLEND);
		if (depthEnabled) glEnable(GL_DEPTH_TEST);
		if (scissorEnabled) glEnable(GL_SCISSOR_TEST);
		ccGLBindTexture2D(0);
		return;
	}

#ifndef GEODE_IS_ANDROID
	if (sharpPct <= 0) return;
	ensureInitialized();
	if (!m_rcasReady || m_rcasProgram == 0 || m_copyTex == 0) return;

	GLint vp[4] = { 0, 0, 0, 0 };
	glGetIntegerv(GL_VIEWPORT, vp);
	GLsizei w = vp[2];
	GLsizei h = vp[3];
	if (w <= 0 || h <= 0) return;

	GLint prevProg = 0;
	GLint prevActiveTex = 0;
	GLboolean blendEnabled = glIsEnabled(GL_BLEND);
	GLboolean depthEnabled = glIsEnabled(GL_DEPTH_TEST);
	GLboolean scissorEnabled = glIsEnabled(GL_SCISSOR_TEST);
	glGetIntegerv(GL_CURRENT_PROGRAM, &prevProg);
	glGetIntegerv(GL_ACTIVE_TEXTURE, &prevActiveTex);

	glActiveTexture(GL_TEXTURE0);
	ccGLBindTexture2D(m_copyTex);

	if (w != m_copyW || h != m_copyH) {
		m_copyW = w;
		m_copyH = h;
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	}

	glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, vp[0], vp[1], w, h);

	if (blendEnabled) glDisable(GL_BLEND);
	if (depthEnabled) glDisable(GL_DEPTH_TEST);
	if (scissorEnabled) glDisable(GL_SCISSOR_TEST);

	glUseProgram(m_rcasProgram);
	glUniform1i(m_uTexLoc, 0);
	glUniform1f(m_uSharpnessLoc, static_cast<float>(sharpPct) / 100.0f);
	glUniform2f(m_uTexelSizeLoc, 1.0f / static_cast<float>(w), 1.0f / static_cast<float>(h));

	glBindBuffer(GL_ARRAY_BUFFER, 0);
	glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
	glDrawArrays(GL_TRIANGLES, 0, 3);

	ccGLUseProgram(static_cast<GLuint>(prevProg));
	if (blendEnabled) glEnable(GL_BLEND);
	if (depthEnabled) glEnable(GL_DEPTH_TEST);
	if (scissorEnabled) glEnable(GL_SCISSOR_TEST);
	glActiveTexture(static_cast<GLenum>(prevActiveTex));
	ccGLBindTexture2D(0);
#endif
}

} // namespace capybara

// Self-contained CCEGLView / CCEGLViewProtocol hooks owned by FsrScalerModule
class $modify(CapybaraFsrEGLView, CCEGLView) {
	void swapBuffers() {
		{
			capybara::ScopedTimer tPost(&capybara::Profiler::addPostProcess);
			capybara::FsrScalerModule::get().endScaledPassAndPostProcess();
		}
		{
			capybara::ScopedTimer tSwap(&capybara::Profiler::addSwapBuffers);
			CCEGLView::swapBuffers();
		}
	}

#ifdef GEODE_IS_WINDOWS
	void setViewPortInPoints(float x, float y, float w, float h) {
		if (capybara::FsrScalerModule::get().applyScaledViewportInPoints(this, x, y, w, h)) {
			return;
		}
		CCEGLView::setViewPortInPoints(x, y, w, h);
	}

	void setScissorInPoints(float x, float y, float w, float h) {
		if (capybara::FsrScalerModule::get().applyScaledScissorInPoints(this, x, y, w, h)) {
			return;
		}
		CCEGLView::setScissorInPoints(x, y, w, h);
	}
#endif
};

#ifdef GEODE_IS_ANDROID
class $modify(CapybaraFsrEGLViewProtocol, CCEGLViewProtocol) {
	void setViewPortInPoints(float x, float y, float w, float h) {
		if (capybara::FsrScalerModule::get().applyScaledViewportInPoints(this, x, y, w, h)) {
			return;
		}
		CCEGLViewProtocol::setViewPortInPoints(x, y, w, h);
	}

	void setScissorInPoints(float x, float y, float w, float h) {
		if (capybara::FsrScalerModule::get().applyScaledScissorInPoints(this, x, y, w, h)) {
			return;
		}
		CCEGLViewProtocol::setScissorInPoints(x, y, w, h);
	}
};
#endif
