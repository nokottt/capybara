#pragma once

#include <Geode/Geode.hpp>
#include <array>
#include <cstdint>

namespace capybara {

// Core Cocos2d-x 2.x Engine Surgery:
//  1. Zero-allocation 16-slot per-program MVP matrix cache (skips redundant kmMat4Multiply & glUniformMatrix4fv)
//  2. Fast devirtualized CCSpriteBatchNode::draw traversal with L1 prefetching
//  3. O(N log N) std::stable_sort replacement for CCNode::sortAllChildren
class EngineSurgery {
public:
	static EngineSurgery& get();

	// Called once per frame at beginFrame() and after any external GL shader pass
	void invalidateMvpCache();

	// Returns true if this program's MVP uniform is already bit-exact identical to current Kazmath P & MV matrices
	bool trySkipMvpUpload(cocos2d::CCGLProgram* program);

	// Fast devirtualized batch node draw (returns true if handled; false to fall back to stock draw)
	bool tryFastBatchDraw(cocos2d::CCSpriteBatchNode* batch);

	// Fast O(N log N) stable sort for large CCNode child arrays (returns true if handled)
	bool tryFastStableSort(cocos2d::CCNode* node);

private:
	EngineSurgery() = default;

	struct CachedProgramMvp {
		GLuint programId = 0;
		float proj[16]{};
		float mv[16]{};
	};

	static constexpr size_t MVP_CACHE_SLOTS = 16;
	std::array<CachedProgramMvp, MVP_CACHE_SLOTS> m_mvpCache{};
	size_t m_mvpCacheCount = 0;
};

} // namespace capybara
