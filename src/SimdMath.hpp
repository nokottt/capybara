#pragma once

#include <Geode/Geode.hpp>
#include <cstddef>

namespace capybara {

class SimdMath {
public:
	static void detect();
	static bool hasAVX2();
	static char const* simdName();

	// Fast vectorized check whether a sprite's quad vertices are all zeroed
	static bool isQuadZeroed(cocos2d::ccV3F_C4B_T2F_Quad const& q);

	// Fast streaming copy for GPU ring buffer (uses AVX2/SSE2 non-temporal or wide loads where safe)
	static void fastCopyQuads(void* dst, void const* src, size_t byteCount);
};

} // namespace capybara
