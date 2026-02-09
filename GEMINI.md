# Paloma Engine - Gemini Context

Paloma Engine is a lightweight, high-performance 3D graphics engine built for macOS, leveraging the **Metal 4** API via the `metal-cpp` interface. It focuses on modern rendering techniques like PBR, IBL, and GPU-driven features within a custom Entity-Component-System (ECS) architecture.

## Project Overview

- **Core Renderer:** Utilizes Metal 4 (GPU Family 4) features, including residency sets, argument tables, and GPU-driven command buffers.
- **Rendering Techniques:**
    - **Physically Based Rendering (PBR):** Realistic material model (Albedo, Normal, Roughness, Metalness, Occlusion).
    - **Image Based Lighting (IBL):** Environment-based diffuse and specular lighting.
- **Animation System:** Powered by **ozz-animation** for skeletal animation and skinning.
- **ECS Architecture:** Uses **EnTT** for efficient entity management and system-based logic.
- **Asset Loading:** Uses **tinygltf** for GLB/GLTF models and **ModelIO** for USDZ support.
- **Math Utilities:** Combines Apple's SIMD library with custom utilities for 3D transformations.

## Directory Structure

- `Paloma Engine/Sources/App/`: Entry point (`main.cpp`), macOS AppKit integration, and input handling.
- `Paloma Engine/Sources/Engine/`: Core engine logic:
    - `Renderer.cpp`: Metal 4 rendering implementation.
    - `Scene.cpp`: Scene graph, ECS management, and high-level asset loading.
    - `GLTFLoader.cpp` / `OzzLoader.cpp`: Specialized asset loaders.
- `Paloma Engine/Sources/Shaders/`: Metal shader source files (`PBR.metal`, `IBL.metal`).
- `Paloma Engine/Sources/Utility/`: Helper classes for buffers and Objective-C interop.
- `Paloma Engine/Libs/`: Third-party libraries (`metal-cpp`, `EnTT`, `ozz-animation`, `tinygltf`).
- `Paloma Engine/Resources/`: Project assets (HDR maps, GLB models, animations).

## Building and Running

### Prerequisites
- **Xcode** (latest version recommended) on macOS with Metal 4 support.

### Build & Execution
- **Xcode Project:** The primary build system is `Paloma Engine.xcodeproj`.
- **Run Script:** A `run_app.sh` script is available in the root, though it currently points to a hardcoded `DerivedData` path.
- **Shaders:** Shaders must be compiled into a `default.metallib`.

## Logging & Debugging

- **Log Extraction:** The project includes scripts to extract console logs from Xcode's `.xcresult` files:
    - `sync_logs.sh`: Triggers `update_logs.py`.
    - `update_logs.py`: Uses `xcresulttool` to find the latest build/run results in `DerivedData` and writes the console output to `app_run.log`.
- **Environment Variables:** `run_app.sh` sets `MTL_LOG_TO_STDERR=1` and `MTL_LOG_LEVEL=MTLLogLevelDebug` for verbose Metal logging.

## Development Conventions

- **Language:** C++17 or later.
- **Memory Management:** Strictly follows `metal-cpp` reference counting. Use `NS::SharedPtr`, `NS::RetainPtr()`, and `NS::TransferPtr()` for Metal/Foundation objects.
- **ECS:** Logic should be implemented as Systems acting on EnTT components (see `Systems.cpp`).
- **Shaders:** PBR logic is centralized in `PBR.metal`.
- **Assets:** New assets should be placed in `Resources/` and loaded via `Scene::load`.

## Key Files
- `Paloma Engine/Sources/App/main.cpp`: AppKit/MTKView setup.
- `Paloma Engine/Sources/Engine/Renderer.cpp`: Main Metal 4 rendering loop.
- `Paloma Engine/Sources/Engine/Scene.cpp`: Entity and scene state management.
- `Paloma Engine/Sources/Shaders/PBR.metal`: Main fragment shader.
- `Paloma Engine/Sources/ShaderStructures.h`: Shared data structures between C++ and Metal.
