# CyShaderEditor 0.1.0

**Development build.** Windows x64 is the validated desktop target. This source distribution does not imply a binary application release or stable status. The documentation reader is a separate component: **CyDoc 0.2.0**.

## Available workflows

- Slang/GLSL/HLSL editing with background compilation, reflection and cross-compilation.
- Dataflow/Imperative panels, custom-code variants, context constraints and LWC specifications.
- Virtual graph modules and explicit numeric shader functions exposed to the node library.
- Fragment, mesh, alpha UI, compute, ordered multipass and previous-frame feedback.
- Reflected controls, CPU preshaders, floating-point pixels, timing plots and captures.
- English/French offline manual with Help/F1 entry points.

## Dependency compatibility

Requires CyShaderConverter 1.2.0 or later and CyNodalGraphShader 1.0.0 or later. Rebuild and reinstall dependency SDKs after source updates, then rebuild all C++ consumers and deploy matching runtime DLLs. CMake checks package versions during configuration.

## Current limits

Presentation uses readback and CPU snapshot allocations. Auto-binding is bounded to stock buffer/2D image contracts, including rgba32f storage images, rather than every Vulkan resource kind. The mesh vertex adapter expects common float inputs. Multiple autonomous renderer devices in one process require dispatch-table changes. Automatic library discovery does not resolve generic or arbitrary overloaded/struct APIs. The glTF importer is not a full animated/transformed asset pipeline. No EXR decoder or precomputed IBL is included. Linux/macOS need separate validation.

See the [manual](Documentation/Documentation.html#/en/preview/limits). There is no separate confirmed-issue list in this version note; report reproducible problems in the [issue tracker](https://github.com/MrMybal/CyShaderEditor/issues).
