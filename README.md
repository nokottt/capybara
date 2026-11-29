# Capybara

Universal zero-LDM **Hybrid CPU+GPU performance optimizer, OBS Frame Pacer, graphics & benchmark suite** for **Geometry Dash 2.2091** built on **Geode v6.1.0**.

## Features (v0.5.0 — Hybrid Engine)
- **Hardware Auto-Router & `Auto-Tune`**: Automatically detects your GPU vendor/tier, OpenGL capabilities (`GL 4.4` / `GL 3.3`), CPU thread count, and SIMD (`AVX2` / `SSE2`) to pick the optimal profile (`Ultra Hybrid`, `Balanced`, or `Eco / iGPU`).
- **GPU Instanced Particle Renderer (OpenGL 3.3+ / 4.4)**: Offloads particle quad expansion and rotation (`sin/cos`) onto the GPU Vertex Shader via `glDrawArraysInstanced` (32 bytes/particle instead of 96 bytes) with 100% clean OpenGL state restoration.
- **CPU Multi-Thread Worker Pool**: Uses free CPU cores (up to 6 worker threads) to parallelize heavy batch dirty-scans, AVX2 non-temporal VRAM copies, and GPU particle instance packing.
- **Dynamic-Only GPU Persistent Ring Buffer (48 MB VRAM, GL 4.4)**: Detects actively changing batches and particle systems and streams them without `glBufferSubData` stalls, while leaving static UI and layers untouched in their native VBOs (0 bytes copied/frame). Fully compatible with GD's Windows `VAO=0` renderer.
- **Zero Per-Sprite TulipHook Overhead**: Manager-level hooks only — eliminates hook detour overhead on tens of thousands of sprites and guarantees 0% UI/font/object disappearance.
- **OBS Smooth Frame Pacer & Background Idle Throttle**: Raises Windows timer precision to 1ms and enforces rock-solid `60 / 120 / 144 / 240 FPS` frametimes via hybrid sleep + spin-wait for stutter-free OBS recordings, plus optional 30 FPS throttle when unfocused.
- **Graphics Enhancements**: AMD FidelityFX RCAS Contrast-Adaptive Sharpening (`0..100%`) and Hardware Anisotropic Filtering (`Off / 4x / 8x / 16x`).
- **Live Profiler with Frametime Graph (`F8`) & Benchmark Suite (`F9` / `F10`)**: Real-time color-coded frametime graph, per-phase ms breakdown (including GD 2.2 `ShaderLayer`), automated A/B Stress Bench, and 15-second real-level benchmark with clipboard & file export.

## Installation
Download `nokottt.capybara.geode` from GitHub Actions artifacts and place it in your Geometry Dash `geode/mods/` folder.
