# Paloma Engine - Gemini Context

Paloma Engine is a lightweight, high-performance 3D graphics engine built for macOS, leveraging the **Metal 4** API via the `metal-cpp` interface. It focuses on modern rendering techniques like PBR, IBL, and GPU-driven features within a custom Entity-Component-System (ECS) architecture.

## Latest Achievements & Status

- **Architecture V2 Phase 2 (Completed):** Fully implemented Handle-based resource management and automated Residency Sets.
    - **ResourceManager:** Centralized hub for assets, caching, and automatic Metal 4 memory residency.
    - **Type-safe Handles:** All ECS components now use `TextureHandle`, `MeshHandle`, etc.
- **Game Engine PoC - Air Hockey:**
    - **Advanced AI:** Predictive movement, goal-aiming, and smooth P-regulator control.
    - **macOS Haptics:** Native `NSHapticFeedbackManager` integration for tactile response on collisions.
    - **Stable Physics:** Bullet-proof collision handling using Jolt with CCD and zero-friction sliding.
- **Ultra-Fast Loading:** Optimized glTF parsing and texture streaming (~14ms for complex models).


## Core Renderer Features

- **Metal 4 (GPU Family 4):** Residency sets, argument tables, and reusable command buffers.
- **Explicit Synchronization:** Manual barriers/fences; resources are `untracked` by default.
- **Bindless Rendering:** All resources accessed via indices/addresses in global Argument Tables.
- **PBR & IBL:** Physically Based Rendering with Environment lighting (Reversed-Z depth).
- **Correct Transparency:** Sorts objects by AlphaMode (Opaque -> Mask -> Blend) and uses Back-to-Front depth sorting for blending.

## Directory Structure & Critical Files

- `PALOMA_V2_ROADMAP.md`: **Project Roadmap** (Phases 1-5).
- `Paloma Engine/Sources/ShaderStructures.h`: **Source of Truth** for C++/Metal data layout.
- `Paloma Engine/Sources/Engine/DrawList.hpp`: Container for frame render commands.
- `Paloma Engine/Sources/Engine/Renderer.hpp`: Metal 4 backend execution logic.
- `Paloma Engine/Sources/Engine/SandboxState.cpp`: Main game loop and render command generator.
- `Paloma Engine/Sources/Utility/BufferUtilites.hpp`: RingBuffer and GPU memory management.

## Development Conventions

- **Language:** C++23 (gnu++23). 
- **Namespaces:** Project is migrating to `namespace Paloma`. 
- **Memory:** Strict `metal-cpp` reference counting (`NS::SharedPtr`, `NS::TransferPtr`).
- **Metal 4 Workflow:**
    - Register all resources in `_pResidencySet`.
    - Prefer `MTL::GPUAddress` for buffers in `RenderCommand`.
    - Use `MTL::ResourceID` for textures in `MaterialArguments`.

## Known Issues & Next Steps
- **Current Goal:** Start **Phase 2: ResourceManager**. Replace raw Metal pointers in ECS components with type-safe `Handles`.
- **Validation:** "Ozz: Raw animation validation failed!" (non-critical, animations render correctly).
- **Missing Features:** Dynamic shadows (CSM), Audio system (miniaudio), and High-level Entity API.
