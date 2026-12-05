---
id: api
title: Embarquer l’éditeur
description: Réutiliser les services headless, le renderer Vulkan ou le workspace CyUI dans un hôte C++20.
section: Référence
parent: overview
order: 7
sourceRevision: 2
---

## Couches réutilisables {#layers}

| Cible CMake | Responsabilité |
| --- | --- |
| CyShaderEditor::Core | Projets, résolution d’include, annotations, builds asynchrones, LSP et surveillance |
| CyShaderEditor::VulkanPreview | Device/ressources Vulkan, pipelines réfléchis, readback et adaptateur IPreviewRenderer |
| CyShaderEditor::WorkspaceUI | Panneaux CyUI dockables et coordination des documents/projets |

L’exécutable desktop fournit SDL et ses backends ImGui de fenêtre et de rendu. L’hôte de WorkspaceUI fournit une frame ImGui active et un callback d’upload de texture. Core ne requiert ni GPU ni fenêtre.

## Dépendances du compilateur {#compiler-dependencies}

L’hôte utilise CyShaderConverter 1.2.0 ou ultérieur et CyNodalGraphShader 1.0.0 ou ultérieur avec les modules requis par l’éditeur. Après une mise à jour des sources des dépendances, recompilez et réinstallez leurs SDK, puis reconstruisez l’éditeur et ses hôtes C++. CyShaderConverter 1.2.0 étend `ConverterConfig` ; utilisez les headers, bibliothèques et DLL runtime correspondants issus d’un même build avec une ABI CRT/STL compatible.

## Points d’entrée publics {#entry-points}

Incluez les headers de `CyShaderEditor/`. Voici une sélection de signatures publiques, sans listing d’implémentation :

```cpp
ShaderProject ShaderProject::load(const fs::path&);
void ShaderProject::save(const fs::path&) const;
std::uint64_t ShaderBuildQueue::submit(BuildRequest);
std::optional<CompiledPassArtifact> ShaderBuildQueue::poll();
void VulkanPreviewEngine::submit(std::shared_ptr<const CompiledPassArtifact>);
void VulkanPreviewEngine::configure(PreviewSettings);
std::shared_ptr<const PreviewFrame> VulkanPreviewEngine::latest() const;
```

Gardez le résolveur vivant pendant les demandes compiler. Prenez-en un snapshot pour compiler un ensemble cohérent de buffers et graphes non sauvegardés. Récupérez les résultats sur le thread d’interface ou d’update de l’hôte ; la file écarte les révisions obsolètes. Soumettez uniquement des artefacts valides à la preview.

## Workspace et propriété des objets {#workspace-api}

Construisez `Workspace` avec un dossier de travail accessible en écriture, un chemin slangd optionnel et un callback d’upload retournant l’`ImTextureID` de l’hôte. Appelez `draw()` dans une frame ImGui active. `openProject()` / `openFile()` sélectionnent le contenu ; `activeCode()` / `setActiveCode()` donnent accès au buffer. `setHelpHandler()` permet à l’hôte d’ouvrir un ID de page de documentation stable.

`VulkanPreviewEngine` implémente `CyNodalGraphShader::UI::IPreviewRenderer`. Ses images exigent un adaptateur d’upload de l’hôte. `renderOffscreen()` fournit un point d’entrée de rendu synchrone aux outils sans fenêtre.

L’intégration volk actuelle utilise une table globale de dispatch device. Conservez un seul moteur autonome par processus ou adaptez cette propriété avant d’embarquer plusieurs moteurs simultanément. Gardez les propriétaires du compiler, du résolveur et du renderer vivants jusqu’à l’arrêt de leurs workers.
