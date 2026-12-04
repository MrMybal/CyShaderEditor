---
id: troubleshooting
title: Troubleshooting
description: Find the cause of an absent preview, an unresolved graph module or unavailable completion.
section: Guide
parent: overview
order: 8
revision: 1
---

## The preview is absent or unchanged {#preview}

Read Diagnostics and the status in Preview & GPU Debug. Correct compiler errors and wait for a valid result. During an invalid edit, the old pipeline is deliberately retained. An unsupported reflected resource is a different issue from a source syntax error; check the [resource limits](doc:preview#limits).

A Vulkan 1.3 device with graphics, compute, dynamic rendering and timestamps is required by the stock engine. If no suitable device is available, source editing and compilation can still be useful, but a GPU preview cannot be produced.

## Completion or hover is missing {#lsp}

Check the Project status. `slangd connected` indicates an initialized server. If it is unavailable, configure the local executable when building, or put it on the toolchain's search path before configuration. GLSL uses builtin completion and compiler diagnostics. The language server is not required to compile a shader.

## A graph include cannot be resolved {#includes}

Check the spelling of `Surface.gen.slang` and the matching `Surface.cygraph`, then inspect include paths and the including file's directory. Keep the graph's output names consistent with the handwritten caller. An unsaved open buffer takes precedence over its disk file. A newly added dependency may need to be opened or rebuilt explicitly.

## Help does not open {#help}

Keep `Documentation/Documentation.html` and the whole `Documentation/DocData` tree beside the executable. F1 asks the operating system to open a local file URL. Reading needs no web server. If a browser blocks local files, open Documentation.html in a browser that permits that location; an HTTP preview does not establish offline behavior.
