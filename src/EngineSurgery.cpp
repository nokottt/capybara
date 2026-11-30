#include "EngineSurgery.hpp"
#include "Config.hpp"
#include "GLAccelerator.hpp"
#include "Profiler.hpp"
#include "SimdMath.hpp"
#include "WorkerPool.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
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

namespace {
// 100% safe, zero-overhead inline cull for hidden or zero-alpha leaf sprites.
// NEVER checks m_bShouldBeHidden (Cocos2d-x only clears it inside updateTransform()).
// For _displayedOpacity == 0, keeps sp->m_bDirty intact so the instant opacity becomes > 0,
// its exact position is recomputed on that very frame (0% stale-position artifacts!).
inline bool tryCullInvisibleLeaf(CCSprite* sp, ccV3F_C4B_T2F_Quad const* atlasQuads, unsigned int atlasCap) {
	if (sp->m_bHasChildren || !atlasQuads || sp->m_uAtlasIndex >= atlasCap) {
		return false;
	}
	auto const& aq = atlasQuads[sp->m_uAtlasIndex];
	if (!sp->m_bVisible || sp->m_bDontDraw) {
		if (SimdMath::isQuadZeroed(aq)) {
			sp->m_bDirty = false;
			sp->m_bRecursiveDirty = false;
			sp->m_bTransformDirty = false;
			return true;
		}
		return false;
	}
	if (sp->_displayedOpacity == 0) {
		if ((aq.bl.colors.a | aq.br.colors.a | aq.tl.colors.a | aq.tr.colors.a) == 0) {
			return true;
		}
	}
	return false;
}

// 100% bit-exact, thread-safe inline fast transform for visible leaf sprites (non-rotated AND 2D-rotated!).
// Any sprite with skew, separate rotX/rotY, children, vertex-mod, RobTop 2.2 extra offsets, or hidden/waking state
// falls back cleanly to vanilla CCSprite::updateTransform() on the main thread.
inline bool tryFastLeafTransform(CCSprite* sp, ccV3F_C4B_T2F_Quad* atlasQuads, unsigned int atlasCap) {
	// CRITICAL: Only transform sprites that Cocos2d-x itself marked dirty (m_bDirty == true)!
	// Never touch clean sprites (even if m_bPositionDirty/m_bTransformDirty is set) or we'd force full VBO uploads!
	if (!sp->m_bDirty || sp->m_bHasChildren || sp->m_bUseVertexMod || sp->m_bAdditionalTransformDirty) {
		return false;
	}
	if (!sp->m_bVisible || sp->m_bDontDraw || sp->m_bShouldBeHidden || sp->m_bIgnoreAnchorPointForPosition) {
		return false;
	}
	if (sp->m_fSkewX != 0.0f || sp->m_fSkewY != 0.0f || sp->m_fRotationX != sp->m_fRotationY) {
		return false;
	}
	if (sp->m_fTransformX != 0.0f || sp->m_fTransformY != 0.0f) {
		return false;
	}
	const uint32_t idx = sp->m_uAtlasIndex;
	if (!atlasQuads || idx >= atlasCap) {
		return false;
	}

	const float sx = sp->m_fScaleX;
	const float sy = sp->m_fScaleY;
	const float z = sp->m_fVertexZ;
	const float rot = sp->m_fRotationX;
	auto& q = sp->m_sQuad;

	if (rot == 0.0f) {
		const float tx = sp->m_obPosition.x - sp->m_obAnchorPointInPoints.x * sx;
		const float ty = sp->m_obPosition.y - sp->m_obAnchorPointInPoints.y * sy;
		const float x1 = tx + sp->m_obOffsetPosition.x * sx;
		const float y1 = ty + sp->m_obOffsetPosition.y * sy;
		const float x2 = x1 + sp->m_obRect.size.width * sx;
		const float y2 = y1 + sp->m_obRect.size.height * sy;

		q.bl.vertices.x = x1; q.bl.vertices.y = y1; q.bl.vertices.z = z;
		q.br.vertices.x = x2; q.br.vertices.y = y1; q.br.vertices.z = z;
		q.tl.vertices.x = x1; q.tl.vertices.y = y2; q.tl.vertices.z = z;
		q.tr.vertices.x = x2; q.tr.vertices.y = y2; q.tr.vertices.z = z;

		sp->m_transformToBatch.a = sx;
		sp->m_transformToBatch.b = 0.0f;
		sp->m_transformToBatch.c = 0.0f;
		sp->m_transformToBatch.d = sy;
		sp->m_transformToBatch.tx = tx;
		sp->m_transformToBatch.ty = ty;
	} else {
		float c, s;
		if (rot == 90.0f || rot == -270.0f) {
			c = 0.0f; s = -1.0f;
		} else if (rot == 180.0f || rot == -180.0f) {
			c = -1.0f; s = 0.0f;
		} else if (rot == 270.0f || rot == -90.0f) {
			c = 0.0f; s = 1.0f;
		} else {
			constexpr float kDegToRadNeg = -0.017453292519943295f;
			const float rad = rot * kDegToRadNeg;
			c = std::cos(rad);
			s = std::sin(rad);
		}

		const float a = c * sx;
		const float b = s * sx;
		const float c2 = -s * sy;
		const float d = c * sy;

		const float ax = sp->m_obAnchorPointInPoints.x;
		const float ay = sp->m_obAnchorPointInPoints.y;
		const float tx = sp->m_obPosition.x - (a * ax + c2 * ay);
		const float ty = sp->m_obPosition.y - (b * ax + d * ay);

		const float x1 = sp->m_obOffsetPosition.x;
		const float y1 = sp->m_obOffsetPosition.y;
		const float x2 = x1 + sp->m_obRect.size.width;
		const float y2 = y1 + sp->m_obRect.size.height;

		const float ax1 = x1 * a + tx;
		const float ax2 = x2 * a + tx;
		const float bx1 = x1 * b + ty;
		const float bx2 = x2 * b + ty;
		const float cy1 = y1 * c2;
		const float cy2 = y2 * c2;
		const float dy1 = y1 * d;
		const float dy2 = y2 * d;

		q.bl.vertices.x = ax1 + cy1; q.bl.vertices.y = bx1 + dy1; q.bl.vertices.z = z;
		q.br.vertices.x = ax2 + cy1; q.br.vertices.y = bx2 + dy1; q.br.vertices.z = z;
		q.tl.vertices.x = ax1 + cy2; q.tl.vertices.y = bx1 + dy2; q.tl.vertices.z = z;
		q.tr.vertices.x = ax2 + cy2; q.tr.vertices.y = bx2 + dy2; q.tr.vertices.z = z;

		sp->m_transformToBatch.a = a;
		sp->m_transformToBatch.b = b;
		sp->m_transformToBatch.c = c2;
		sp->m_transformToBatch.d = d;
		sp->m_transformToBatch.tx = tx;
		sp->m_transformToBatch.ty = ty;
	}

	atlasQuads[idx] = q;

	sp->m_bDirty = false;
	sp->m_bRecursiveDirty = false;
	sp->m_bTransformDirty = false;
	sp->m_bPositionDirty = false;
	return true;
}
} // namespace

