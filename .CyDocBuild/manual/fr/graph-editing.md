---
id: graph-editing
title: Édition nodale
description: Utiliser le canevas, les modes d’exécution, les contextes et les variantes de code personnalisé.
section: Parcours
parent: overview
order: 3
sourceRevision: 1
---

## Canevas et panneaux {#canvas}

Créez NodalMaterial, NodalUI ou HybridGraphCode, puis ouvrez Graph Studio. Le canevas, la palette, l’inspecteur, les variables et l’éditeur de code personnalisé proviennent du module UI de CyNodalGraphShader. Sélectionnez un nœud pour l’inspecter, reliez les pins compatibles et utilisez Undo / Redo pour les transactions du graphe. La recherche de palette filtre les définitions proposées.

L’onglet Generated montre le résultat de la dernière génération valide. Tout enregistrer sérialise également le graphe. Les modifications d’un graphe ouvert actualisent son module virtuel pour les [shaders hybrides](doc:hybrid#graph-module).

```image
{"id":"graph-workspace","src":"assets/hybrid.png","alt":"Hybrid Split avec un nœud uniform, un include Slang et la couleur obtenue dans la preview","controls":"minimal"}
```

## Exécution et contextes {#contexts}

Les graphes Dataflow décrivent les dépendances de valeurs. Les graphes Imperative utilisent aussi des variables et une exécution structurée. Changer de mode ne construit pas automatiquement une entrée d’exécution ni un contrat de sortie ; gardez les racines et le contrôle de flux valides.

Les contextes Material, PostProcess, UI, Compute et Vfx filtrent les nœuds disponibles et définissent des contraintes. Material attend BaseColor, Roughness, Metallic, Normal, Emissive et Opacity. Les autres contrats intégrés utilisent OutColor. Changer de contexte ne convertit pas un graphe existant vers ce contrat.

Le wrapper de preview Material fournit un éclairage de démonstration. Ce n’est pas un intégrateur complet OpenPBR. Un contexte Compute ou Vfx exige aussi une passe compute dans le projet ; choisir un contexte ne modifie pas à lui seul la déclaration de passe.

## Code personnalisé et LWC {#custom-code}

Custom Code modifie les variantes de langage du nœud personnalisé sélectionné. Fournissez la variante demandée par le backend cible. Les dépendances externes sont résolues par le projet ; les variantes absentes ou incompatibles produisent des diagnostics.

SpecLwc et ses règles de conversion sont enregistrés pour la génération. Les opérations LWC préservent les types sémantiques de la bibliothèque ; le support matériel FP64 et les contraintes actives restent déterminants pour les doubles natifs. Utilisez l’API publique de la dépendance pour construire des spécifications spécialisées dans un hôte.
