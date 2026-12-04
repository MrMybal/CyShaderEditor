---
id: code-editing
title: Édition de code et outils de compilation
description: Modifier les buffers, suivre les diagnostics et inspecter les conversions de shaders.
section: Parcours
parent: overview
order: 2
sourceRevision: 1
---

## Modifier et recompiler {#editing}

Ouvrez les fichiers `.slang`, `.hlsl` ou `.glsl` dans Code. Chaque document possède son éditeur, son historique d’annulation et son indicateur de modification. Les buffers participent à la compilation avant leur enregistrement. F5 demande une recompilation ; la saisie ordinaire utilise un délai de regroupement de 120 ms.

La compilation s’exécute hors du thread d’interface. Un succès fournit du SPIR-V validé et sa réflexion. Un échec fournit des diagnostics tandis que la preview conserve le pipeline valide précédent. Cliquez sur une ligne de Diagnostics pour atteindre le source ; un diagnostic de graphe peut révéler son nœud.

## Serveur de langage {#language-server}

Lorsqu’il est configuré, l’application démarre `slangd` comme processus enfant local et utilise JSON-RPC pour la complétion, le survol, les définitions, les signatures et les diagnostics en direct. Ce service concerne Slang et HLSL. En son absence, les diagnostics compiler et les complétions builtin restent disponibles. GLSL utilise le compilateur et les suggestions builtin plutôt que le serveur Slang.

La complétion s’ouvre pendant la saisie ou avec Ctrl+Space. Survolez un symbole pour obtenir des informations. F12 demande une définition ; Ctrl+Shift+Space demande l’aide de signature. Le serveur et le compilateur peuvent produire des messages différents sur un document incomplet.

## Conversion et SPIR-V {#compiler-output}

Après une compilation valide, ouvrez Cross Compiler / SPIR-V :

- **Cross compiler** : sélectionner Slang, GLSL ou HLSL et exporter le résultat affiché.
- **SPIR-V** : lire le désassemblage ou exporter un binaire `.spv`.
- **Diff O0 / O2** : comparer le désassemblage initial et sa version optimisée pour la performance avec CyUI Diff.
- **Reflection** : examiner le JSON des ressources et interfaces utilisé par la preview.

Les exports sont écrits dans le dossier du projet. Une cible incapable de préserver une interface prise en charge affiche son diagnostic de conversion ; ce message n’est pas un résultat shader exécutable.

## Annotations de paramètres {#annotations}

Ajoutez les métadonnées à côté d’un membre uniform éditable :

```hlsl
[Range(0.1, 4.0)] float uExposure;
float4 uTint; // @color
float uRoughness; // @range(0.02,1.0) @step(0.01)
```

Les attributs Range et Color sont des métadonnées de l’éditeur ; ils sont retirés avant compilation en conservant les lignes. Pour un bloc compact contenant plusieurs membres sur une ligne, utilisez un commentaire nommé tel que `// uExposure @range(0.1,4.0)`. Les valeurs automatiques comme `iTime` et `iResolution` sont identifiées dans Parameters plutôt que présentées comme des sliders ordinaires.