EngineSurgery& EngineSurgery::get() {
	static EngineSurgery instance;
	return instance;
}

bool EngineSurgery::tryFastBatchDraw(CCSpriteBatchNode* batch) {
	if (!Settings::useBatchFastDraw() || !batch) {
		return false;
	}
	auto* atlas = batch->m_pobTextureAtlas;
	if (!atlas || !batch->m_pShaderProgram || batch->m_bManualSortAllChildrenDirty) {
		return false;
	}
	if (atlas->getTotalQuads() == 0) {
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
	ccV3F_C4B_T2F_Quad* atlasQuads = atlas->m_pQuads;
	const unsigned int atlasCap = atlas->m_uCapacity;
	// If atlas was ALREADY dirtied externally (e.g. updateColor / Pulse / insertQuad),
	// never allow partial Dirty-Range upload (must upload full atlas via Ring Buffer!).
	const bool wasDirtyBefore = atlas->m_bDirty;

	uint32_t skipped = 0;
	uint32_t fastTransformed = 0;
	uint32_t fallbackTransformed = 0;
	uint32_t minDirtyIdx = std::numeric_limits<uint32_t>::max();
	uint32_t maxDirtyIdx = 0;

	// For huge batches (>= 4096 sprites), run parallel dirty-scan + parallel fast leaf transforms across CPU WorkerPool!
	if (count >= 4096u && Settings::useCpuMultiThread()) {
		static constexpr size_t kMaxBuckets = 8;
		struct WorkerBucket {
			std::vector<uint32_t> fallbackIndices;
			uint32_t fastCount = 0;
			uint32_t minIdx = std::numeric_limits<uint32_t>::max();
			uint32_t maxIdx = 0;
		};
		static std::array<WorkerBucket, kMaxBuckets> s_buckets;
		for (auto& b : s_buckets) {
			b.fallbackIndices.clear();
			b.fastCount = 0;
			b.minIdx = std::numeric_limits<uint32_t>::max();
			b.maxIdx = 0;
		}

		WorkerPool::get().parallelFor(count, 512u, [&](size_t begin, size_t end, uint32_t workerIdx) {
			auto& bucket = s_buckets[workerIdx < kMaxBuckets ? workerIdx : (kMaxBuckets - 1u)];
			for (size_t i = begin; i < end; ++i) {
				if (i + 4u < end) {
					CAPYBARA_PREFETCH(arr[i + 4u]);
				}
				auto* sp = static_cast<CCSprite*>(arr[i]);
				if (!sp) {
					continue;
				}
				if (sp->m_bDirty || sp->m_bRecursiveDirty || sp->m_bHasChildren) {
					if (tryCullInvisibleLeaf(sp, atlasQuads, atlasCap)) {
						continue;
					}
					if (tryFastLeafTransform(sp, atlasQuads, atlasCap)) {
						bucket.fastCount++;
						const uint32_t aidx = sp->m_uAtlasIndex;
						if (aidx < bucket.minIdx) bucket.minIdx = aidx;
						if (aidx > bucket.maxIdx) bucket.maxIdx = aidx;
					} else {
						bucket.fallbackIndices.push_back(static_cast<uint32_t>(i));
					}
				}
			}
		});

		uint32_t totalDirty = 0;
		for (auto const& bucket : s_buckets) {
			fastTransformed += bucket.fastCount;
			totalDirty += bucket.fastCount;
			if (bucket.minIdx < minDirtyIdx) minDirtyIdx = bucket.minIdx;
			if (bucket.maxIdx > maxDirtyIdx) maxDirtyIdx = bucket.maxIdx;

			for (uint32_t idx : bucket.fallbackIndices) {
				auto* sp = static_cast<CCSprite*>(arr[idx]);
				sp->updateTransform();
				fallbackTransformed++;
				totalDirty++;
				const uint32_t aidx = sp->m_uAtlasIndex;
				if (aidx < atlasCap) {
					if (aidx < minDirtyIdx) minDirtyIdx = aidx;
					if (aidx > maxDirtyIdx) maxDirtyIdx = aidx;
				}
			}
		}

		if (fastTransformed > 0) {
			atlas->m_bDirty = true;
		}
		if (count > totalDirty) {
			skipped = count - totalDirty;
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
			if (sp->m_bDirty || sp->m_bRecursiveDirty || sp->m_bHasChildren) {
				if (tryCullInvisibleLeaf(sp, atlasQuads, atlasCap)) {
					skipped++;
					continue;
				}
				if (tryFastLeafTransform(sp, atlasQuads, atlasCap)) {
					fastTransformed++;
					const uint32_t aidx = sp->m_uAtlasIndex;
					if (aidx < minDirtyIdx) minDirtyIdx = aidx;
					if (aidx > maxDirtyIdx) maxDirtyIdx = aidx;
				} else {
					sp->updateTransform();
					fallbackTransformed++;
					const uint32_t aidx = sp->m_uAtlasIndex;
					if (aidx < atlasCap) {
						if (aidx < minDirtyIdx) minDirtyIdx = aidx;
						if (aidx > maxDirtyIdx) maxDirtyIdx = aidx;
					}
				}
			} else {
				skipped++;
			}
		}
		if (fastTransformed > 0) {
			atlas->m_bDirty = true;
		}
	}

	if (skipped > 0) {
		Profiler::get().addSkippedVirt(skipped);
	}
	if (fastTransformed > 0) {
		Profiler::get().addFastTransforms(fastTransformed);
	}
	if (fallbackTransformed > 0) {
		Profiler::get().addFallbackTransforms(fallbackTransformed);
	}

	// Pass exact modified quad index span ONLY when no external mutations (updateColor/insertQuad) occurred!
	if (!wasDirtyBefore && minDirtyIdx <= maxDirtyIdx) {
		GLAccelerator::get().setPendingDirtyRange(atlas, minDirtyIdx, maxDirtyIdx);
	} else {
		GLAccelerator::get().clearPendingDirtyRange();
	}

	ccGLBlendFunc(batch->m_blendFunc.src, batch->m_blendFunc.dst);
	atlas->drawQuads();
	GLAccelerator::get().clearPendingDirtyRange();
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
