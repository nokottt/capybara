#pragma once

#include <Geode/Geode.hpp>

namespace capybara {

class GraphicsPipeline {
public:
	static GraphicsPipeline& get();

	void ensureInitialized();

	// FBO Render Resolution Scaling (FSR-style downscale + single-pass RCAS upscale)
	void beginScaledPass();
	void beginShaderLayerPass() { m_shaderLayerDepth++; }
	void endShaderLayerPass();
	bool applyScaledViewportInPoints(cocos2d::CCEGLViewProtocol* view, float x, float y, float w, float h);
	bool applyScaledScissorInPoints(cocos2d::CCEGLViewProtocol* view, float x, float y, float w, float h);
	void endScaledPassAndPostProcess();

	void applyAnisotropy(GLuint textureId);

	bool isRcasSupported() const { return m_rcasReady; }
	bool isScalePassActive() const { return m_scalePassActive; }
	float maxAnisotropy() const { return m_maxAniso; }

private:
	GraphicsPipeline() = default;
	bool compileRcasProgram();
	bool ensureScaleFbo(GLsizei w, GLsizei h);
	void destroyScaleFbo();

	bool m_initialized = false;
	bool m_rcasReady = false;
	float m_maxAniso = 1.0f;

	GLuint m_rcasProgram = 0;
	GLint m_uTexLoc = -1;
	GLint m_uSharpnessLoc = -1;
	GLint m_uTexelSizeLoc = -1;

	// Desktop-only native-res RCAS copy texture (never used on Android tiled GPUs!)
	GLuint m_copyTex = 0;
	GLsizei m_copyW = 0;
	GLsizei m_copyH = 0;

	// Offscreen Render Scale FBO + Color Texture + Depth24/Stencil8 RBO
	GLuint m_scaleFbo = 0;
	GLuint m_scaleColorTex = 0;
	GLuint m_scaleDepthStencilRbo = 0;
	GLsizei m_scaledW = 0;
	GLsizei m_scaledH = 0;
	bool m_scaleFboFailed = false;

	// Per-frame cached state (avoids blocking glGetIntegerv queries during gameplay!)
	bool m_scalePassActive = false;
	bool m_postProcessedThisFrame = false;
	int m_shaderLayerDepth = 0;
	GLint m_prevFbo = 0;
	GLint m_fullViewport[4] = { 0, 0, 0, 0 };
	float m_scaleRatioX = 1.0f;
	float m_scaleRatioY = 1.0f;
};

} // namespace capybara
