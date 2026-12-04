---
id: preview
title: Preview, parameters and GPU debugging
description: Render graphics or compute shaders, inspect floating-point pixels and capture results.
section: Workflows
parent: overview
order: 5
revision: 1
---

## Preview modes {#modes}

| Mode | Use |
| --- | --- |
| Frame2D | Fullscreen shaders and post-processing; optional previous-frame feedback |
| Mesh3D | Sphere, ShaderBall, cube, plane, torus, or an imported OBJ/GLB/glTF triangle mesh |
| UiFrame | Two-dimensional output composited against an alpha checkerboard |
| ComputeLab | Dispatch a compute shader and inspect its image and structured-buffer values |
| MultiPass | Run declared passes in order and inspect an intermediate output |

Mesh3D uses an orbit camera and a procedural or image-based background. Enter a mesh or environment path and press Enter to load it. The glTF importer reads triangle attributes; animation, skinning and a complete transformed scene pipeline are outside its scope.

```image
{"id":"compute-workspace","src":"assets/compute.png","alt":"ComputeLab showing an image written by HLSL and a DataGrid of structured-buffer readback values","controls":"minimal"}
```

## Reflected parameters {#parameters}

The preview creates descriptor layouts and buffers from converter reflection. Uniform members appear in Parameters, with ranges, colors and texture paths when applicable. Time, resolution, mouse, camera/model matrices, light direction and UI builtins are supplied automatically. CPU preshader expressions are evaluated before upload, and their source parameters remain editable.

Resolution controls the render target. ComputeLab exposes dispatch group counts; zero in X/Y selects counts derived from resolution and the reflected workgroup size. A shader must handle edge threads appropriately. Structured-buffer values are shown as floating-point readback cells.

In MultiPass, the first sampled image without an explicit texture receives the preceding pass output. Select a project pass to inspect that stage. Frame2D's feedback option instead routes the preceding frame to the first sampled image, often named `iChannel0`.

## Inspect and capture {#inspection}

Hover over the preview for pixel/UV coordinates, raw RGBA32F values, luminance, NaN/Inf flags and a 9×9 magnifier. RGB, individual channels, luminance, false-color HDR and NaN/Inf views help inspect values. Normals and UVs use diagnostic shaders; Wireframe depends on the device's non-solid fill support.

GPU timestamps are plotted in microseconds, with per-pass values for a chain. Validation status distinguishes an enabled layer from validation being off. Play, Pause, Step, Reset and Speed control the time supplied to shaders.

PNG and HDR write `capture.png` / `capture.hdr` in the project directory. PNG uses the display transform; HDR keeps floating-point color values.

## Resource and platform limits {#limits}

The stock auto-binding path supports ordinary buffers, push constants, samplers and non-array, non-depth, non-multisampled 2D images. Storage images use rgba32f. Unsupported descriptor kinds, runtime descriptor arrays and incompatible image contracts are rejected while retaining the last available preview. The automatic vertex adapter handles common float scalar/vector inputs; supply a vertex shader for a specialized contract.

Preview dimensions are limited to 2048² and an individual preview buffer to 64 MiB. Presentation uses GPU readback followed by an SDL texture upload, with CPU snapshot allocations. This is not a zero-copy or zero-allocation renderer. No EXR decoder or precomputed IBL pipeline is included. Windows x64 is the validated desktop target; Linux and macOS require separate target validation.
