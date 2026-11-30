#pragma once

#include "core/ModuleRegistry.hpp"
#include <Geode/Geode.hpp>
#include <cstdint>
#include <unordered_map>
#include <vector>

namespace capybara {

class SubstepDecoModule : public IOptimizationModule {
public:
	static SubstepDecoModule& get();

	char const* id() const override { return "substep-deco"; }
	char const* displayName() const override { return "240Hz Pure-Deco Substep Batching"; }
	bool isActive() const override;

	void onLevelEnter(PlayLayer* pl) override;
	void onLevelExit() override;

	// Called from UpdateXRayHooks around GJBaseGameLayer::processMoveActionsStep & PlayLayer::resetLevel
	void beginMoveActionsStep(GJBaseGameLayer* layer, bool visibleFrame);
	void endMoveActionsStep(GJBaseGameLayer* layer, bool visibleFrame);
	void clearPending();

	// Called from GJBaseGameLayer::moveObjects / rotateObjects hooks
	// Returns true if handled (physics ran at 240Hz, pure deco deferred); false -> run vanilla!
	bool tryDeferMoveObjects(
		GJBaseGameLayer* layer,
		cocos2d::CCArray* objects,
		double dx,
		double dy,
		bool lockPlayerY
	);
	bool tryDeferRotateObjects(
		GJBaseGameLayer* layer,
		cocos2d::CCArray* objects,
		float rotation,
		cocos2d::CCPoint position,
		cocos2d::CCPoint offset,
		bool finished,
		bool unused
	);

	// Diagnostics for LevelTelemetry
	uint32_t splitGroupCount() const { return static_cast<uint32_t>(m_splits.size()); }
	uint32_t protectedTargetCount() const { return m_protectedTargetCount; }
	uint64_t deferredMoveCalls() const { return m_deferredMoveCalls; }
	uint64_t deferredRotCalls() const { return m_deferredRotCalls; }
	uint64_t flushedCalls() const { return m_flushedCalls; }
	uint64_t skippedDecoObjectOps() const { return m_skippedDecoObjectOps; }

private:
	SubstepDecoModule() = default;

	struct SplitGroup {
		geode::Ref<cocos2d::CCArray> physicsArr; // Solids, hazards, portals, triggers, group parents, 1-obj targets (always 240Hz!)
		geode::Ref<cocos2d::CCArray> decoArr;    // 100% pure visual decoration (batched across invisible intermediate substeps!)
		uint32_t decoCount = 0;

		bool queued = false;

		bool hasPendingMove = false;
		double pendingDx = 0.0;
		double pendingDy = 0.0;
		bool pendingLockY = false;

		bool hasPendingRot = false;
		float pendingRot = 0.0f;
		cocos2d::CCPoint rotPos{};
		cocos2d::CCPoint rotOffset{};
		bool rotFinished = false;
		bool rotUnused = false;
	};

	void flushSplitMove(GJBaseGameLayer* layer, SplitGroup& sp);
	void flushSplitRot(GJBaseGameLayer* layer, SplitGroup& sp);
	void flushAllPending(GJBaseGameLayer* layer);

	std::unordered_map<cocos2d::CCArray*, SplitGroup> m_splits;
	std::vector<SplitGroup*> m_dirtySplits;
	GJBaseGameLayer* m_activeLayer = nullptr;

	bool m_inIntermediateStep = false;
	bool m_flushing = false;
	uint32_t m_interStepStreak = 0;

	uint32_t m_protectedTargetCount = 0;
	uint64_t m_deferredMoveCalls = 0;
	uint64_t m_deferredRotCalls = 0;
	uint64_t m_flushedCalls = 0;
	uint64_t m_skippedDecoObjectOps = 0;
};

} // namespace capybara
