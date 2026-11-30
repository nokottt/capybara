#include "GraphicsPipeline.hpp"
#include "Config.hpp"
#include "HardwareRouter.hpp"

#include <algorithm>
#include <unordered_set>

using namespace geode::prelude;

#ifndef GL_TEXTURE_MAX_ANISOTROPY_EXT
#define GL_TEXTURE_MAX_ANISOTROPY_EXT 0x84FE
#endif
#ifndef GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT
#define GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT 0x84FF
#endif

namespace capybara {

namespace {
std::unordered_set<GLuint> g_anisoApplied;
int g_lastAnisoSetting = -1;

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
    // Fullscreen triangle without any VBO!
    vec2 pos = vec2((gl_VertexID == 1) ? 3.0 : -1.0, (gl_VertexID == 2) ? 3.0 : -1.0);
    vUV = pos * 0.5 + 0.5;
    gl_Position = vec4(pos, 0.0, 1.0);
}
)GLSL";

// AMD FidelityFX RCAS-inspired Contrast Adaptive Sharpening (clean GLSL 330 core)
const char* kRcasFrag = R"GLSL(
#version 330 core
in vec2 vUV;
out vec4 FragColor;

uniform sampler2D uTex;
uniform float uSharpness;
uniform vec2 uTexelSize;

void main() {
    vec3 c = texture(uTex, vUV).rgb;
    vec3 n = texture(uTex, vUV + vec2(0.0, uTexelSize.y)).rgb;
    vec3 s = texture(uTex, vUV - vec2(0.0, uTexelSize.y)).rgb;
    vec3 e = texture(uTex, vUV + vec2(uTexelSize.x, 0.0)).rgb;
    vec3 w = texture(uTex, vUV - vec2(uTexelSize.x, 0.0)).rgb;

    vec3 mnRGB = min(min(min(n, s), min(e, w)), c);
    vec3 mxRGB = max(max(max(n, s), max(e, w)), c);

    // Contrast-adaptive weight to prevent ringing/halos on high-contrast GD edges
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

GraphicsPipeline& GraphicsPipeline::get() {
	static GraphicsPipeline instance;
	return instance;
}

bool GraphicsPipeline::compileRcasProgram() {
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

	glGenTextures(1, &m_copyTex);
	return true;
}

void GraphicsPipeline::ensureInitialized() {
	if (m_initialized) {
		return;
	}
	m_initialized = true;

	HardwareRouter::get().detectGL();

	while (glGetError() != GL_NO_ERROR) {}
	GLfloat maxA = 1.0f;
	glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT, &maxA);
	if (glGetError() == GL_NO_ERROR && maxA >= 1.0f) {
		m_maxAniso = maxA;
	}

#if defined(GEODE_IS_WINDOWS) || defined(GEODE_IS_ANDROID)
	if (HardwareRouter::get().glMajor() >= 3) {
		m_rcasReady = compileRcasProgram();
		if (m_rcasReady) {
			log::info("[Capybara] FidelityFX RCAS post-sharpening ready (max anisotropy: {:.0f}x).", m_maxAniso);
		}
	}
#endif
}

void GraphicsPipeline::applyAnisotropy(GLuint textureId) {
	if (textureId == 0) {
		return;
	}
	ensureInitialized();
	if (m_maxAniso <= 1.0f) {
		return;
	}

	int setting = Settings::anisotropyLevel.load(std::memory_order_relaxed);
	if (setting != g_lastAnisoSetting) {
		g_anisoApplied.clear();
		g_lastAnisoSetting = setting;
	}
	if (g_anisoApplied.contains(textureId)) {
		return;
	}
	g_anisoApplied.insert(textureId);

	float target = (setting <= 1) ? 1.0f : std::min(static_cast<float>(setting), m_maxAniso);
	glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT, target);
}

void GraphicsPipeline::applyPostProcess() {
	int sharpPct = Settings::rcasSharpening.load(std::memory_order_relaxed);
	if (sharpPct <= 0) {
		return;
	}
	ensureInitialized();
	if (!m_rcasReady || m_rcasProgram == 0 || m_copyTex == 0) {
		return;
	}

	GLint vp[4] = { 0, 0, 0, 0 };
	glGetIntegerv(GL_VIEWPORT, vp);
	GLsizei w = vp[2];
	GLsizei h = vp[3];
	if (w <= 0 || h <= 0) {
		return;
	}

	// Save GL states we touch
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
		// GL_RGBA works cleanly across Desktop OpenGL AND Mobile OpenGL ES (Adreno/Mali)!
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	}

	// Fast VRAM-to-VRAM copy of rendered backbuffer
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

	// Restore GL state cleanly so Cocos2d-x state cache stays intact
	glUseProgram(static_cast<GLuint>(prevProg));
	if (blendEnabled) glEnable(GL_BLEND);
	if (depthEnabled) glEnable(GL_DEPTH_TEST);
	if (scissorEnabled) glEnable(GL_SCISSOR_TEST);
	glActiveTexture(static_cast<GLenum>(prevActiveTex));
	ccGLBindTexture2D(0);
}

} // namespace capybara
