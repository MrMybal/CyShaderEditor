# CyShaderEditor 0.1.0

**Version de développement.** Windows x64 est la cible desktop validée. Cette distribution source n’implique ni release binaire applicative ni statut stable. Le lecteur de documentation est distinct : **CyDoc 0.2.0**.

## Parcours disponibles

- Édition Slang/GLSL/HLSL avec compilation en arrière-plan, réflexion et conversions.
- Panneaux Dataflow/Imperative, variantes de code personnalisé, contraintes de contexte et spécifications LWC.
- Modules virtuels de graphes et fonctions numériques explicites exposées à la bibliothèque nodale.
- Fragment, mesh, UI alpha, compute, multipasse ordonné et feedback de l’image précédente.
- Contrôles réfléchis, preshaders CPU, pixels flottants, courbes de temps GPU et captures.
- Manuel anglais/français hors ligne avec accès Help/F1.

## Compatibilité des dépendances

Requiert CyShaderConverter 1.2.0 ou ultérieur et CyNodalGraphShader 1.0.0 ou ultérieur. Après une mise à jour des sources, recompilez et réinstallez les SDK des dépendances, puis reconstruisez tous les consommateurs C++ et déployez les DLL runtime correspondantes. CMake contrôle les versions des packages à la configuration.

## Limites actuelles

La présentation utilise du readback et des allocations CPU de snapshots. L’auto-binding se limite aux contrats standard de buffers et d’images 2D, dont les storage images rgba32f, plutôt qu’à tous les kinds Vulkan. L’adaptateur vertex mesh attend des entrées float courantes. Plusieurs devices autonomes dans un processus demandent une adaptation des tables de dispatch. La découverte de fonctions ne résout pas les API génériques, surchargées ou à structures arbitraires. L’importeur glTF n’est pas un pipeline complet d’assets animés ou transformés. Aucun décodeur EXR ni IBL précalculé n’est fourni. Linux/macOS demandent une validation distincte.

Consultez le [manuel](Documentation/Documentation.html#/fr/preview/limits). Ces notes ne contiennent pas de liste distincte de problèmes confirmés ; signalez les cas reproductibles dans le [suivi des problèmes](https://github.com/MrMybal/CyShaderEditor/issues).
