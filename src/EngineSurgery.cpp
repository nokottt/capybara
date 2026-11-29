#include "EngineSurgery.hpp"
#include "Config.hpp"
#include "Profiler.hpp"

#include <Geode/cocos/kazmath/include/kazmath/GL/matrix.h>
#include <algorithm>
#include <cstring>

#if defined(_MSC_VER) && (defined(_M_X64) || defined(_M_IX86))
#include <xmmintrin.h>
#define CAPYBARA_PREFETCH(ptr) _mm_prefetch(reinterpret_cast<const char*>(ptr), _MM_HINT_T0)
#elif defined(__GNUC__) || defined(__clang__)
#define CAPYBARA_PREFETCH(ptr) __builtin_prefetch((ptr), 0, 3)
#else
#define CAPYBARA_PREFETCH(ptr) ((void)0)
#endif

using namespace geode::prelude;

namespace capybara {

EngineSurgery& EngineSurgery::get() {
	static EngineSurgery instance;
	return instance;
}

void EngineSurgery::invalidateMvpCache() {
	m_mvpCacheCount = 0;
}

bool EngineSurgery::trySkipMvpUpload(CCGLProgram* program) {
	if (!Settings::useMvpUniformCache() || !program) {
		return false;
	}
	// Never skip shaders that depend on u_time / u_sinTime / u_cosTime / random!
	if (program->m_bUsesTime || program->m_uProgram == 0) {
		return false;
	}

	kmMat4 matP;
	kmMat4 matMV;
	kmGLGetMatrix(KM_GL_PROJECTION, &matP);
	kmGLGetMatrix(KM_GL_MODELVIEW, &matMV);

	const GLuint pid = program->m_uProgram;
	for (size_t i = 0; i < m_mvpCacheCount; ++i) {
		if (m_mvpCache[i].programId == pid) {
			if (std::memcmp(m_mvpCache[i].proj, matP.mat, sizeof(matP.mat)) == 0 &&
			    std::memcmp(m_mvpCache[i].mv, matMV.mat, sizeof(matMV.mat)) == 0) {
				Profiler::get().incSkippedMvp();
				return true;
			}
			std::memcpy(m_mvpCache[i].proj, matP.mat, sizeof(matP.mat));
			std::memcpy(m_mvpCache[i].mv, matMV.mat, sizeof(matMV.mat));
			return false;
		}
	}

	// Insert into cache (or overwrite last slot if >16 unique programs in a frame)
	size_t slot = (m_mvpCacheCount < MVP_CACHE_SLOTS) ? m_mvpCacheCount++ : (MVP_CACHE_SLOTS - 1);
	m_mvpCache[slot].programId = pid;
	std::memcpy(m_mvpCache[slot].proj, matP.mat, sizeof(matP.mat));
	std::memcpy(m_mvpCache[slot].mv, matMV.mat, sizeof(matMV.mat));
	return false;
}

bool EngineSurgery::tryFastBatchDraw(CCSpriteBatchNode* batch) {
	if (!Settings::useBatchFastDraw() || !batch) {
		return false;
	}
	if (!batch->m_pobTextureAtlas || !batch->m_pShaderProgram) {
		return false;
	}
	if (batch->m_pobTextureAtlas->getTotalQuads() == 0) {
		return true;
	}

	// Equivalent to CC_NODE_DRAW_SETUP()
	ccGLEnable(batch->m_eGLServerState);
	batch->m_pShaderProgram->use();
	batch->m_pShaderProgram->setUniformsForBuiltins();

	// Devirtualized child traversal with L1 cache prefetching:
	// Skips virtual CCSprite::updateTransform() calls on clean leaf sprites (bit-exact with Cocos2d-x!)
	if (batch->m_pChildren && batch->m_pChildren->data && batch->m_pChildren->data->num > 0) {
		CCObject** arr = batch->m_pChildren->data->arr;
		const unsigned int count = batch->m_pChildren->data->num;
		uint32_t skipped = 0;

		for (unsigned int i = 0; i < count; ++i) {
			if (i + 4u < count) {
				CAPYBARA_PREFETCH(arr[i + 4u]);
			}
			auto* sp = static_cast<CCSprite*>(arr[i]);
			if (!sp) {
				continue;
			}
			if (sp->m_bDirty || sp->m_bRecursiveDirty || sp->m_bHasChildren) {
				sp->updateTransform();
			} else {
				skipped++;
			}
		}

		if (skipped > 0) {
			Profiler::get().addSkippedVirt(skipped);
		}
	}

	ccGLBlendFunc(batch->m_blendFunc.src, batch->m_blendFunc.dst);
	batch->m_pobTextureAtlas->drawQuads();
	return true;
}

bool EngineSurgery::tryFastStableSort(CCNode* node) {
	if (!Settings::useFastZSort() || !node || !node->m_bReorderChildDirty) {
		return false;
	}
	if (!node->m_pChildren || !node->m_pChildren->data) {
		return false;
	}
	const unsigned int count = node->m_pChildren->data->num;
	if (count <= 64u) {
		return false;
	}

	// Only take over standard CCNode (let CCSpriteBatchNode run its own atlas index reordering)
	if (dynamic_cast<CCSpriteBatchNode*>(node) != nullptr) {
		return false;
	}

	auto** begin = reinterpret_cast<CCNode**>(node->m_pChildren->data->arr);
	auto** end = begin + count;

	// std::stable_sort guarantees 100% identical relative order for equal Z-orders (zero visual flicker!)
	std::stable_sort(begin, end, [](CCNode* a, CCNode* b) {
		return a->getZOrder() < b->getZOrder();
	});

	node->m_bReorderChildDirty = false;
	if (node->m_bUseChildIndex) {
		node->updateChildIndexes();
	}
	return true;
}

} // namespace capybara
