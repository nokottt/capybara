#include "SimdMath.hpp"
#include "Config.hpp"

#include <cstring>

#if defined(_MSC_VER) && (defined(_M_X64) || defined(_M_IX86))
#include <intrin.h>
#include <immintrin.h>
#define CAPYBARA_X86_SIMD 1
#define CAPYBARA_ARM_NEON 0
#elif defined(__aarch64__) || defined(_M_ARM64)
#include <arm_neon.h>
#define CAPYBARA_X86_SIMD 0
#define CAPYBARA_ARM_NEON 1
#else
#define CAPYBARA_X86_SIMD 0
#define CAPYBARA_ARM_NEON 0
#endif

namespace capybara {

namespace {
bool g_detected = false;
bool g_hasAVX2 = false;
bool g_hasSSE2 = false;
bool g_hasNEON = false;
} // namespace

void SimdMath::detect() {
	if (g_detected) {
		return;
	}
	g_detected = true;

#if CAPYBARA_X86_SIMD
	int info[4] = { 0, 0, 0, 0 };
	__cpuid(info, 0);
	int maxLeaf = info[0];

	if (maxLeaf >= 1) {
		__cpuid(info, 1);
		g_hasSSE2 = (info[3] & (1 << 26)) != 0;
		bool hasOSXSAVE = (info[2] & (1 << 27)) != 0;
		bool hasAVX = (info[2] & (1 << 28)) != 0;

		if (hasOSXSAVE && hasAVX && maxLeaf >= 7) {
			unsigned long long xcr0 = _xgetbv(0);
			bool ymmEnabled = (xcr0 & 0x6) == 0x6;
			if (ymmEnabled) {
				int ext[4] = { 0, 0, 0, 0 };
				__cpuidex(ext, 7, 0);
				g_hasAVX2 = (ext[1] & (1 << 5)) != 0;
			}
		}
	}
#elif CAPYBARA_ARM_NEON
	// All AArch64 (ARM64) CPUs guarantee 128-bit Advanced SIMD (NEON)
	g_hasNEON = true;
#endif
}

bool SimdMath::hasAVX2() {
	if (!g_detected) {
		detect();
	}
	return g_hasAVX2;
}

char const* SimdMath::simdName() {
	if (!g_detected) {
		detect();
	}
	if (g_hasAVX2) return "AVX2";
	if (g_hasNEON) return "NEON";
	if (g_hasSSE2) return "SSE2";
	return "Scalar";
}

bool SimdMath::isQuadZeroed(cocos2d::ccV3F_C4B_T2F_Quad const& q) {
	return (q.tl.vertices.x == 0.f) & (q.tl.vertices.y == 0.f) &
	       (q.tr.vertices.x == 0.f) & (q.tr.vertices.y == 0.f) &
	       (q.bl.vertices.x == 0.f) & (q.bl.vertices.y == 0.f) &
	       (q.br.vertices.x == 0.f) & (q.br.vertices.y == 0.f);
}

#if CAPYBARA_X86_SIMD
#if defined(__clang__)
__attribute__((target("avx2")))
#endif
static void avx2StreamCopy(uint8_t* d, uint8_t const* s, size_t byteCount) {
	size_t i = 0;
	for (; i + 128 <= byteCount; i += 128) {
		__m256i v0 = _mm256_loadu_si256(reinterpret_cast<__m256i const*>(s + i));
		__m256i v1 = _mm256_loadu_si256(reinterpret_cast<__m256i const*>(s + i + 32));
		__m256i v2 = _mm256_loadu_si256(reinterpret_cast<__m256i const*>(s + i + 64));
		__m256i v3 = _mm256_loadu_si256(reinterpret_cast<__m256i const*>(s + i + 96));
		_mm256_stream_si256(reinterpret_cast<__m256i*>(d + i), v0);
		_mm256_stream_si256(reinterpret_cast<__m256i*>(d + i + 32), v1);
		_mm256_stream_si256(reinterpret_cast<__m256i*>(d + i + 64), v2);
		_mm256_stream_si256(reinterpret_cast<__m256i*>(d + i + 96), v3);
	}
	if (i < byteCount) {
		std::memcpy(d + i, s + i, byteCount - i);
	}
	_mm_sfence();
}
#elif CAPYBARA_ARM_NEON
static void neonCopyQuads(uint8_t* d, uint8_t const* s, size_t byteCount) {
	size_t i = 0;
	for (; i + 64 <= byteCount; i += 64) {
		uint8x16_t v0 = vld1q_u8(s + i);
		uint8x16_t v1 = vld1q_u8(s + i + 16);
		uint8x16_t v2 = vld1q_u8(s + i + 32);
		uint8x16_t v3 = vld1q_u8(s + i + 48);
		vst1q_u8(d + i, v0);
		vst1q_u8(d + i + 16, v1);
		vst1q_u8(d + i + 32, v2);
		vst1q_u8(d + i + 48, v3);
	}
	if (i < byteCount) {
		std::memcpy(d + i, s + i, byteCount - i);
	}
}
#endif

void SimdMath::fastCopyQuads(void* dst, void const* src, size_t byteCount) {
#if CAPYBARA_X86_SIMD
	if (Settings::useSimdParticles() && hasAVX2() && byteCount >= 256 && (reinterpret_cast<uintptr_t>(dst) & 31u) == 0) {
		avx2StreamCopy(static_cast<uint8_t*>(dst), static_cast<uint8_t const*>(src), byteCount);
		return;
	}
#elif CAPYBARA_ARM_NEON
	if (Settings::useSimdParticles() && byteCount >= 128) {
		neonCopyQuads(static_cast<uint8_t*>(dst), static_cast<uint8_t const*>(src), byteCount);
		return;
	}
#endif
	std::memcpy(dst, src, byteCount);
}

} // namespace capybara
