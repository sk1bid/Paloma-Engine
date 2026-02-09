# Paloma Engine

Paloma Engine is a lightweight, modern C++ graphics engine built for Apple platforms, leveraging the **Metal** API through the `metal-cpp` interface. It focuses on PBR rendering, skeletal animation, and an efficient ECS architecture.

## Project Overview

- **Core Renderer:** Built with Metal 4 features (v26), supporting PBR (Physically Based Rendering) and IBL (Image Based Lighting).
- **Animation System:** Powered by **ozz-animation** for high-performance skeletal animation and skinning.
- **Model Loading:** Uses **tinygltf** for loading GLTF/GLB assets.
- **Entity Component System (ECS):** Uses **EnTT** for flexible and performant entity management.
- **Math Utilities:** Uses Apple's SIMD library and custom math utilities for 3D transformations.
- **Platform:** macOS (primary target), using AppKit for windowing and MTKView for rendering.

## Directory Structure

- `Sources/App/`: Application entry point (`main.cpp`) and macOS-specific integration.
- `Sources/Engine/`: Core engine logic, including the Renderer, Scene management, and asset loaders.
- `Sources/Shaders/`: Metal shader source files (PBR, IBL).
- `Sources/Utility/`: Helper classes for buffer management and Objective-C interop.
- `Libs/`: Third-party libraries (metal-cpp, EnTT, ozz-animation headers, tinygltf, json, stb).
- `Resources/`: Project assets (HDR maps, GLB models, ozz-animation data).

## Building and Running

### Prerequisites
- **Xcode** (latest version recommended) or Command Line Tools.
- macOS with Metal support.

### Build Commands
Currently, the project appears to be structured for Xcode or a custom build system. 

- **TODO:** Identify or create a root `CMakeLists.txt` or `.xcodeproj` if not present.
- **Metal Shaders:** Shaders in `Sources/Shaders/` must be compiled into a `default.metallib` and included in the application bundle.

## Development Conventions

- **Language:** C++17 or later.
- **Memory Management:** Follows the `metal-cpp` memory allocation policy. Use `NS::SharedPtr`, `NS::RetainPtr()`, and `NS::TransferPtr()` for Metal objects to ensure proper reference counting.
- **ECS:** Logic should be implemented as Systems acting on EnTT components where possible.
- **Shaders:** PBR logic is centralized in `PBR.metal`. New shader features should be integrated into the existing material system.
- **Assets:** Place new models in `Resources/` and update `Scene::load` calls in the application logic.

## Key Files
- `Sources/App/main.cpp`: Main entry point and App Delegate.
- `Sources/Engine/Renderer.cpp`: Implementation of the Metal 4 renderer.
- `Sources/Engine/Scene.cpp`: Scene graph and asset loading logic.
- `Sources/Shaders/PBR.metal`: Main PBR shader implementation.
