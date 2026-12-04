---
id: preview
title: Preview, paramètres et débogage GPU
description: Rendre des shaders graphiques ou compute, inspecter les pixels flottants et capturer les résultats.
section: Parcours
parent: overview
order: 5
sourceRevision: 1
---

## Modes de preview {#modes}

| Mode | Utilisation |
| --- | --- |
| Frame2D | Shaders plein écran et post-traitement ; feedback optionnel de l’image précédente |
| Mesh3D | Sphère, ShaderBall, cube, plan, tore ou mesh triangulé OBJ/GLB/glTF importé |
| UiFrame | Sortie bidimensionnelle composée sur un damier alpha |
| ComputeLab | Dispatcher un shader compute et inspecter son image et son buffer structuré |
| MultiPass | Exécuter les passes déclarées dans l’ordre et inspecter une sortie intermédiaire |

Mesh3D utilise une caméra orbitale et un fond procédural ou chargé depuis une image. Entrez le chemin du mesh ou de l’environnement puis appuyez sur Entrée pour le charger. L’importeur glTF lit les attributs des triangles ; animation, skinning et pipeline complet de scène transformée ne font pas partie de son périmètre.

```image
{"id":"compute-workspace","src":"assets/compute.png","alt":"ComputeLab avec une image écrite en HLSL et un DataGrid contenant les valeurs relues du buffer structuré","controls":"minimal"}
```

## Paramètres réfléchis {#parameters}

La preview crée les layouts de descripteurs et buffers depuis la réflexion du converter. Les membres uniform apparaissent dans Parameters, avec plages, couleurs et chemins de texture selon les cas. Temps, résolution, souris, matrices caméra/modèle, lumière et builtins UI sont fournis automatiquement. Les expressions preshader CPU sont évaluées avant l’upload et leurs paramètres source restent éditables.

Resolution contrôle la cible de rendu. ComputeLab expose les nombres de groupes de dispatch ; zéro en X/Y les déduit de la résolution et de la taille de groupe réfléchie. Le shader doit traiter correctement les threads de bord. Les valeurs du buffer structuré sont présentées comme des cellules flottantes relues.

En MultiPass, la première image échantillonnée sans texture explicite reçoit la sortie de la passe précédente. Sélectionnez une passe du projet pour inspecter cette étape. L’option de feedback Frame2D route à la place l’image précédente vers la première image échantillonnée, souvent nommée `iChannel0`.

## Inspecter et capturer {#inspection}

Survolez la preview pour afficher coordonnées pixel/UV, valeurs RGBA32F brutes, luminance, indicateurs NaN/Inf et loupe 9×9. Les vues RGB, canaux individuels, luminance, fausses couleurs HDR et NaN/Inf facilitent l’inspection. Normales et UV utilisent des shaders de diagnostic ; Wireframe dépend du remplissage non solide du GPU.

Les timestamps GPU sont tracés en microsecondes, avec des valeurs par passe pour une chaîne. Le statut distingue une couche de validation active d’une validation désactivée. Play, Pause, Step, Reset et Speed contrôlent le temps fourni aux shaders.

PNG et HDR écrivent `capture.png` / `capture.hdr` dans le dossier du projet. PNG utilise la transformation d’affichage ; HDR conserve les couleurs flottantes.

## Limites de ressources et plateformes {#limits}

L’auto-binding standard prend en charge les buffers ordinaires, push constants, samplers et images 2D non array, non depth et non multisamplées. Les storage images sont en rgba32f. Les kinds non pris en charge, tableaux runtime de descripteurs et contrats d’image incompatibles sont refusés en conservant la dernière preview disponible. L’adaptateur vertex automatique traite les entrées float scalaires/vecteurs courantes ; fournissez un vertex shader pour un contrat spécialisé.

La preview est limitée à 2048² et un buffer à 64 Mio. La présentation passe par readback GPU puis upload d’une texture SDL, avec allocations CPU de snapshots. Ce rendu n’est ni zero-copy ni zero-allocation. Aucun décodeur EXR ni pipeline IBL précalculé n’est fourni. Windows x64 est la cible desktop validée ; Linux et macOS demandent une validation distincte.
