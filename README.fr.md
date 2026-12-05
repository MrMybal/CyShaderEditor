<table width="100%"><tr>
<td width="300" align="left" valign="top">
<a href="Documentation/Documentation.html#/fr/overview">Manuel (HTML local)</a><br>
<a href="https://github.com/MrMybal/CyShaderEditor">Dépôt</a><br><br>
<sub>README</sub><br><a href="README.md">English</a> · <a href="README.fr.md">Français</a>
</td>
<td width="400" align="center" valign="middle"><strong>CyShaderEditor</strong></td>
<td width="300" align="right" valign="top">
<p><sub>Licence de l’application</sub><br><a href="LICENSE"><strong>MIT</strong></a></p>
<p><sub>Version</sub><br><a href="VERSION.fr.md"><strong>0.1.0</strong></a><br><strong>VERSION DE DÉVELOPPEMENT</strong></p>
<p><sub>Windows x64 · compilation depuis les sources</sub></p>
</td></tr></table>

<h1 align="center">CyShaderEditor</h1>

Un atelier de shaders C++20 pour les programmeurs graphiques et artistes techniques. Modifiez du Slang, HLSL ou GLSL, travaillez avec des graphes nodaux et inspectez une preview Vulkan à côté du résultat compilé.

> **Version de développement · 0.1.0** — Cette distribution source comprend l’application desktop et des bibliothèques réutilisables. Consultez les [notes de version et limites actuelles](VERSION.fr.md) avant une intégration en production. Aucun téléchargement applicatif précompilé n’est proposé ici.

[![Code shader, sphère en preview, contrôles réfléchis et temps GPU](assets/screenshots/code-ide.png)](assets/screenshots/code-ide.png)

## Code, graphes et résultat en direct

Choisissez Code IDE, Nodal Studio ou Hybrid Split. La compilation en arrière-plan regroupe les modifications ; une erreur produit des diagnostics en conservant le dernier pipeline valide. L’éditeur combine CyUI, les vrais panneaux nodaux de CyNodalGraphShader et le SPIR-V validé, la réflexion et les conversions de CyShaderConverter.

Le parcours hybride résout `Surface.cygraph` comme module virtuel `Surface.gen.slang`, `.gen.hlsl` ou `.gen.glsl`. Les modifications du graphe ouvert et les buffers non sauvegardés participent à la compilation suivante. Les fonctions numériques explicites des fichiers ouverts peuvent aussi devenir des nœuds réutilisables.

[![Hybrid Split avec un graphe, du Slang écrit à la main et sa sortie Vulkan](assets/screenshots/hybrid.png)](assets/screenshots/hybrid.png)

## Fonctionnalités

- **Code** : plusieurs documents, `slangd` local asynchrone, diagnostics compiler et complétion builtin de repli.
- **Graphes** : Dataflow/Imperative, contraintes de contexte, variantes de code personnalisé et intégration SpecLwc.
- **Preview** : plein écran, mesh, UI alpha, compute, multipasse ordonné, contrôles réfléchis, preshaders CPU et feedback temporel.
- **Inspection** : pixels RGBA32F, HDR/NaN/Inf, vues de canaux, timestamps GPU et captures PNG/HDR.
- **Compilation** : traductions Slang/GLSL/HLSL, assembleur SPIR-V, réflexion JSON, diff O0/O2 et exports.
- **Aide** : manuel anglais/français complet généré avec **CyDoc reader 0.2.0**, accessible par Help ou F1.

ComputeLab affiche une image compute et les valeurs relues d’un buffer structuré dans CyUI DataGrid.

[![Image et valeurs de buffer dans ComputeLab](assets/screenshots/compute.png)](assets/screenshots/compute.png)

---

## Installation

Windows x64 est la cible desktop validée. La preview standard exige Vulkan 1.3 avec graphics, compute, dynamic rendering et timestamps. Les SDK locaux sont nécessaires pour compiler ; ce projet ne les télécharge pas et ne les intègre pas à ses sources. Linux/macOS demandent une validation distincte.

1. Compilez suivant les instructions source ci-dessous.
2. Conservez ensemble l’exécutable, les bibliothèques runtime compiler/SDL et tout `Documentation/`.
3. Lancez `build/bin/CyShaderEditor.exe`. Il crée un `workspace/` accessible en écriture auprès de l’exécutable.
4. Choisissez File > New from template ou ouvrez un `.cyshaderproj`. F1 ouvre le manuel sans serveur web.

## Sources, compilation et bibliothèques nécessaires

Utilisez CMake 3.24+, Ninja et un compilateur C++20. Windows prend en charge Clang/lld et MSVC. Fournissez les packages installés CyShaderConverter 1.2.0 ou ultérieur / CyNodalGraphShader 1.0.0 ou ultérieur, les sources locales CyUI, SDL3, les headers Vulkan, volk, nlohmann/json et cgltf. `slangd` et les couches de validation sont des outils optionnels.

Après une mise à jour des sources des dépendances, recompilez et réinstallez leurs SDK avant de reconstruire l’éditeur. CyShaderConverter 1.2.0 étend la disposition mémoire de sa configuration C++ : recompilez tous les consommateurs C++ et déployez ensemble les DLL runtime correspondantes. Actualiser le checkout seul ne met pas à jour son package installé.

```sh
git clone https://github.com/MrMybal/CyShaderEditor.git
cd CyShaderEditor
```

