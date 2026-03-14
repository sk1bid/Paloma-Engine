# Paloma Engine - Gemini Context

Paloma Engine is a lightweight, high-performance 3D graphics engine built for macOS, leveraging the **Metal 4** API via the `metal-cpp` interface. It focuses on modern rendering techniques like PBR, IBL, and GPU-driven features within a custom Entity-Component-System (ECS) architecture.

## Latest Achievements & Status

- **Architecture V2 Phase 1 (Completed):** Successfully isolated the Renderer from ECS logic.
    - **Data Bridge:** Implemented `DrawList` and `RenderCommand` structures.
    - **Decoupling:** `Metal4Renderer` is now an execution backend, independent of `entt::registry` or `Scene`.
    - **Modern Metal 4:** Uses `MTL::GPUAddress` for all buffers (vertices, indices, constants) and `MTL::ResourceID` for textures (Bindless).
- **Ultra-Fast Loading:** Uses **`cgltf`** for ~14ms glTF parsing and **`MTKTextureLoader`** for optimized texture creation.
- **Advanced Skinning:** Global auto-growing skinning buffer in the Renderer (1024+ joints). Verified with 200-joint skeletons.
- **Correct Animation:** 100% bone matching using `cgltf` pointer-based hierarchy and **ozz-animation**.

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
