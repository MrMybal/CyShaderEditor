---
id: overview
title: CyShaderEditor
description: Edit shader code and graphs, inspect compiled output, and preview the result with Vulkan.
section: Guide
order: 0
revision: 1
---

## Start here {#start}

CyShaderEditor is a C++20 shader workbench for graphics programmers and technical artists. Edit Slang, HLSL or GLSL, work with a node graph, and inspect a live Vulkan preview alongside the source. Version 0.1.0 is a development build with the limits described in [Preview and debugging](doc:preview#limits).

Choose a [starter project](doc:quickstart#templates), then follow the [code](doc:code-editing#editing), [graph](doc:graph-editing#canvas) or [hybrid](doc:hybrid#graph-module) workflow. F1 opens this manual; Help offers direct links to the main tasks.

```image
{"id":"workspace","src":"assets/code-ide.png","alt":"CyShaderEditor showing shader code, a sphere preview, reflected parameters and GPU timing","controls":"minimal"}
```

## Working areas {#workspace}

- **Project:** select a pass and open its code or graph.
- **Code / Graph Studio:** edit source or manipulate the current graph.
- **Preview & GPU Debug:** choose a preview mode, control time and inspect pixels.
- **Parameters:** edit reflected uniforms and choose texture paths.
- **Diagnostics:** follow compiler or language-server messages.
- **Cross Compiler / SPIR-V:** inspect translations, assembly and the optimization diff.

Workspace offers Code IDE, Nodal Studio and Hybrid Split layouts. Drag a panel tab to dock it elsewhere. The next valid build replaces the running shader; an invalid edit leaves the previous valid GPU pipeline available.

## Projects and integration {#projects}

Projects use the versioned `.cyshaderproj` JSON format and ordinary shader files. Graphs use `.cygraph`. The [project reference](doc:project-format#schema) explains passes, parameters and paths. Hosts can reuse [Core, VulkanPreview or WorkspaceUI](doc:api#layers) independently of the desktop window backend.
