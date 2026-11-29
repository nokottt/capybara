#pragma once

#include <Geode/Geode.hpp>

namespace capybara {

class GraphicsPipeline {
public:
	static GraphicsPipeline& get();

	void ensureInitialized();
	void applyPostProcess();
	void applyAnisotropy(GLuint textureId);

	bool isRcasSupported() const { return m_rcasReady; }
	float maxAnisotropy() const { return m_maxAniso; }

private:
	GraphicsPipeline() = default;
	bool compileRcasProgram();

	bool m_initialized = false;
	bool m_rcasReady = false;
	float m_maxAniso = 1.0f;

	GLuint m_rcasProgram = 0;
	GLint m_uTexLoc = -1;
	GLint m_uSharpnessLoc = -1;
	GLint m_uTexelSizeLoc = -1;

	GLuint m_copyTex = 0;
	GLsizei m_copyW = 0;
	GLsizei m_copyH = 0;
	GLuint m_dummyVAO = 0;
};

} // namespace capybara
