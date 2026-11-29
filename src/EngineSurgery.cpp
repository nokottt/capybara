#include "EngineSurgery.hpp"
#include "Config.hpp"
#include "Profiler.hpp"
#include "WorkerPool.hpp"

#include <algorithm>
#include <array>
#include <vector>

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

bool EngineSurgery::tryFastBatchDraw(CCSpriteBatchNode* batch) {
	if (!Settings::useBatchFastDraw() || !batch) {
		return false;
	}
	if (!batch->m_pobTextureAtlas || !batch->m_pShaderProgram || batch->m_bManualSortAllChildrenDirty) {
		return false;
	}
	if (batch->m_pobTextureAtlas->getTotalQuads() == 0) {
		return true;
	}
	// Never intercept CCLabelBMFont or small UI batches (< 64 children)
	if (!batch->m_pChildren || !batch->m_pChildren->data || batch->m_pChildren->data->num < 64u) {
		return false;
	}
	if (dynamic_cast<CCLabelBMFont*>(batch) != nullptr) {
		return false;
	}

	// Equivalent to CC_NODE_DRAW_SETUP()
	ccGLEnable(batch->m_eGLServerState);
	batch->m_pShaderProgram->use();
	batch->m_pShaderProgram->setUniformsForBuiltins();

	CCObject** arr = batch->m_pChildren->data->arr;
	const unsigned int count = batch->m_pChildren->data->num;
	uint32_t skipped = 0;

	// For huge batches (>= 1024 sprites), scan dirty flags in parallel on CPU WorkerPool!
	if (count >= 1024u && Settings::useCpuMultiThread()) {
		static constexpr size_t kMaxBuckets = 8;
		static std::array<std::vector<uint32_t>, kMaxBuckets> s_dirtyBuckets;
		for (auto& b : s_dirtyBuckets) {
			b.clear();
		}

		WorkerPool::get().parallelFor(count, 512u, [&](size_t begin, size_t end, uint32_t workerIdx) {
			auto& bucket = s_dirtyBuckets[workerIdx < kMaxBuckets ? workerIdx : (kMaxBuckets - 1u)];
			for (size_t i = begin; i < end; ++i) {
				if (i + 4u < end) {
					CAPYBARA_PREFETCH(arr[i + 4u]);
				}
				auto* sp = static_cast<CCSprite*>(arr[i]);
				if (!sp) {
					continue;
				}
				if (sp->m_bDirty || sp->m_bRecursiveDirty || sp->m_bHasChildren ||
				    sp->m_bTransformDirty || sp->m_bPositionDirty || sp->m_bAdditionalTransformDirty) {
					bucket.push_back(static_cast<uint32_t>(i));
				}
			}
		});

		uint32_t dirtyCount = 0;
		for (auto const& bucket : s_dirtyBuckets) {
			for (uint32_t idx : bucket) {
				static_cast<CCSprite*>(arr[idx])->updateTransform();
			}
			dirtyCount += static_cast<uint32_t>(bucket.size());
		}
		if (count > dirtyCount) {
			skipped = count - dirtyCount;
		}
	} else {
		for (unsigned int i = 0; i < count; ++i) {
			if (i + 4u < count) {
				CAPYBARA_PREFETCH(arr[i + 4u]);
			}
			auto* sp = static_cast<CCSprite*>(arr[i]);
			if (!sp) {
				continue;
			}
			if (sp->m_bDirty || sp->m_bRecursiveDirty || sp->m_bHasChildren ||
			    sp->m_bTransformDirty || sp->m_bPositionDirty || sp->m_bAdditionalTransformDirty) {
				sp->updateTransform();
			} else {
				skipped++;
			}
		}
	}

	if (skipped > 0) {
		Profiler::get().addSkippedVirt(skipped);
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

	// Exact match with Cocos2d-x sortAllChildren ordering: ZOrder primary, OrderOfArrival secondary
	std::stable_sort(begin, end, [](CCNode* a, CCNode* b) {
		int za = a->getZOrder();
		int zb = b->getZOrder();
		if (za != zb) {
			return za < zb;
		}
		return a->getOrderOfArrival() < b->getOrderOfArrival();
	});

	node->m_bReorderChildDirty = false;
	if (node->m_bUseChildIndex) {
		node->updateChildIndexes();
	}
	return true;
}

} // namespace capybara
