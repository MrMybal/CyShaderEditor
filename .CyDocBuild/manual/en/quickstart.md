---
id: quickstart
title: Your first shader
description: Create a starter project, change a parameter and save your work.
section: Guide
parent: overview
order: 1
revision: 1
---

## Open a project {#first-shader}

Start the application. The first launch creates a working Slang PBR project in `workspace/` beside the executable. That directory must be writable. You can also use File > Open or drag a `.cyshaderproj` file into the window.

1. Choose File > New from template > SlangPBR.
2. Wait for the sphere to appear in Preview & GPU Debug.
3. Change `uTint` or `uRoughness` in Parameters. The preview updates without editing the shader.
4. Open the Code tab and make an edit. Compilation starts after a short pause in typing.
5. Press Ctrl+S to save the buffers, graph and project parameter values.

A template is created only when its working project does not already exist. Re-selecting it reopens the existing working copy.

## Choose a template {#templates}

| Template | Starting task | Preview |
| --- | --- | --- |
| SlangPBR | Surface lighting in Slang | Mesh3D |
| GLSLShadertoy | Fullscreen color driven by time and coordinates | Frame2D |
| HLSLCompute | Write an image and a structured buffer | ComputeLab |
| NodalMaterial | Material outputs from a node graph | Mesh3D |
| NodalUI | A graph-generated color with alpha | UiFrame |
| HybridGraphCode | Include a generated graph module from handwritten Slang | Frame2D |

## Common shortcuts {#shortcuts}

| Action | Shortcut |
| --- | --- |
| Save all | Ctrl+S |
| Open | Ctrl+O |
| Command palette | Ctrl+Shift+P |
| Rebuild | F5 |
| Documentation | F1 |
| Completion | Ctrl+Space |
| Definition | F12 |
| Signature help | Ctrl+Shift+Space |

Language-server actions apply to Slang/HLSL when `slangd` is available. See [Code editing](doc:code-editing#language-server) for the fallback behavior.
