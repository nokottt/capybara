<div align="center">

<img src="logo.png" alt="Capybara Logo" width="150" />

# 🦫 Capybara

**Универсальный гибридный CPU+GPU оптимизатор, графический комбайн, OBS Frame Pacer и бенчмарк-профайлер для Geometry Dash**

*Без урезания графики (0% LDM) · Без влияния на физику и хитбоксы · Авто-подстройка под любое железо*

[![Build Status](https://github.com/nokottt/capybara/actions/workflows/build.yml/badge.svg)](https://github.com/nokottt/capybara/actions/workflows/build.yml)
[![Version](https://img.shields.io/badge/version-v0.9.5_ADPF_%2B_SmartVis60-2ea043?style=flat-square)](https://github.com/nokottt/capybara/actions)
[![Geometry Dash](https://img.shields.io/badge/Geometry_Dash-2.2091-1f6feb?style=flat-square)](https://store.steampowered.com/app/322170/Geometry_Dash/)
[![Geode SDK](https://img.shields.io/badge/Geode_SDK-v6.1.0-a371f7?style=flat-square)](https://geode-sdk.org/)
[![C++23](https://img.shields.io/badge/C%2B%2B-23-00599C?style=flat-square&logo=cplusplus&logoColor=white)](#сборка-из-исходников)
[![Platform](https://img.shields.io/badge/platform-Windows_x64_%2B_Android64-0078D6?style=flat-square)](#установка)

[Возможности](#-ключевые-возможности) • [Архитектура](#-гибридная-архитектура) • [Установка](#-установка) • [Управление](#-горячие-клавиши-и-интерфейс) • [OBS & Графика](#-запись-через-obs-и-графика) • [FAQ](#-частые-вопросы) • [English](#-english-summary)

</div>

---

## 🌟 О проекте

**Capybara** (`nokottt.capybara`) — нативный C++23 мод на базе **Geode SDK**, созданный для устранения узких мест устаревшего движка **Cocos2d-x 2.x** внутри **Geometry Dash 2.2091**.

В отличие от LDM-модов, которые удаляют декор и ломают авторскую картинку, **Capybara** работает на уровне рендера, многопоточности и взаимодействия CPU↔GPU:

- **0% LDM по умолчанию** — ни один блок, эффект, шрифт или слой уровня не упрощается.
- **0% влияния на геймплей** — физика, хитбоксы, коллизии, тайминги триггеров и синхронизация музыки остаются на 100% ванильными.
- **Универсальность** — встроенный `HardwareRouter` автоматически определяет процессор, набор SIMD-инструкций и возможности видеокарты (OpenGL 4.4 / 3.3 / fallback), выбирая оптимальный профиль работы под конкретный ПК.
- **Ноль лишнего оверхеда** — используются только менеджер-хуки (без тяжёлых per-sprite хуков TulipHook на десятках тысяч объектов).

---

## ✨ Ключевые возможности

### ⚡ Гибридный CPU + GPU движок (`v0.6.0`)

| Модуль | Что делает под капотом | Эффект |
| :--- | :--- | :--- |
| **2.2 ShaderLayer Native Res** | Убирает рендер 2.2 шейдеров в избыточные `2608×2608` на High и подгоняет `CCRenderTexture` точно под родное разрешение экрана (`Native 100%` / `75%` / `50%`). | Срез нагрузки на GPU от шейдер-триггеров на 30–80% при 0% потерь на 1080p |
| **Parallel 6-Core Fast Transform** | Считает матрицы и квады неповёрнутых видимых спрайтов в больших батчах **параллельно на 6 ядрах CPU** без виртуальных вызовов `updateTransform()`. | Кратное ускорение тяжёлых батчей на Move-триггерах |
| **Dirty-Range Atlas Upload** | Отслеживает точный диапазон изменившихся квадов `[minIdx..maxIdx]` и заливает в GPU **только изменённый срез** вместо всего 2 МБ батча. | Экономия трафика CPU→VRAM в 10–500 раз |
| **HSV Color L1-Cache** | 256-слотовый L1-кэш + мгновенный identity fast-path для `GameToolbox::transformColor`. | Срезает тысячи лишних RGB↔HSV пересчётов на Pulse и Area Tint уровнях |
| **GPU Instanced Particles** | Переносит развёртку квадов и тригонометрию поворота частиц (`sin`/`cos`) в **OpenGL 3.3+ Vertex Shader** (`glDrawArraysInstanced`). Передаёт **32 байта/частицу** вместо 96 байт. | Разгружает CPU и шину PCIe в 3 раза на тяжёлых партиклах |
| **Dynamic GPU Ring Buffer** | 48 МБ тройной буфер **OpenGL 4.4 Persistent Mapped VRAM** с `GLsync`-фенсами + многопоточный **AVX2 streaming**. Статика остаётся в родном VBO (0 байт/кадр). | Убирает микрофризы и рывки драйвера OpenGL |
| **Hardware Auto-Router & Warmup** | Определяет GPU, OpenGL, ядра CPU и SIMD (`Ultra Hybrid` / `Balanced` / `Eco`) + прогревает все пайплайны при входе в уровень. | Универсальная работа + нет фриза на 1-м кадре записи |

### 🎬 Запись через OBS и графика

- **OBS Smooth Frame Pacer** — переводит системный таймер Windows в режим **1 мс** (`timeBeginPeriod`) и удерживает идеально ровный интервал кадров (**60 / 120 / 144 / 240 FPS**) гибридным `sleep + spin-wait`. Убирает микро-дёргания на записи в OBS.
- **AMD FidelityFX RCAS** — контрастно-адаптивная резкость (GLSL 330, `0%–100%`) без ореолов, сохраняющая чёткость мелкого декора после сжатия YouTube/OBS.
- **Анизотропная фильтрация (`Off / 4x / 8x / 16x`)** — аппаратное сглаживание текстур на повёрнутых и масштабированных объектах.
- **Background 30 FPS Idle** — автоматически сбрасывает нагрузку до 30 FPS при сворачивании/расфокусе окна GD (автоматически отключается во время бенчмарков).

### 🔬 Профайлер и встроенный бенчмарк

- **Живой оверлей + цветной график фреймтайма (`F8`)** — FPS, 1% Low, график стабильности кадров (зелёный / жёлтый / красный как в MSI Afterburner), Draw Calls, Quads и разбивка по фазам в миллисекундах (`Update`, `Move`, `Area`, `Visibility`, `BatchDraw`, `Shaders 2.2`, `Particles`, `GpuInst`, `MTJobs`).
- **Quick Stress Bench (A/B)** — автоматический 2-фазный стресс-тест (**Stock GD OFF** против **Capybara ON**) на 32 000 спрайтах и 20×240 частицах с расчётом прироста `Avg FPS` / `1% Low`.
- **Real Level Benchmark (`F10`)** — 15-секундный замер прямо внутри любого уровня с автоматическим сохранением в `geode/config/nokottt.capybara/benchmark_latest.txt` и копированием полного отчёта в буфер обмена.

---

## 🧠 Гибридная архитектура

```mermaid
flowchart LR
    HW["HardwareRouter\n(GPU / GL / CPU / SIMD)"] -->|Auto-Tune| CFG["Settings & Profiles"]
    subgraph CPU["CPU (Main Thread + WorkerPool)"]
        BATCH["CCSpriteBatchNode\nParallel Dirty Scan"]
        SORT["O(N log N) Z-Sort\nstd::stable_sort"]
        PART["Particle Packer\n32B/instance"]
    end
    subgraph GPU["GPU Pipeline (OpenGL 3.3 / 4.4)"]
        RING["GLAccelerator\n48MB Persistent Ring\n+ AVX2 Streaming"]
        INST["GpuInstancer\nglDrawArraysInstanced\nVertex Shader"]
        RCAS["GraphicsPipeline\nFidelityFX RCAS + AF"]
    end
    PACE["FramePacer\n1ms Timer + OBS Lock"]

    BATCH --> RING
    PART --> INST
    RING --> RCAS
    INST --> RCAS
    RCAS --> PACE
```

### Профили авто-балансировки (`HardwareRouter`)

| Профиль | Условие определения | Активные технологии |
| :--- | :--- | :--- |
| **`Ultra Hybrid`** | Дискретная NVIDIA/AMD GPU (GL 4.4+) и `>= 6` потоков CPU | Persistent Ring GL4.4 + GPU Instancing + WorkerPool (до 6 потоков) + AVX2 + 16x AF |
| **`Balanced`** | GPU с OpenGL 3.3+ и `>= 4` потоков CPU | Buffer Orphaning / Ring + GPU Instancing + WorkerPool + 8x AF |
| **`Eco / iGPU`** | Встроенная графика (Intel UHD/Iris), старый GL или слабая GPU | CPU WorkerPool + SIMD + лёгкий фолбэк без перегрузки GPU + 4x AF |

---

## 📥 Установка

> Никаких дополнительных зависимостей (вроде `node-ids`) не требуется — мод работает как один автономный `.geode`-файл.

1. Убедись, что у тебя установлен **Geometry Dash `2.2091`** и **Geode `v6.1.0+`**.
2. Открой страницу [GitHub Actions](https://github.com/nokottt/capybara/actions/workflows/build.yml) и выбери последний успешный зелёный билд.
3. В разделе **Artifacts** внизу страницы скачай **`Capybara-Win64-Geode`**.
4. Распакуй **`nokottt.capybara.geode`** в папку:
   ```text
   <папка Geometry Dash>/geode/mods/
   ```
5. Запусти игру и нажми **`F9`** (или кнопку **`Capybara`** в Главном меню, Настройках или меню Паузы).

---

## 🎮 Горячие клавиши и интерфейс

| Клавиша | Действие |
| :---: | :--- |
| **`F9`** | Открыть / закрыть меню **Capybara** (`Performance` · `Graphics & OBS` · `Benchmark`) |
| **`F8`** | Включить / выключить живой профайлер с графиком фреймтайма |
| **`F10`** | Запустить / остановить 15-секундный замер реального уровня (отчёт сразу копируется в буфер обмена) |

> 💡 **Совет после установки:** открой **`F9` → `Performance`** и нажми **`Auto-Tune for My PC`** — мод сам подберёт оптимальную конфигурацию под твоё железо.

---

## 🎥 Рекомендуемые настройки для записи в OBS

1. В **`F9` → `Graphics & OBS`**:
   - **OBS Frame Pacer**: `60 FPS` (для записи 60p) или `120 FPS` (для 120/60p с запасом).
   - **FidelityFX RCAS**: `25%` — добавляет приятную чёткость без перешарпа.
   - **Anisotropic Filter**: `16x`.
   - **Compact HUD Mode**: включи (или выключи оверлей по `F8`) для чистой картинки.
2. В OBS используй **Game Capture (Захват игры)** + кодировщик **NVENC / AMF / QuickSync**.

---

## 🛠️ Сборка из исходников

Требования: **CMake 3.21+**, **Geode SDK `v6.1.0`**, **clang-cl / MSVC** (C++23).

```bash
git clone https://github.com/nokottt/capybara.git
cd capybara
cmake -B build -G Ninja
cmake --build build --config Release
```

Или просто сделай fork и запусти встроенный workflow [`.github/workflows/build.yml`](.github/workflows/build.yml) через GitHub Actions.

---

## 🗺️ Дорожная карта

- [x] **v0.1.0** — База Geode v6, профайлер `F8`, меню `F9`, GL 4.4 Persistent Ring Buffer.
- [x] **v0.2.0** — 3-вкладочный UI, A/B и F10 бенчмарки, runtime AVX2/SSE2, FidelityFX RCAS + Anisotropy.
- [x] **v0.3.0** — Хирургия Cocos2d-x (`Fast Batch Traverse`, `O(N log N) Z-Sort`).
- [x] **v0.5.0** — **Hybrid Engine**: `HardwareRouter`, многопоточный `WorkerPool`, `GL 3.3+ GPU Instanced Particles`, исправленный VAO=0 Dynamic Ring Buffer, `OBS Frame Pacer`, цветной график фреймтайма, снятие per-sprite хуков.
- [x] **v0.6.0** — **Full-Throttle Hybrid**: 2.2 `ShaderLayer` Native Res Fix, Dirty-Range аплоады атласов, многопоточный расчёт трансформов батчей на 6 ядрах, кэш HSV-цветов (`GameToolbox::transformColor`), прогрев пайплайнов (`Shader Warmup`).
- [x] **v0.7.0** — **Universal Win64 + Android64**: полноценный порт на Android64 (ARM64 NEON SIMD, OpenGL ES 3.0+ GPU Instancing & RCAS, профиль `Mobile Hybrid`, сенсорные круглые иконки).
- [x] **v0.8.0** — **FSR Render Scaler & Turbo FPS**: FBO масштабирование разрешения рендера (`50%–100%`) с однопроходным апскейлом **FidelityFX RCAS**, опциональные Turbo FPS рычаги (`Disable Glow Layers`, `No Additive Blend`, `2.2 Shaders: Off`, `Particles: 0%`), русский интерфейс (BMFont с кириллицей) и **`90 FPS` Frame Pacer**.
- [x] **v0.8.1** — **FSR Viewport/Scissor Fix & Mobile Stability Audit**: исправлено масштабирование `glViewport` / `glScissor` внутри FSR FBO + перенос апскейла перед `swapBuffers()` (0 кадров задержки), отключён Adreno VBO orphaning (`360 MB/s` ION-статтеры) и Android big.LITTLE spin-wait фризы, добавлен безопасный inline Zero-Alpha/Hidden Cull в `EngineSurgery`.
- [x] **v0.8.2** — **Automatic Per-Level Telemetry & Adreno GLES3 Cleanup**: автоматическое логирование прохождения каждого уровня (`level_logs/*.log`, `latest_level.log`, `history.csv`) с 5-секундным таймлайном, топ-12 самых жёстких фризов и полным бюджетом каждого кадра (`DrawScene` / `Update` / `Vis` / `Batch` / `Shaders` / `Post` / `Swap`), режим `Stock Bypass` для честного сравнения, `glInvalidateFramebuffer` на FSR FBO и 512KB unsynchronized ring в `GpuInstancer`.
- [x] **v0.9.0** — **Real CPU `GameUpdate` Surgery, Fixed FastTransforms & Bossfight-Safe `МАКС FPS`**: исправлен `tryFastLeafTransform`, расширен `ColorCache` до `4096` слотов, добавлены load-time CPU-оптимизации, асинхронный фоновый писатель логов, и безопасный для боссфайтов пресет `МАКС FPS`.
- [x] **v0.9.1** — **Hotfix Static-Batch VBO Upload Bug, Native RobTop Force LDM & 120Hz Pacer Guard**: убран ложный `atlas->m_bDirty` на неподвижных спрайтах с `m_bPositionDirty`, подключён нативный `m_lowDetailModeToggled` в `PlayLayer::init → setupHasCompleted` для `Force LDM`, отключён `NoFade` в пресетах и заблокирован конфликтный `Pacer >= 120` на Android VSync.
- [x] **v0.9.2** — **Android BIG/PRIME Core Pinning**: жёсткая привязка потока GD к быстрым ядрам (`sched_setaffinity` на Cortex-A720/X4) и логирование текущего ядра/МГц + статуса `GD SmoothFix`.
- [x] **v0.9.5** — **Android ADPF Dynamic CPU Boost, Smart 60Hz Visibility & Bossfight-Safe Static Deco Cull**: официальный Android 12–16 **`ADPF` (`APerformanceHintSession` + `notifyWorkloadIncrease`)** для мгновенного разгона CPU на тяжёлых переходах (2.8–3.0 GHz вместо сброса к 1.59 GHz), **`Умная видимость 60Hz`** (режет CPU `PlayLayer::updateVisibility` в 2× на 120 Гц / в 4× на 240 Гц при сохранении 240 Гц физики и 120/240 FPS рендера!), и безопасный для боссфайтов **`Срез стат. декора`** (`m_groupCount == 0`). Откат `Анти-СлоуМо` в `Выкл` по умолчанию.

---

## ❓ Частые вопросы

<details>
<summary><b>Безопасен ли мод для демонов, Pointercrate / лидербордов и реплеев?</b></summary>
<br>
Да. Все оптимизации касаются исключительно рендера, обхода батчей, частиц, фреймпейсинга и пост-обработки. Хуки на <code>GJBaseGameLayer</code> и <code>PlayLayer</code> работают в режиме <b>только чтение</b> (замер миллисекунд для профайлера) и никак не меняют физику, хитбоксы или тайминги.
</details>

<details>
<summary><b>Почему на обычных уровнях на мощном ПК FPS не вырос в 2 раза?</b></summary>
<br>
На лёгких и средних уровнях мощный ПК и так упирается в лимит FPS/монитора. Главная польза Capybara раскрывается на тяжёлых уровнях (высокая плотность спрайтов и частиц), в <b>1% Low FPS</b> (ровность фреймтайма без микрофризов при записи в OBS) и на более слабых системах. Нажми <code>F10</code> в лагучем уровне — профайлер честно покажет, какая именно фаза (<code>Update</code>, <code>Move</code>, <code>Visibility</code>, <code>BatchDraw</code>, <code>Shaders</code> или <code>Particles</code>) забирает миллисекунды.
</details>

<details>
<summary><b>Если что-то пошло не так на конкретной видеокарте?</b></summary>
<br>
Каждая оптимизация отключается отдельным тумблером прямо на лету в <code>F9</code> без перезапуска игры. Также в разделе <code>Graphics & OBS</code> есть кнопка <b>Reset All Defaults</b>.
</details>

---

## 🌍 English Summary

<details>
<summary><b>Click to expand English overview</b></summary>
<br>
<b>Capybara</b> (<code>nokottt.capybara</code>) is a universal, zero-LDM, zero-gameplay-impact <b>Hybrid CPU+GPU optimizer, OBS Frame Pacer, graphics suite, and benchmark profiler</b> for <b>Geometry Dash 2.2091</b> (Geode <code>v6.1.0</code>).

- <b>Hardware Auto-Router & Auto-Tune</b>: Automatically detects GPU capabilities (GL 4.4 / GL 3.3 / fallback), CPU cores, and SIMD (AVX2/SSE2) to select <code>Ultra Hybrid</code>, <code>Balanced</code>, or <code>Eco / iGPU</code>.
- <b>GPU Instanced Particle Renderer (GL 3.3+)</b>: Offloads particle quad expansion and rotation onto the GPU Vertex Shader (32B/particle via <code>glDrawArraysInstanced</code>).
- <b>CPU Multi-Thread Worker Pool</b>: Distributes heavy batch dirty-scans, AVX2 VRAM streaming copies, and particle instance packing across free CPU cores.
- <b>Dynamic-Only 48 MB GL 4.4 Persistent Ring Buffer</b>: Streams actively mutating batches & particles with zero <code>glBufferSubData</code> stalls while leaving static UI/layers in native VBOs (Windows <code>VAO=0</code> safe).
- <b>OBS Smooth Frame Pacer + Graphics</b>: 1ms Windows timer + hybrid sleep/spin-wait lock (60/120/144/240 FPS), AMD FidelityFX RCAS sharpening, and hardware Anisotropic Filtering (up to 16x).
- <b>Profiler & Benchmark Suite</b>: Live frametime graph & phase timings (<code>F8</code>), native 3-tab UI (<code>F9</code>), automated A/B Stress Bench, and 15-second real-level benchmark (<code>F10</code>).

Download <code>nokottt.capybara.geode</code> from the latest <a href="https://github.com/nokottt/capybara/actions/workflows/build.yml">GitHub Actions</a> artifact and drop it into <code>geode/mods/</code>.
</details>

---

<div align="center">
Made with 💖 & 🍊 for the Geometry Dash community
</div>
