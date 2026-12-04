---
id: project-format
title: Project file reference
description: Declare shader passes, include paths, parameters and textures in a versioned JSON project.
section: Reference
parent: overview
order: 6
revision: 1
---

## Schema version 1 {#schema}

A `.cyshaderproj` is ordinary JSON. Relative paths resolve from its directory. Unknown schema versions, duplicate pass names and invalid pass declarations are rejected.

```json
{
  "version": 1,
  "name": "ColorLab",
  "previewMode": "Frame2D",
  "defaultLanguage": "Slang",
  "includePaths": ["."],
  "defines": [{"name":"USE_COLOR","value":"1"}],
  "graphs": ["Surface.cygraph"],
  "passes": [{
    "name":"MainPass", "kind":"Graphics",
    "fragment":"main.frag.slang", "entryFragment":"main",
    "renderTarget":"Swapchain"
  }],
  "parameters": {"uExposure":1.0,"uTint":[0.85,0.25,0.15,1.0]},
  "textures": {}
}
```

## Passes and values {#passes}

Graphics passes use `fragment`, optional `vertex`, and `entryFragment` / `entryVertex`. Compute passes use `kind: Compute`, `compute` and `entryCompute`. Entry names default to `main`. A `.cygraph` can serve as the source of a graph pass.

`previewMode` is Frame2D, Mesh3D, UiFrame, ComputeLab or MultiPass. `defaultLanguage` is Slang, GLSL or HLSL; actual code-file extensions select the compiler frontend. Parameters contain scalar or vector defaults. Textures map reflected resource names to local image paths.

`renderTarget` is stored as project metadata. The current stock multipass preview chains passes in declaration order rather than interpreting an arbitrary render-target dependency graph. Project-wide parameter names are shared between passes.
