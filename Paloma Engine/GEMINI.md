# Paloma Engine

Paloma Engine is a lightweight, modern C++ graphics engine built for Apple platforms, leveraging the **Metal** API through the `metal-cpp` interface. It focuses on PBR rendering, skeletal animation, and an efficient ECS architecture.

## Architecture & Performance

- **Fast Loader:** Uses **`cgltf`** for high-performance glTF/GLB parsing (~14ms for typical complex scenes).
- **Core Renderer:** Built with Metal 4 features (v26), supporting PBR (Physically Based Rendering) and IBL (Image Based Lighting).
- **Dynamic Skinning:** Renderer features an auto-growing joint buffer to handle skeletons of any complexity (tested up to 200+ joints).
- **Animation System:** Powered by **ozz-animation**. Conversion from glTF to runtime formats is handled via `OzzRuntimeBuilder`.
- **Entity Component System (ECS):** Uses **EnTT** for flexible and performant entity management.
- **Math Utilities:** Uses Apple's SIMD library and custom math utilities for 3D transformations.

## Directory Structure

- `Sources/App/`: Application entry point (`main.cpp`) and macOS-specific integration.
- `Sources/Engine/`: Core engine logic, including the Renderer, Scene management, and asset loaders (`GLTFLoader`, `OzzRuntimeBuilder`).
- `Sources/Shaders/`: Metal shader source files (PBR, IBL).
- `Sources/Utility/`: Helper classes for buffer management and Objective-C interop.
- `Libs/`: Third-party libraries (`metalcpp`, `EnTT`, `ozz-animation`, `cgltf`).
- `Resources/`: Project assets (HDR maps, GLB models, ozz-animation data).

## Development Status

- **Status:** Functional and stable. Skeletal animation and Universal TRS animations (via `cgltf`) are verified.
- **Language:** C++20/23.
- **Build System:** Xcode project (`Paloma Engine.xcodeproj`).
- **Memory Management:** Follows the `metal-cpp` memory allocation policy. Use `NS::SharedPtr`, `NS::RetainPtr()`, and `NS::TransferPtr()` for Metal/Foundation objects.

## Key Files
- `Sources/App/main.cpp`: Main entry point and App Delegate.
- `Sources/Engine/Renderer.cpp`: Metal 4 renderer with dynamic skinning support.
- `Sources/Engine/GLTFLoader.cpp`: Ultra-fast `cgltf`-based loader.
- `Sources/Engine/OzzRuntimeBuilder.cpp`: Bridge between `cgltf` data and Ozz animation runtime.
- `Sources/Shaders/PBR.metal`: Main PBR shader implementation.
