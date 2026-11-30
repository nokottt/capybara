#pragma once

#include <Geode/Geode.hpp>
#include <array>
#include <cstdint>

namespace capybara {

class ColorCache {
public:
	static ColorCache& get();

	// Fast lookup for GameToolbox::transformColor(color, hsv)
	// Returns true and writes outColor on cache hit or identity HSV!
	bool tryLookup(cocos2d::ccColor3B const& inColor, cocos2d::ccHSVValue const& hsv, cocos2d::ccColor3B& outColor);
	void store(cocos2d::ccColor3B const& inColor, cocos2d::ccHSVValue const& hsv, cocos2d::ccColor3B const& result);

private:
	ColorCache() = default;

	struct Entry {
		uint64_t keyLo = 0;
		uint64_t keyHi = 0;
		cocos2d::ccColor3B result{ 255, 255, 255 };
		bool valid = false;
	};

	static constexpr size_t CACHE_SIZE = 4096; // Power of 2 (~96 KB, fits inside L2 cache; kills thrashing on 300k-obj levels!)
	std::array<Entry, CACHE_SIZE> m_entries{};

	static void makeKey(cocos2d::ccColor3B const& c, cocos2d::ccHSVValue const& hsv, uint64_t& lo, uint64_t& hi, size_t& slot);
};

} // namespace capybara
