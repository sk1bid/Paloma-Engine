# Paloma Engine - Gemini Context

Paloma Engine is a lightweight, high-performance 3D graphics engine built for macOS, leveraging the **Metal 4** API via the `metal-cpp` interface. It focuses on modern rendering techniques like PBR, IBL, and GPU-driven features within a custom Entity-Component-System (ECS) architecture.

## Latest Achievements & Status

- **Ultra-Fast Loading:** Replaced `tinygltf` with **`cgltf`**. glTF parsing time reduced from ~2.4s to **~14ms** (approx. 170x speedup).
- **Advanced Skinning:** Implemented a **dynamic auto-growing skinning buffer** in the Renderer. Initial capacity is 1024 joints, doubling as needed (verified with complex skeletons like Hummingbird with 200 joints).
- **Correct Animation:** Refactored `OzzRuntimeBuilder` to use `cgltf` pointers. Achieved **100% bone matching** (200 of 200) for skeletal assets.
- **Optimized Textures:** Switched to **`MTKTextureLoader`** for loading raw image bytes directly from glTF buffers, significantly improving load times and Metal compatibility.

## Core Renderer Features

- **Metal 4 (GPU Family 4):** Residency sets, argument tables, and GPU-driven command buffers. 
- **Metal 4 Standards (WWDC 2025):** 
    - **Explicit Synchronization:** All resources are `untracked` by default. Manual barriers/fences are required.
    - **Reusable Command Buffers:** `MTL4CommandBuffer` are decoupled from queues and can be reused after execution.
    - **Argument Tables:** Used for bindless resource management instead of individual `setBuffer/setTexture`.
    - **Residency Sets:** Applied at the `MTL4CommandQueue` level for massive CPU overhead reduction.
- **PBR & IBL:** Physically Based Rendering with Environment lighting (Reversed-Z depth).
- **Animation System:** Powered by **ozz-animation** (Offline to Runtime conversion).
- **ECS Architecture:** Efficient entity management using **EnTT**.

## Directory Structure & Critical Headers

- `Paloma Engine/Sources/ShaderStructures.h`: **Source of Truth** for data layout (C++/Metal).
- `Paloma Engine/Libs/metalcpp/`: Metal-cpp headers (`Metal/`, `Foundation/`, `AppKit/`).
- `Paloma Engine/Libs/cgltf.h`: Primary glTF parser.
- `Paloma Engine/Sources/Engine/Renderer.hpp`: Metal 4 pipeline implementation.
- `Paloma Engine/Sources/Utility/BufferUtilites.hpp`: GPU memory & RingBuffer management.

## Development Conventions

- **Language:** C++20/23 (gnu++23).
- **Memory:** Strict `metal-cpp` reference counting (`NS::SharedPtr`, `NS::RetainPtr`). 
- **Metal 4 Workflow:**
    - Always add new resources to `_pResidencySet`.
    - Use `MTL::ResourceID` for bindless textures in `MaterialArguments`.
    - Command allocators must be reset per-frame (`kMaxFramesInFlight = 3`).
- **Assets:** Scaling for small models (like the bird) is handled at the SceneRoot level (default 10.0x for visibility).
- **Hierarchy:** Uses a pointer-based hierarchy in `cgltf` for stable node mapping.

## Known Issues & Next Steps
- **Validation:** "Ozz: Raw animation validation failed!" occurs but animations render correctly. Needs investigation of sampler data.
- **Optimization:** Further render loop state sorting and Frustum Culling.
