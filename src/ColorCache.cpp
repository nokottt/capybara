#include "ColorCache.hpp"
#include "Config.hpp"
#include "Profiler.hpp"

#include <bit>

using namespace geode::prelude;

namespace capybara {

ColorCache& ColorCache::get() {
	static ColorCache instance;
	return instance;
}

void ColorCache::makeKey(ccColor3B const& c, ccHSVValue const& hsv, uint64_t& lo, uint64_t& hi, size_t& slot) {
	const uint32_t bh = std::bit_cast<uint32_t>(hsv.h);
	const uint32_t bs = std::bit_cast<uint32_t>(hsv.s);
	const uint32_t bv = std::bit_cast<uint32_t>(hsv.v);
	const uint32_t rgbFlags =
		static_cast<uint32_t>(c.r) |
		(static_cast<uint32_t>(c.g) << 8) |
		(static_cast<uint32_t>(c.b) << 16) |
		(hsv.absoluteSaturation ? (1u << 24) : 0u) |
		(hsv.absoluteBrightness ? (1u << 25) : 0u);

	lo = (static_cast<uint64_t>(bh) << 32) | static_cast<uint64_t>(bs);
	hi = (static_cast<uint64_t>(bv) << 32) | static_cast<uint64_t>(rgbFlags);

	uint64_t h = lo ^ (hi * 0x9E3779B97F4A7C15ull);
	h ^= (h >> 30);
	h *= 0xBF58476D1CE4E5B9ull;
	h ^= (h >> 27);
	slot = static_cast<size_t>(h & (CACHE_SIZE - 1u));
}

bool ColorCache::tryLookup(ccColor3B const& inColor, ccHSVValue const& hsv, ccColor3B& outColor) {
	if (!Settings::useHsvCache()) {
		return false;
	}

	// Instant fast-path for identity HSV (extremely common on unshifted color channels!)
	if (hsv.h == 0.0f && hsv.s == 1.0f && hsv.v == 1.0f && !hsv.absoluteSaturation && !hsv.absoluteBrightness) {
		outColor = inColor;
		Profiler::get().incHsvHit();
		return true;
	}

	uint64_t lo = 0, hi = 0;
	size_t slot = 0;
	makeKey(inColor, hsv, lo, hi, slot);

	auto const& e = m_entries[slot];
	if (e.valid && e.keyLo == lo && e.keyHi == hi) {
		outColor = e.result;
		Profiler::get().incHsvHit();
		return true;
	}
	Profiler::get().incHsvMiss();
	return false;
}

void ColorCache::store(ccColor3B const& inColor, ccHSVValue const& hsv, ccColor3B const& result) {
	if (!Settings::useHsvCache()) {
		return;
	}
	uint64_t lo = 0, hi = 0;
	size_t slot = 0;
	makeKey(inColor, hsv, lo, hi, slot);

	auto& e = m_entries[slot];
	e.keyLo = lo;
	e.keyHi = hi;
	e.result = result;
	e.valid = true;
}

} // namespace capybara
