---
id: hybrid
title: Linking code and graphs
description: Include a generated graph module and expose project functions as reusable nodes.
section: Workflows
parent: overview
order: 4
revision: 1
---

## Use a graph module {#graph-module}

`Surface.cygraph` can be resolved as `Surface.gen.slang`, `Surface.gen.hlsl` or `Surface.gen.glsl`. These modules are generated on demand; they do not need to exist on disk. The HybridGraphCode template uses:

```hlsl
#include "Surface.gen.slang"
[shader("fragment")]
float4 main() : SV_Target {
    GraphInput input = (GraphInput)0;
    GraphOutput result = EvalGraph(input);
    return result.OutColor;
}
```

Slang also accepts `import "Surface.gen.slang";`. GLSL includes require the normal include extension in the handwritten shader; the generated module omits its own `#version`. The virtual HLSL module supplies Vulkan binding attributes.

Edit the graph and wait for a build. The include resolver uses the open graph snapshot, so Ctrl+S is not required for the new result to reach the handwritten shader. Open shader buffers likewise override their saved include contents.

## Expose a code function {#code-functions}

Open a shader file containing an explicit numeric scalar/vector function. Its signature is registered in the graph library and its language's include becomes a dependency of the node. Choose the function from the node palette, connect compatible arguments and use its result in a graph output.

Automatic discovery covers a narrow set of explicit float/half/int/uint functions. Generics, overload selection and arbitrary struct APIs need richer host-authored `ShaderFunction` descriptors. Discovery does not replace compiler type checking, and a function is not automatically translated into missing language variants.

## Resolve dependencies {#resolution}

Resolution checks open buffers, disk files and virtual graph modules using the including file and project include paths. Each compiler request receives a snapshot. Edits to known source files are observed periodically. Open a newly introduced dependency or rebuild explicitly when it was not present when the project was opened.

If the generated GraphInput contains fields, initialize them according to the graph's input contract. Do not copy the empty-input initialization from the starter shader into a graph that requires real scene inputs.
