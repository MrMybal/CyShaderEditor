---
id: quickstart
title: Votre premier shader
description: Créer un projet de départ, modifier un paramètre et enregistrer le travail.
section: Guide
parent: overview
order: 1
sourceRevision: 1
---

## Ouvrir un projet {#first-shader}

Lancez l’application. Le premier lancement crée un projet de travail Slang PBR dans `workspace/` auprès de l’exécutable. Ce dossier doit être accessible en écriture. Vous pouvez aussi utiliser File > Open ou glisser un fichier `.cyshaderproj` dans la fenêtre.

1. Choisissez File > New from template > SlangPBR.
2. Attendez l’apparition de la sphère dans Preview & GPU Debug.
3. Modifiez `uTint` ou `uRoughness` dans Parameters. La preview change sans modifier le shader.
4. Ouvrez l’onglet Code et faites une modification. La compilation commence après une courte pause de saisie.
5. Appuyez sur Ctrl+S pour enregistrer les buffers, le graphe et les valeurs des paramètres du projet.

Un template n’est créé que si son projet de travail n’existe pas encore. Le sélectionner de nouveau rouvre la copie de travail existante.

## Choisir un template {#templates}

| Template | Tâche de départ | Preview |
| --- | --- | --- |
| SlangPBR | Éclairage de surface en Slang | Mesh3D |
| GLSLShadertoy | Couleur plein écran pilotée par le temps et les coordonnées | Frame2D |
| HLSLCompute | Écrire une image et un buffer structuré | ComputeLab |
| NodalMaterial | Sorties de matériau issues d’un graphe | Mesh3D |
| NodalUI | Couleur produite par un graphe avec alpha | UiFrame |
| HybridGraphCode | Inclure un module de graphe généré dans du Slang écrit à la main | Frame2D |

## Raccourcis courants {#shortcuts}

| Action | Raccourci |
| --- | --- |
| Tout enregistrer | Ctrl+S |
| Ouvrir | Ctrl+O |
| Palette de commandes | Ctrl+Shift+P |
| Recompiler | F5 |
| Documentation | F1 |
| Complétion | Ctrl+Space |
| Définition | F12 |
| Aide de signature | Ctrl+Shift+Space |

Les actions du serveur de langage concernent Slang/HLSL lorsque `slangd` est disponible. Consultez [Édition de code](doc:code-editing#language-server) pour le fonctionnement sans serveur.
