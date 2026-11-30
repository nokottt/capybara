#pragma once

#include <Geode/Geode.hpp>
#include <cstddef>

namespace capybara {

class SimdMath {
public:
	static void detect();
	static bool hasAVX2();
	static char const* simdName();

	static bool isQuadZeroed(cocos2d::ccV3F_C4B_T2F_Quad const& q);
	static void fastCopyQuads(void* dst, void const* src, size_t byteCount);
};

} // namespace capybara
