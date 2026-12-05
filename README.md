<table width="100%"><tr>
<td width="300" align="left" valign="top">
<a href="Documentation/Documentation.html#/en/overview">Manual (local HTML)</a><br>
<a href="https://github.com/MrMybal/CyShaderEditor">Repository</a><br><br>
<sub>README</sub><br><a href="README.md">English</a> · <a href="README.fr.md">Français</a>
</td>
<td width="400" align="center" valign="middle"><strong>CyShaderEditor</strong></td>
<td width="300" align="right" valign="top">
<p><sub>Application license</sub><br><a href="LICENSE"><strong>MIT</strong></a></p>
<p><sub>Version</sub><br><a href="VERSION.md"><strong>0.1.0</strong></a><br><strong>DEVELOPMENT BUILD</strong></p>
<p><sub>Windows x64 · build from source</sub></p>
</td></tr></table>

<h1 align="center">CyShaderEditor</h1>

A C++20 shader workbench for graphics programmers and technical artists. Edit Slang, HLSL or GLSL, work with node graphs, and inspect a live Vulkan preview alongside compiled shader output.

> **Development build · 0.1.0** — This source distribution includes the desktop application and reusable libraries. Read the [version notes and current limits](VERSION.md) before integrating it into a production workflow. No prebuilt application download is provided here.

[![Shader code, sphere preview, reflected controls and GPU timings](assets/screenshots/code-ide.png)](assets/screenshots/code-ide.png)

## Code, graphs and a live result

Choose Code IDE, Nodal Studio or Hybrid Split. Background compilation uses debounce; a source error produces diagnostics while retaining the last valid preview pipeline. The editor combines CyUI, CyNodalGraphShader's real node panels and CyShaderConverter's validated SPIR-V, reflection and cross-compilation.

The hybrid workflow resolves `Surface.cygraph` as a virtual `Surface.gen.slang`, `.gen.hlsl` or `.gen.glsl` module. Open graph edits and unsaved shader buffers participate in the next build. Explicit numeric functions from open shader files can also become reusable graph nodes.

[![Hybrid Split with a graph, handwritten Slang and Vulkan output](assets/screenshots/hybrid.png)](assets/screenshots/hybrid.png)

## Features

- **Code:** multiple documents, asynchronous local `slangd`, compiler diagnostics and builtin fallback completion.
- **Graphs:** Dataflow/Imperative, context constraints, custom-code variants and SpecLwc integration.
- **Preview:** fullscreen, mesh, alpha UI, compute, ordered multipass, reflected controls, CPU preshaders and temporal feedback.
- **Inspection:** RGBA32F pixels, HDR/NaN/Inf, channel views, GPU timestamps and PNG/HDR captures.
- **Compiler output:** Slang/GLSL/HLSL translations, SPIR-V assembly, reflection JSON, O0/O2 diff and exports.
- **Help:** complete English/French offline manual generated with **CyDoc reader 0.2.0**, accessible from Help or F1.

ComputeLab displays a compute image and structured-buffer readback through CyUI DataGrid.

[![ComputeLab image and buffer values](assets/screenshots/compute.png)](assets/screenshots/compute.png)

---

## Installation

Windows x64 is the validated desktop target. The stock preview needs a Vulkan 1.3 device with graphics, compute, dynamic rendering and timestamps. Local dependency SDKs are required for a source build; this project does not download or vendor them. Linux/macOS require separate validation.

1. Build from the source instructions below.
2. Keep the executable, compiler/SDL runtime libraries and complete `Documentation/` together.
3. Launch `build/bin/CyShaderEditor.exe`. It creates a writable `workspace/` beside the executable.
4. Choose File > New from template or open a `.cyshaderproj`. F1 opens the local manual without a web server.

## Source, build and required libraries

Use CMake 3.24+, Ninja and a C++20 compiler. Windows supports Clang/lld and MSVC. Supply installed CyShaderConverter 1.2.0 or later / CyNodalGraphShader 1.0.0 or later packages, local CyUI sources, SDL3, Vulkan headers, volk, nlohmann/json and cgltf. `slangd` and validation layers are optional tools.

After updating dependency sources, rebuild and reinstall their SDKs before rebuilding the editor. CyShaderConverter 1.2.0 extends its C++ configuration layout: rebuild all C++ consumers and deploy the matching runtime DLLs together. Updating a checkout alone does not update its installed package.

```sh
git clone https://github.com/MrMybal/CyShaderEditor.git
cd CyShaderEditor
```

<details>
<summary>Windows configuration and dependency paths</summary>

Set these environment variables to your SDK locations:

