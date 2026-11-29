# Capybara

Universal zero-LDM performance & graphics optimizer for **Geometry Dash 2.2091** built on **Geode v6.1.0**.

## Features (v0.3.0)
- **Built-in 3-Tab Settings UI (`F9`, Main Menu, Options, Pause Menu)**: Clean native Geometry Dash popup (`Performance` | `Graphics` | `Benchmark`) with live GPU / OpenGL / CPU SIMD status bar, `?` info dialogs, instant toggles, and optional particle density control.
- **Built-in A/B & Real-Level Benchmark Suite (`F9` → Benchmark / `F10`)**:
  - **Quick Stress Bench (A/B)**: One-click automated A/B stress scene comparing Stock GD vs Capybara (`Avg FPS`, `1% Low`, `0.1% Low`, `Delta %`), saved to `geode/config/nokottt.capybara/benchmark_latest.txt` and copied to clipboard.
  - **Real Level Benchmark (`F10`)**: 15-second live capture inside any Geometry Dash level with per-phase ms breakdown (`GameUpdate`, `MoveActions`, `AreaActions`, `Visibility`, `BatchDraw`, `Particles`).
- **Live Performance Profiler (`F8`)**: Real-time FPS, 1% Low FPS, Draw Calls, Quads Drawn, skipped virtual/MVP counts, and per-phase millisecond timings, with Full and Compact modes.
- **Cocos2d-x Core Engine Surgery (0% LDM, 0% Gameplay Impact)**:
  - **Devirtualized Prefetch Batch Traverse**: Replaces virtual `CCSprite::updateTransform()` dispatch on clean leaf sprites inside `CCSpriteBatchNode::draw()` with L1 cache prefetching (`_mm_prefetch`).
  - **Shader MVP Matrix Uniform Cache**: Eliminates redundant `kmMat4Multiply` + `glUniformMatrix4fv` uploads when Projection and ModelView matrices haven't changed (auto-skips time-based shaders).
  - **O(N log N) Stable Z-Sort**: Replaces Cocos2d-x quadratic `O(N²)` insertion sort in `CCNode::sortAllChildren()` with `std::stable_sort` for nodes with `>64` children.
- **Universal GPU Persistent Ring Buffer (`GL_ARB_buffer_storage`) + Runtime SIMD (`AVX2` / `SSE2`)**: Triple-buffered 48 MB persistent mapped VRAM ring with per-frame `GLsync` fences and non-temporal streaming stores (`_mm256_stream_si256`), with automatic fallback to Buffer Orphaning on older GPUs.
- **Graphics Enhancements**: AMD FidelityFX RCAS Contrast-Adaptive Sharpening (`0%..100%`) and Hardware Anisotropic Filtering (`Off / 4x / 8x / 16x`).
- **Zero-Alpha Culling, Redundant Opacity Skip & Smart Particle Culling**: Skips redundant work on hidden/zero-opacity sprites and idle particles with zero visual degradation.

## Installation
Download `nokottt.capybara.geode` from GitHub Actions artifacts and place it in your Geometry Dash `geode/mods/` folder.
