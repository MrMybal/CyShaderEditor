---
id: hybrid
title: Relier le code et les graphes
description: Inclure un module de graphe généré et exposer des fonctions du projet comme nœuds réutilisables.
section: Parcours
parent: overview
order: 4
sourceRevision: 1
---

## Utiliser un module de graphe {#graph-module}

`Surface.cygraph` peut être résolu comme `Surface.gen.slang`, `Surface.gen.hlsl` ou `Surface.gen.glsl`. Ces modules sont produits à la demande ; ils n’ont pas besoin d’exister sur disque. Le template HybridGraphCode utilise :

```hlsl
#include "Surface.gen.slang"
[shader("fragment")]
float4 main() : SV_Target {
    GraphInput input = (GraphInput)0;
    GraphOutput result = EvalGraph(input);
    return result.OutColor;
}
```

Slang accepte également `import "Surface.gen.slang";`. Les includes GLSL exigent l’extension d’include habituelle dans le shader écrit à la main ; le module généré omet son propre `#version`. Le module virtuel HLSL fournit les attributs de binding Vulkan.

Modifiez le graphe et attendez la compilation. Le résolveur utilise son snapshot ouvert : Ctrl+S n’est donc pas nécessaire pour que le nouveau résultat atteigne le shader écrit à la main. Les buffers shader ouverts remplacent eux aussi le contenu de leurs includes enregistrés.

## Exposer une fonction du code {#code-functions}

Ouvrez un fichier shader contenant une fonction numérique explicite scalaire ou vectorielle. Sa signature est enregistrée dans la bibliothèque du graphe ; son include dans le langage d’origine devient une dépendance du nœud. Choisissez la fonction dans la palette, connectez des arguments compatibles et utilisez son résultat dans une sortie.

La découverte automatique couvre un ensemble restreint de fonctions float/half/int/uint explicites. Les génériques, la sélection de surcharges et les API de structures arbitraires exigent des descripteurs `ShaderFunction` enrichis par l’hôte. La découverte ne remplace pas le typage du compilateur et ne traduit pas automatiquement les variantes de langage absentes.

## Résoudre les dépendances {#resolution}

La résolution examine les buffers ouverts, les fichiers et les modules virtuels en tenant compte du fichier parent et des chemins d’include. Chaque demande de compilation reçoit un snapshot. Les modifications des fichiers connus sont observées périodiquement. Ouvrez une nouvelle dépendance ou recompilez explicitement si elle n’existait pas à l’ouverture du projet.

Si le GraphInput généré contient des champs, initialisez-les conformément au contrat du graphe. Ne recopiez pas l’initialisation d’entrée vide du template dans un graphe exigeant de vraies entrées de scène.