```powershell
. ./tools/DevShell.ps1
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release `
  -DCMAKE_C_COMPILER=clang-cl -DCMAKE_CXX_COMPILER=clang-cl -DCMAKE_LINKER=lld-link `
  -DCYSHADERCONVERTER_DIR="$env:CYSHADERCONVERTER_DIR" `
  -DCYNODALGRAPHSHADER_DIR="$env:CYNODALGRAPHSHADER_DIR" -DCYUI_DIR="$env:CYUI_DIR" `
  -DEDITOR_SDL_SOURCE="$env:SDL3_SOURCE_DIR" `
  -DEDITOR_VULKAN_HEADERS="$env:VULKAN_SDK/Include" -DEDITOR_VOLK_DIR="$env:VOLK_DIR" `
  -DEDITOR_JSON_INCLUDE_DIR="$env:JSON_INCLUDE_DIR" -DEDITOR_MESH_INCLUDE_DIR="$env:CGLTF_INCLUDE_DIR" `
  -DEDITOR_SLANGD="$env:SLANGD_EXE" -DEDITOR_VALIDATION_DIR="$env:VULKAN_LAYER_DIR" `
  -DCYSHADEREDITOR_BUILD_TESTS=ON
cmake --build build --parallel 8
ctest --test-dir build --output-on-failure
./build/bin/CyShaderEditor.exe
```

Use `SDL3_DIR` instead of `EDITOR_SDL_SOURCE` for an installed SDL package. JSON's directory contains `nlohmann/json.hpp`; cgltf's directory contains `cgltf.h`. Converter/Nodal accept installed prefixes or roots containing `build/install`. Existing sibling checkouts are defaults for Converter, Nodal and CyUI. CMake configuration never downloads dependencies. For MSVC use `cl` and `link`; dependencies need a compatible CRT/STL ABI. Runtime notices are copied to `build/bin/licenses`.

</details>

Reusable targets: `CyShaderEditor::Core`, `CyShaderEditor::VulkanPreview`, `CyShaderEditor::WorkspaceUI`. See the [integration guide](docs/UserAndIntegrationGuide.md) and [public API manual](Documentation/Documentation.html#/en/api).

---

## License

[MIT](LICENSE) — **Copyright (c) 2026 MrMybal CyberAlien**.

| Library · source | License · terms | Use / scope |
| --- | --- | --- |
| CyShaderConverter | [MIT](docs/ThirdPartyLicenses/CyShaderConverter.txt) · [compiler notices](docs/ThirdPartyLicenses/README.md) | Runtime compilation, conversion and reflection; local SDK |
| CyNodalGraphShader | [MIT](docs/ThirdPartyLicenses/CyNodalGraphShader.txt) | Graph model, generator, contexts and panels |
| CyUI | [MIT](docs/ThirdPartyLicenses/CyImgui_Interface.txt) | Widgets and reusable workspace UI |
| Dear ImGui / TextEditor | [MIT](docs/ThirdPartyLicenses/imgui-sdl3.txt) / [MIT](docs/ThirdPartyLicenses/texteditor.txt) | UI backend and code editor |
| Lexilla / Scintilla | [Lexilla](docs/ThirdPartyLicenses/lexilla.txt) / [Scintilla](docs/ThirdPartyLicenses/scintilla.txt) | Editor lexical engines |
| [SDL3](https://github.com/libsdl-org/SDL) | [zlib](docs/ThirdPartyLicenses/SDL3.txt) | Window, input and presentation |
| [volk](https://github.com/zeux/volk) / Vulkan headers | [MIT](docs/ThirdPartyLicenses/volk.txt) / SDK notices | Vulkan loading and build-time API declarations |
| [nlohmann/json](https://github.com/nlohmann/json) / [cgltf](https://github.com/jkuhlmann/cgltf) | [MIT notices](docs/HeaderDependencyLicenses.txt) | Project data and glTF loading |
| [stb](https://github.com/nothings/stb) | [MIT or public domain](docs/ThirdPartyLicenses/stb.txt) | Images and captures |
| JetBrains Mono | [SIL OFL 1.1](docs/ThirdPartyLicenses/jetbrains-mono.txt) | Editor font |
| [CyDoc reader 0.2.0](https://github.com/MrMybal/CyDoc) | [MIT](docs/ThirdPartyLicenses/CyDoc.txt) | Offline manual; Node.js is needed only for generation |

This table indexes principal components. Preserve the complete dependency notices supplied with the SDKs and application; it does not replace them.

## References and links

- [English manual, local HTML reader](Documentation/Documentation.html#/en/overview)
- [Manuel français, lecteur HTML local](Documentation/Documentation.html#/fr/overview)
- [Source repository](https://github.com/MrMybal/CyShaderEditor)
- [Issue tracker](https://github.com/MrMybal/CyShaderEditor/issues)
- [Version notes](VERSION.md)
