#include "modules/SubstepDecoModule.hpp"
#include "core/Config.hpp"

#include <Geode/modify/GJBaseGameLayer.hpp>
#include <cmath>
#include <unordered_set>

using namespace geode::prelude;

namespace capybara {

namespace {
constexpr unsigned int kMinDecoCountToDefer = 8u;
constexpr uint32_t kMaxIntermediateBatchSteps = 6u;

inline bool isPureVisualDeco(GameObject* obj, std::unordered_set<GameObject*> const& protectedTargets) {
	if (!obj) return false;
	if (protectedTargets.contains(obj)) return false;
	if (obj->m_classType == GameObjectClassType::Effect) return false;
	if (obj->m_isTrigger || obj->m_hasGroupParent || obj->m_hasAreaParent || obj->m_hasGroupParentsString) return false;
	if (obj->m_linkedGroup != 0) return false;
	return obj->m_objectType == GameObjectType::Decoration;
}
} // namespace

SubstepDecoModule& SubstepDecoModule::get() {
	static SubstepDecoModule instance;
	return instance;
}

bool SubstepDecoModule::isActive() const {
	return Settings::useSubstepDecoOpt();
}

void SubstepDecoModule::onLevelExit() {
	m_dirtySplits.clear();
	m_splits.clear();
	m_activeLayer = nullptr;
	m_inIntermediateStep = false;
	m_flushing = false;
	m_interStepStreak = 0;
}

void SubstepDecoModule::onLevelEnter(PlayLayer* pl) {
	onLevelExit();
	m_protectedTargetCount = 0;
	m_deferredMoveCalls = 0;
	m_deferredRotCalls = 0;
	m_flushedCalls = 0;
	m_skippedDecoObjectOps = 0;

	if (!pl) return;
	m_activeLayer = pl;

	// Step 1: Collect every object that appears in ANY 1-object group (pivot/center/camera/follow targets!)
	// Never defer these objects even if they also belong to a large decoration group.
	std::unordered_set<GameObject*> protectedTargets;
	auto collectProtected = [&](std::vector<CCArray*> const& vec) {
		for (auto* arr : vec) {
			if (!arr || !arr->data) continue;
			if (arr->data->num == 1u) {
				if (auto* obj = static_cast<GameObject*>(arr->data->arr[0])) {
					protectedTargets.insert(obj);
				}
			}
		}
	};
	collectProtected(pl->m_groups);
	collectProtected(pl->m_staticGroups);
	collectProtected(pl->m_optimizedGroups);
	m_protectedTargetCount = static_cast<uint32_t>(protectedTargets.size());

	// Step 2: Pre-split group arrays into read-only physicsArr (240Hz) + decoArr (batched on intermediate steps)
	// Never mutates any of Geometry Dash's own m_groups / m_staticGroups / m_optimizedGroups arrays!
	auto scanVector = [&](std::vector<CCArray*> const& vec) {
		for (auto* arr : vec) {
			if (!arr || !arr->data || arr->data->num < kMinDecoCountToDefer) continue;
			if (m_splits.contains(arr)) continue;

			const unsigned int n = arr->data->num;
			unsigned int decoCount = 0;
			for (unsigned int i = 0; i < n; ++i) {
				auto* obj = static_cast<GameObject*>(arr->data->arr[i]);
				if (isPureVisualDeco(obj, protectedTargets)) {
					decoCount++;
				}
			}
			if (decoCount < kMinDecoCountToDefer) continue;

			SplitGroup sp;
			sp.decoArr = CCArray::createWithCapacity(decoCount);
			sp.decoCount = decoCount;
			const unsigned int physCount = n - decoCount;
			if (physCount > 0u) {
				sp.physicsArr = CCArray::createWithCapacity(physCount);
			}

			for (unsigned int i = 0; i < n; ++i) {
				auto* obj = static_cast<GameObject*>(arr->data->arr[i]);
				if (!obj) continue;
				if (isPureVisualDeco(obj, protectedTargets)) {
					sp.decoArr->addObject(obj);
				} else if (sp.physicsArr) {
					sp.physicsArr->addObject(obj);
				}
			}

			m_splits.emplace(arr, std::move(sp));
		}
	};

	scanVector(pl->m_groups);
	scanVector(pl->m_staticGroups);
	scanVector(pl->m_optimizedGroups);

	log::info(
		"[Capybara] SubstepDecoModule indexed {} splittable group arrays ({} protected 1-obj pivot/target objects).",
		m_splits.size(), m_protectedTargetCount
	);
}

void SubstepDecoModule::clearPending() {
	for (auto* sp : m_dirtySplits) {
		if (!sp) continue;
		sp->queued = false;
		sp->hasPendingMove = false;
		sp->pendingDx = 0.0;
		sp->pendingDy = 0.0;
		sp->pendingLockY = false;
		sp->hasPendingRot = false;
		sp->pendingRot = 0.0f;
		sp->rotFinished = false;
	}
	m_dirtySplits.clear();
	m_interStepStreak = 0;
}

void SubstepDecoModule::flushSplitMove(GJBaseGameLayer* layer, SplitGroup& sp) {
	if (!sp.hasPendingMove || !sp.decoArr || !layer) return;
	const double dx = sp.pendingDx;
	const double dy = sp.pendingDy;
	const bool lockY = sp.pendingLockY;
	sp.hasPendingMove = false;
	sp.pendingDx = 0.0;
	sp.pendingDy = 0.0;
	sp.pendingLockY = false;

	if (dx != 0.0 || dy != 0.0) {
		m_flushing = true;
		layer->moveObjects(sp.decoArr, dx, dy, lockY);
		m_flushing = false;
		m_flushedCalls++;
	}
}

void SubstepDecoModule::flushSplitRot(GJBaseGameLayer* layer, SplitGroup& sp) {
	if (!sp.hasPendingRot || !sp.decoArr || !layer) return;
	const float rot = sp.pendingRot;
	const CCPoint pos = sp.rotPos;
	const CCPoint off = sp.rotOffset;
	const bool fin = sp.rotFinished;
	const bool un = sp.rotUnused;
	sp.hasPendingRot = false;
	sp.pendingRot = 0.0f;
	sp.rotFinished = false;

	if (rot != 0.0f || fin) {
		m_flushing = true;
		layer->rotateObjects(sp.decoArr, rot, pos, off, fin, un);
		m_flushing = false;
		m_flushedCalls++;
	}
}

void SubstepDecoModule::flushAllPending(GJBaseGameLayer* layer) {
	if (m_dirtySplits.empty() || !layer) return;
	for (auto* sp : m_dirtySplits) {
		if (!sp) continue;
		sp->queued = false;
		// Preserve exact order: flush move and rotate cleanly
		flushSplitMove(layer, *sp);
		flushSplitRot(layer, *sp);
	}
	m_dirtySplits.clear();
}

void SubstepDecoModule::beginMoveActionsStep(GJBaseGameLayer* layer, bool visibleFrame) {
	if (!layer || layer != m_activeLayer) {
		m_inIntermediateStep = false;
		return;
	}
	if (!Settings::useSubstepDecoOpt()) {
		if (!m_dirtySplits.empty()) {
			flushAllPending(layer);
		}
		m_inIntermediateStep = false;
		m_interStepStreak = 0;
		return;
	}

	if (visibleFrame) {
		// Flush all accumulated intermediate deco moves/rotations BEFORE visible Transform/Rotate/Move runs!
		flushAllPending(layer);
		m_inIntermediateStep = false;
		m_interStepStreak = 0;
	} else {
		// Bound max multi-group move+rotate batching to 6 intermediate steps for sub-pixel fidelity
		if (m_interStepStreak >= kMaxIntermediateBatchSteps) {
			flushAllPending(layer);
			m_interStepStreak = 0;
		}
		m_interStepStreak++;
		m_inIntermediateStep = true;
	}
}

void SubstepDecoModule::endMoveActionsStep(GJBaseGameLayer* layer, bool visibleFrame) {
	m_inIntermediateStep = false;
	if (layer && layer == m_activeLayer && visibleFrame && !m_dirtySplits.empty()) {
		flushAllPending(layer);
	}
}

bool SubstepDecoModule::tryDeferMoveObjects(
	GJBaseGameLayer* layer,
	CCArray* objects,
	double dx,
	double dy,
	bool lockPlayerY
) {
	if (m_flushing || !m_inIntermediateStep || !Settings::useSubstepDecoOpt() || !objects || !layer || layer != m_activeLayer) {
		return false;
	}
	auto it = m_splits.find(objects);
	if (it == m_splits.end()) {
		return false;
	}

	auto& sp = it->second;
	if (sp.physicsArr) {
		m_flushing = true;
		layer->moveObjects(sp.physicsArr, dx, dy, lockPlayerY);
		m_flushing = false;
	}

	// Preserve exact order if this same group had a pending rotation before moving
	if (sp.hasPendingRot) {
		flushSplitRot(layer, sp);
	}

	sp.pendingDx += dx;
	sp.pendingDy += dy;
	sp.pendingLockY = sp.pendingLockY || lockPlayerY;
	sp.hasPendingMove = true;
	if (!sp.queued) {
		sp.queued = true;
		m_dirtySplits.push_back(&sp);
	}

	m_deferredMoveCalls++;
	m_skippedDecoObjectOps += sp.decoCount;
	return true;
}

bool SubstepDecoModule::tryDeferRotateObjects(
	GJBaseGameLayer* layer,
	CCArray* objects,
	float rotation,
	CCPoint position,
	CCPoint offset,
	bool finished,
	bool unused
) {
	if (m_flushing || !m_inIntermediateStep || !Settings::useSubstepDecoOpt() || !objects || !layer || layer != m_activeLayer) {
		return false;
	}
	auto it = m_splits.find(objects);
	if (it == m_splits.end()) {
		return false;
	}

	auto& sp = it->second;
	if (sp.physicsArr) {
		m_flushing = true;
		layer->rotateObjects(sp.physicsArr, rotation, position, offset, finished, unused);
		m_flushing = false;
	}

	// Preserve exact order if this same group had a pending move before rotating
	if (sp.hasPendingMove) {
		flushSplitMove(layer, sp);
	}

	// If rotation pivot/offset moved between substeps, flush previous rotation around old pivot first
	if (sp.hasPendingRot) {
		const bool pivotMoved =
			std::abs(position.x - sp.rotPos.x) > 0.05f ||
			std::abs(position.y - sp.rotPos.y) > 0.05f ||
			std::abs(offset.x - sp.rotOffset.x) > 0.05f ||
			std::abs(offset.y - sp.rotOffset.y) > 0.05f;
		if (pivotMoved) {
			flushSplitRot(layer, sp);
		}
	}

	sp.pendingRot += rotation;
	sp.rotPos = position;
	sp.rotOffset = offset;
	sp.rotFinished = sp.rotFinished || finished;
	sp.rotUnused = unused;
	sp.hasPendingRot = true;

	if (finished) {
		flushSplitRot(layer, sp);
	} else if (!sp.queued) {
		sp.queued = true;
		m_dirtySplits.push_back(&sp);
	}

	m_deferredRotCalls++;
	m_skippedDecoObjectOps += sp.decoCount;
	return true;
}

} // namespace capybara

// Self-contained GJBaseGameLayer moveObjects & rotateObjects hooks owned by SubstepDecoModule
class $modify(CapybaraSubstepDecoLayer, GJBaseGameLayer) {
	void moveObjects(cocos2d::CCArray* objects, double dx, double dy, bool lockPlayerY) {
		if (capybara::SubstepDecoModule::get().tryDeferMoveObjects(this, objects, dx, dy, lockPlayerY)) {
			return;
		}
		GJBaseGameLayer::moveObjects(objects, dx, dy, lockPlayerY);
	}

	void rotateObjects(
		cocos2d::CCArray* objects,
		float rotation,
		cocos2d::CCPoint position,
		cocos2d::CCPoint offset,
		bool finished,
		bool unused
	) {
		if (capybara::SubstepDecoModule::get().tryDeferRotateObjects(this, objects, rotation, position, offset, finished, unused)) {
			return;
		}
		GJBaseGameLayer::rotateObjects(objects, rotation, position, offset, finished, unused);
	}
};
