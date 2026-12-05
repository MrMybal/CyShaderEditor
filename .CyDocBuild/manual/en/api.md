---
id: api
title: Embedding the editor
description: Reuse the headless services, Vulkan renderer or CyUI workspace in a C++20 host.
section: Reference
parent: overview
order: 7
revision: 2
---

## Reusable layers {#layers}

| CMake target | Responsibility |
| --- | --- |
| CyShaderEditor::Core | Projects, include resolution, annotations, async builds, LSP and file watching |
| CyShaderEditor::VulkanPreview | Vulkan device/resources, reflected pipelines, readback and IPreviewRenderer adapter |
| CyShaderEditor::WorkspaceUI | Dockable CyUI panels and document/project coordination |

The desktop executable supplies SDL and its ImGui window/renderer backends. A host drawing WorkspaceUI provides an active ImGui frame and a texture upload callback. Core does not require a GPU or a window.

## Compiler dependencies {#compiler-dependencies}

The host needs CyShaderConverter 1.2.0 or later and CyNodalGraphShader 1.0.0 or later with the editor's required modules. After updating dependency sources, rebuild and reinstall their SDKs, then rebuild the editor and its C++ hosts. CyShaderConverter 1.2.0 extends `ConverterConfig`; use matching headers, libraries and runtime DLLs from one build with a compatible CRT/STL ABI.

## Public entry points {#entry-points}

Include headers from `CyShaderEditor/`. These are selected public signatures, not implementation listings:

```cpp
ShaderProject ShaderProject::load(const fs::path&);
void ShaderProject::save(const fs::path&) const;
std::uint64_t ShaderBuildQueue::submit(BuildRequest);
std::optional<CompiledPassArtifact> ShaderBuildQueue::poll();
void VulkanPreviewEngine::submit(std::shared_ptr<const CompiledPassArtifact>);
void VulkanPreviewEngine::configure(PreviewSettings);
std::shared_ptr<const PreviewFrame> VulkanPreviewEngine::latest() const;
```

Keep the include resolver alive for compiler requests. Snapshot it to compile a coherent set of unsaved buffers and graphs. Poll build results on the host's UI/update thread; stale revisions are discarded by the queue. Submit only valid artifacts to the preview engine.

## Workspace and ownership {#workspace-api}

Construct `Workspace` with a writable working directory, an optional slangd path and an upload callback returning the host's `ImTextureID`. Call `draw()` in an active ImGui frame. `openProject()` / `openFile()` select content; `activeCode()` / `setActiveCode()` provide buffer access. `setHelpHandler()` lets the host open a stable documentation page ID.

`VulkanPreviewEngine` implements `CyNodalGraphShader::UI::IPreviewRenderer`. Its returned images require a host upload adapter. `renderOffscreen()` provides a synchronous rendering entry point for tools that do not have a window.

The current volk integration uses a global device dispatch table. Use one autonomous preview engine per process, or adapt device dispatch ownership before embedding several engines concurrently. Keep compiler, resolver and renderer owners alive until their worker threads finish.
