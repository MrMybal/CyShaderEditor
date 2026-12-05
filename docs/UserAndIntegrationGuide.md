# User and integration guide

The illustrated manual is available in [English](../Documentation/Documentation.html#/en/overview) and [French](../Documentation/Documentation.html#/fr/overview). Open `Documentation/Documentation.html` locally after cloning; a GitHub file preview is not the offline reader. Keep the complete `DocData` directory alongside the HTML entry.

## Build dependencies

Use the CMake variables in [README.md](../README.md). CMake consumes local dependencies and never downloads them. Supply installed CyShaderConverter 1.2.0 or later / CyNodalGraphShader 1.0.0 or later prefixes, local CyUI sources, SDL3, Vulkan headers, volk, nlohmann/json and cgltf. A compatible C++20 CRT/STL ABI is required. `EDITOR_SLANGD` and `EDITOR_VALIDATION_DIR` select optional tools.

Rebuild and reinstall dependency SDKs after source updates, then rebuild all editor libraries and hosts. CyShaderConverter 1.2.0 extends `ConverterConfig`; old C++ objects must not be used with the new runtime. Keep installed headers, import/static libraries and runtime DLLs from the same build. CMake reports the selected package versions and rejects Converter packages older than 1.2.0.

## Embedding

```cmake
set(CYSHADEREDITOR_BUILD_TESTS OFF CACHE BOOL "" FORCE)
add_subdirectory(path/to/CyShaderEditor)
target_link_libraries(HostEditor PRIVATE CyShaderEditor::WorkspaceUI)
```

Core contains headless project/compiler/LSP services. VulkanPreview owns an autonomous device and publishes immutable frame snapshots. WorkspaceUI draws in the host's active ImGui frame and receives an upload callback returning its texture's `ImTextureID`. SDL window/backend code is linked only to the executable. The current volk integration requires one autonomous preview engine per process unless the host adapts device dispatch ownership.

`Workspace::setHelpHandler` lets the host open stable page IDs from Help/F1. The desktop constructs a file URI for the bundled `Documentation/Documentation.html` and appends the locale/page fragment. Distribute the complete generated folder.

See the manual's [public API reference](../Documentation/Documentation.html#/en/api). Documentation generation instructions live in [.CyDocBuild/README.md](../.CyDocBuild/README.md), outside the human manual.
