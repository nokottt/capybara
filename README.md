# Capybara

Universal zero-LDM performance & graphics optimizer for **Geometry Dash 2.2091** built on **Geode v6.1.0**.

## Features (v0.1.0)
- **Built-in Settings UI (`F9`, Main Menu, Options, Pause Menu)**: Clean native Geometry Dash popup with live GPU/OpenGL status, instant toggles, descriptions, and optional particle density control.
- **Live Performance Profiler (`F8`)**: Real-time FPS, 1% Low FPS, Draw Calls, Quads Drawn, and per-phase millisecond timings (`GameUpdate`, `MoveActions`, `AreaActions`, `Visibility`, `BatchDraw`, `Particles`), with Full and Compact modes.
- **Universal GPU Persistent Ring Buffer (`GL_ARB_buffer_storage`)**: Triple-buffered persistent mapped VRAM ring with per-frame `GLsync` fences to eliminate OpenGL `glBufferSubData` stalls. Automatically falls back to Buffer Orphaning on older GPUs.
- **Empty Batch Fast-Path**: Skips empty/invisible `CCSpriteBatchNode` draws before OpenGL state changes.
- **Zero-Alpha & Hidden Sprite Culling**: Skips redundant matrix math and atlas dirtying on already-hidden / zero-opacity sprites (0% LDM).
- **Smart Particle Culling & Optional Density Scaling**: Skips sleeping/invisible/zero-opacity particle systems and optionally scales particle counts for low-end PCs.

## Installation
Download `nokottt.capybara.geode` from GitHub Actions artifacts and place it in your Geometry Dash `geode/mods/` folder.