<details>
<summary>Configuration Windows et chemins des dépendances</summary>

Définissez ces variables d’environnement vers vos SDK :

```powershell
. ./tools/DevShell.ps1
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release `
  -DCMAKE_C_COMPILER=clang-cl -DCMAKE_CXX_COMPILER=clang-cl -DCMAKE_LINKER=lld-link `
  -DCYSHADERCONVERTER_DIR="$env:CYSHADERCONVERTER_DIR" `
  -DCYNODALGRAPHSHADER_DIR="$env:CYNODALGRAPHSHADER_DIR" -DCYUI_DIR="$env:CYUI_DIR" `
  -DEDITOR_SDL_SOURCE="$env:SDL3_SOURCE_DIR" `
  -DEDITOR_VULKAN_HEADERS="$env:VULKAN_SDK/Include" -DEDITOR_VOLK_DIR="$env:VOLK_DIR" `
  -DEDITOR_JSON_INCLUDE_DIR="$env:JSON_INCLUDE_DIR" -DEDITOR_MESH_INCLUDE_DIR="$env:CGLTF_INCLUDE_DIR" `
  -DEDITOR_SLANGD="$env:SLANGD_EXE" -DEDITOR_VALIDATION_DIR="$env:VULKAN_LAYER_DIR" `
  -DCYSHADEREDITOR_BUILD_TESTS=ON
cmake --build build --parallel 8
ctest --test-dir build --output-on-failure
./build/bin/CyShaderEditor.exe
```

Utilisez `SDL3_DIR` plutôt que `EDITOR_SDL_SOURCE` pour un package SDL installé. Le dossier JSON contient `nlohmann/json.hpp` ; celui de cgltf contient `cgltf.h`. Converter/Nodal acceptent un préfixe installé ou une racine contenant `build/install`. Les checkouts frères existants servent de défaut pour Converter, Nodal et CyUI. CMake ne télécharge aucune dépendance. Pour MSVC, utilisez `cl` et `link` ; les dépendances doivent avoir une ABI CRT/STL compatible. Les notices runtime sont copiées dans `build/bin/licenses`.

</details>

Cibles réutilisables : `CyShaderEditor::Core`, `CyShaderEditor::VulkanPreview`, `CyShaderEditor::WorkspaceUI`. Consultez le [guide d’intégration](docs/UserAndIntegrationGuide.md) et la [référence API du manuel](Documentation/Documentation.html#/fr/api).

---

## Licence

[MIT](LICENSE) — **Copyright (c) 2026 MrMybal CyberAlien**.

| Bibliothèque · sources | Licence · texte | Utilisation / périmètre |
| --- | --- | --- |
| CyShaderConverter | [MIT](docs/ThirdPartyLicenses/CyShaderConverter.txt) · [notices compiler](docs/ThirdPartyLicenses/README.md) | Compilation, conversion et réflexion runtime ; SDK local |
| CyNodalGraphShader | [MIT](docs/ThirdPartyLicenses/CyNodalGraphShader.txt) | Modèle, générateur, contextes et panneaux nodaux |
| CyUI | [MIT](docs/ThirdPartyLicenses/CyImgui_Interface.txt) | Widgets et workspace réutilisable |
| Dear ImGui / TextEditor | [MIT](docs/ThirdPartyLicenses/imgui-sdl3.txt) / [MIT](docs/ThirdPartyLicenses/texteditor.txt) | Backend UI et éditeur de code |
| Lexilla / Scintilla | [Lexilla](docs/ThirdPartyLicenses/lexilla.txt) / [Scintilla](docs/ThirdPartyLicenses/scintilla.txt) | Moteurs lexicaux |
| [SDL3](https://github.com/libsdl-org/SDL) | [zlib](docs/ThirdPartyLicenses/SDL3.txt) | Fenêtre, entrées et présentation |
| [volk](https://github.com/zeux/volk) / headers Vulkan | [MIT](docs/ThirdPartyLicenses/volk.txt) / notices du SDK | Chargement Vulkan et déclarations API |
| [nlohmann/json](https://github.com/nlohmann/json) / [cgltf](https://github.com/jkuhlmann/cgltf) | [Notices MIT](docs/HeaderDependencyLicenses.txt) | Données du projet et chargement glTF |
| [stb](https://github.com/nothings/stb) | [MIT ou domaine public](docs/ThirdPartyLicenses/stb.txt) | Images et captures |
| JetBrains Mono | [SIL OFL 1.1](docs/ThirdPartyLicenses/jetbrains-mono.txt) | Police de l’éditeur |
| [CyDoc reader 0.2.0](https://github.com/MrMybal/CyDoc) | [MIT](docs/ThirdPartyLicenses/CyDoc.txt) | Manuel hors ligne ; Node.js sert uniquement à sa génération |

Ce tableau indexe les principaux composants. Conservez les notices complètes fournies avec les SDK et l’application ; il ne les remplace pas.

## Références et liens

- [Manuel anglais, lecteur HTML local](Documentation/Documentation.html#/en/overview)
- [Manuel français, lecteur HTML local](Documentation/Documentation.html#/fr/overview)
- [Dépôt des sources](https://github.com/MrMybal/CyShaderEditor)
- [Suivi des problèmes](https://github.com/MrMybal/CyShaderEditor/issues)
- [Notes de version](VERSION.fr.md)
