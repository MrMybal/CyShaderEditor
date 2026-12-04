---
id: project-format
title: Référence du fichier projet
description: Déclarer passes, chemins d’include, paramètres et textures dans un projet JSON versionné.
section: Référence
parent: overview
order: 6
sourceRevision: 1
---

## Schéma version 1 {#schema}

Un `.cyshaderproj` est un fichier JSON ordinaire. Les chemins relatifs partent de son dossier. Les versions inconnues, noms de passes dupliqués et déclarations invalides sont refusés.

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

## Passes et valeurs {#passes}

Les passes graphiques utilisent `fragment`, un `vertex` optionnel et `entryFragment` / `entryVertex`. Les passes compute utilisent `kind: Compute`, `compute` et `entryCompute`. Les entrées s’appellent `main` par défaut. Un `.cygraph` peut servir de source à une passe nodale.

`previewMode` vaut Frame2D, Mesh3D, UiFrame, ComputeLab ou MultiPass. `defaultLanguage` vaut Slang, GLSL ou HLSL ; les extensions des fichiers sélectionnent le frontend réel. Parameters contient les valeurs scalaires ou vectorielles par défaut. Textures associe les noms de ressources réfléchis aux chemins d’images locales.

`renderTarget` est conservé comme métadonnée du projet. La preview multipasse standard chaîne actuellement les passes dans l’ordre de déclaration, sans interpréter un graphe arbitraire de dépendances entre cibles. Les noms de paramètres du projet sont partagés entre les passes.
