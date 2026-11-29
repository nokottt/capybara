#pragma once

#include <Geode/Geode.hpp>
#include <cstdint>

namespace capybara {

class EngineSurgery {
public:
	static EngineSurgery& get();

	// Fast devirtualized + multi-threaded dirty scan inside CCSpriteBatchNode::draw()
	// Skips CCLabelBMFont, small UI batches (<64), and manual-sort-dirty batches for 100% safety!
	bool tryFastBatchDraw(cocos2d::CCSpriteBatchNode* batch);

	// Replaces O(N^2) insertion sort in CCNode::sortAllChildren() with exact O(N log N) std::stable_sort
	bool tryFastStableSort(cocos2d::CCNode* node);

private:
	EngineSurgery() = default;
};

} // namespace capybara
