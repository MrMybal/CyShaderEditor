---
id: troubleshooting
title: Dépannage
description: Trouver la cause d’une preview absente, d’un module de graphe introuvable ou d’une complétion indisponible.
section: Guide
parent: overview
order: 8
sourceRevision: 1
---

## La preview est absente ou inchangée {#preview}

Consultez Diagnostics et le statut de Preview & GPU Debug. Corrigez les erreurs compiler puis attendez un résultat valide. Pendant une modification invalide, l’ancien pipeline est volontairement conservé. Une ressource réfléchie non prise en charge est un problème distinct d’une erreur de syntaxe ; consultez les [limites de ressources](doc:preview#limits).

Le moteur standard exige un GPU Vulkan 1.3 avec graphics, compute, dynamic rendering et timestamps. En son absence, l’édition et la compilation restent utiles, mais aucune preview GPU ne peut être produite.

## La complétion ou le survol manque {#lsp}

Vérifiez le statut Project. `slangd connected` indique un serveur initialisé. S’il est absent, configurez l’exécutable local lors de la compilation ou placez-le dans le chemin de recherche de la toolchain avant configuration. GLSL utilise les suggestions builtin et les diagnostics compiler. Le serveur de langage n’est pas obligatoire pour compiler.

## Un include de graphe est introuvable {#includes}

Vérifiez l’orthographe de `Surface.gen.slang` et du `Surface.cygraph` correspondant, puis les chemins d’include et le dossier du fichier parent. Gardez les noms de sorties cohérents avec l’appelant écrit à la main. Un buffer ouvert non sauvegardé prévaut sur son fichier disque. Une nouvelle dépendance peut exiger une ouverture ou une recompilation explicite.

## L’aide ne s’ouvre pas {#help}

Conservez `Documentation/Documentation.html` et tout `Documentation/DocData` auprès de l’exécutable. F1 demande au système d’ouvrir une URL de fichier local. La lecture ne requiert aucun serveur web. Si un navigateur refuse les fichiers locaux, ouvrez Documentation.html dans un navigateur autorisant cet emplacement ; un aperçu HTTP ne valide pas le fonctionnement hors serveur.
