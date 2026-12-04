---
id: graph-editing
title: Graph editing
description: Use the node canvas, execution modes, contexts and custom code variants.
section: Workflows
parent: overview
order: 3
revision: 1
---

## Canvas and panels {#canvas}

Create NodalMaterial, NodalUI or HybridGraphCode, then open Graph Studio. The canvas, palette, inspector, variables and custom-code editor come from CyNodalGraphShader's UI module. Select a node to inspect it, connect compatible pins, and use Undo / Redo for graph transactions. The palette search filters available definitions.

The Generated tab shows the output of the last successful graph build. Save all also serializes the graph. Changes to an open graph update its virtual module for [hybrid shaders](doc:hybrid#graph-module).

```image
{"id":"graph-workspace","src":"assets/hybrid.png","alt":"Hybrid Split with a uniform graph node, a Slang include and the resulting color preview","controls":"minimal"}
```

## Execution and contexts {#contexts}

Dataflow graphs describe value dependencies. Imperative graphs additionally use variables and structured execution. Changing the mode does not construct an execution entry or output contract automatically; keep the graph roots and control flow valid.

Material, PostProcess, UI, Compute and Vfx contexts filter the available nodes and define constraints. Material expects BaseColor, Roughness, Metallic, Normal, Emissive and Opacity. The other builtin contracts use OutColor. Changing a context does not convert an existing graph into the new contract.

The Material preview wrapper provides demonstration lighting. It is not a full OpenPBR material integrator. A Compute or Vfx context also needs a compute pass in the project; selecting a context alone does not change the pass declaration.

## Custom code and LWC {#custom-code}

Custom Code edits the selected custom node's language variants. Supply the variant needed by the target backend. External dependencies are resolved by the project, and incompatible or missing variants produce diagnostics.

SpecLwc and its conversion rules are registered for graph generation. LWC operations preserve the library's semantic types; hardware FP64 and the active graph constraints still govern native-double use. Use the dependency's public API when constructing specialized graph specifications in a host.
