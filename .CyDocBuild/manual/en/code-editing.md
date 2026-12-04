---
id: code-editing
title: Code editing and compiler tools
description: Edit buffers, follow diagnostics and inspect cross-compiled shader output.
section: Workflows
parent: overview
order: 2
revision: 1
---

## Edit and rebuild {#editing}

Open `.slang`, `.hlsl` or `.glsl` files in Code. Each document has its own editor, undo history and dirty indicator. Buffers participate in compilation before you save them. F5 requests a rebuild, while normal edits use a 120 ms debounce.

Compiler work runs away from the UI thread. A successful build supplies validated SPIR-V and reflection. A failed build supplies diagnostics while the preview retains the previous valid pipeline. Follow a Diagnostics row to the source location; a graph diagnostic can reveal its node.

## Language server {#language-server}

When configured, the application starts `slangd` as a local child process and uses JSON-RPC for completion, hover, definitions, signatures and live diagnostics. Slang and HLSL use this service. A missing server leaves compiler diagnostics and builtin completion available. GLSL uses the compiler and builtin suggestions rather than the Slang language server.

Completion opens while typing or with Ctrl+Space. Hover over a symbol for information. F12 requests a definition; Ctrl+Shift+Space requests signature help. The server and compiler may report different messages for an incomplete edit.

## Cross compiler and SPIR-V {#compiler-output}

After a valid build, open Cross Compiler / SPIR-V:

- **Cross compiler:** select Slang, GLSL or HLSL and export the displayed result.
- **SPIR-V:** read the disassembly or export a `.spv` binary.
- **Diff O0 / O2:** compare the original and performance-optimized disassemblies using CyUI Diff.
- **Reflection:** inspect the resource and interface JSON used by the preview.

Exports are written in the project directory. A target that cannot preserve a supported interface reports its conversion diagnostic; this is not an executable shader result.

## Parameter annotations {#annotations}

Add metadata next to an editable uniform member:

```hlsl
[Range(0.1, 4.0)] float uExposure;
float4 uTint; // @color
float uRoughness; // @range(0.02,1.0) @step(0.01)
```

Range and Color attributes are editor metadata and are removed before compilation while preserving lines. For compact blocks containing several members on one line, use a dedicated named comment such as `// uExposure @range(0.1,4.0)`. Automatic values such as `iTime` and `iResolution` are identified in Parameters rather than exposed as ordinary sliders.
