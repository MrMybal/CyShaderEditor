---
id: overview
title: CyShaderEditor
description: Modifier du code et des graphes shader, inspecter le résultat compilé et le prévisualiser avec Vulkan.
section: Guide
order: 0
sourceRevision: 1
---

## Commencer ici {#start}

CyShaderEditor est un atelier de shaders C++20 destiné aux programmeurs graphiques et aux artistes techniques. Modifiez du Slang, HLSL ou GLSL, travaillez dans un graphe nodal et observez une preview Vulkan à côté du source. La version 0.1.0 est une version de développement avec les limites décrites dans [Preview et débogage](doc:preview#limits).

Choisissez un [projet de départ](doc:quickstart#templates), puis suivez le parcours [code](doc:code-editing#editing), [graphe](doc:graph-editing#canvas) ou [hybride](doc:hybrid#graph-module). F1 ouvre ce manuel ; Help propose des liens directs vers les principales tâches.

```image
{"id":"workspace","src":"assets/code-ide.png","alt":"CyShaderEditor avec le code shader, une sphère en preview, les paramètres réfléchis et les temps GPU","controls":"minimal"}
```

## Espaces de travail {#workspace}

- **Project** : sélectionner une passe et ouvrir son code ou son graphe.
- **Code / Graph Studio** : modifier le source ou manipuler le graphe courant.
- **Preview & GPU Debug** : choisir un mode, contrôler le temps et inspecter les pixels.
- **Parameters** : modifier les uniforms réfléchis et choisir les chemins des textures.
- **Diagnostics** : suivre les messages du compilateur ou du serveur de langage.
- **Cross Compiler / SPIR-V** : examiner les traductions, l’assembleur et le diff d’optimisation.

Workspace propose les dispositions Code IDE, Nodal Studio et Hybrid Split. Faites glisser l’onglet d’un panneau pour l’ancrer ailleurs. La compilation valide suivante remplace le shader actif ; une modification invalide conserve le pipeline GPU valide précédent.

## Projets et intégration {#projects}

Les projets utilisent le format JSON versionné `.cyshaderproj` et des fichiers shader ordinaires. Les graphes utilisent `.cygraph`. La [référence du projet](doc:project-format#schema) explique passes, paramètres et chemins. Un hôte peut réutiliser [Core, VulkanPreview ou WorkspaceUI](doc:api#layers) indépendamment du backend de fenêtre desktop.
