# 7taskbar

Une AppBar Win32 en C++20 qui vise à remplacer la barre des tâches de Windows 11 par une barre au comportement et au style de Windows 7 (Aero). Projet personnel, conçu pour fonctionner à côté d'[Open-Shell](https://github.com/Open-Shell/Open-Shell-Menu).

**État : M6.** La barre en verre remplace la barre native : bouton Démarrer, boutons regroupés par application, épingles, menus, glisser-déposer, miniatures avec aperçu, horloge, « Afficher le bureau » et indicateurs son, réseau et batterie. Les icônes des applications ne sont dans la barre qu’avec une [option expérimentale](docs/m6.md#hébergement-expérimental) ; sinon la flèche fait remonter la barre de Windows. La finition (multi-écrans, démarrage automatique) reste à faire.

## Utiliser

Lancer `build/Release/7taskbar.exe`. Pour quitter : clic droit sur la barre, ou **Ctrl+Alt+Maj+Q**. La barre de Windows est alors rétablie. Fermer TranslucentTB et les outils similaires avant.

Si la barre de Windows ne revient pas :

```powershell
.\build\Release\7taskbar.exe --restore
```

Clic droit sur la barre pour importer vos épingles de Windows ou ouvrir [`config.json`](docs/m4.md#configjson).

Détails : [masquage de la barre native](docs/native-taskbar.md).

## Compiler

Prérequis : Visual Studio 2022 avec la charge de travail « Développement Desktop en C++ » (elle inclut CMake et le SDK Windows). Lancer les commandes depuis « Developer PowerShell for VS 2022 », qui met `cmake` et `ctest` dans le `PATH`.

```powershell
cmake --preset msvc
```

```powershell
cmake --build --preset release
```

```powershell
ctest --preset release
```

L'exécutable est produit dans `build/Release/7taskbar.exe`.

## Feuille de route

| Jalon | Contenu | État |
|---|---|---|
| M0 | Socle : CMake, CI, licence | fait ([note](docs/m0.md)) |
| M1 | AppBar en verre, zone de travail, barre native masquée et restaurée | fait ([note](docs/m1.md)) |
| M2 | Boutons de tâches | fait ([note](docs/m2.md)) |
| M3 | Apparence Windows 7 | fait, pile visible avec M4 ([note](docs/m3.md)) |
| M4 | Regroupement, épingles, menu, glisser-déposer | fait ([note](docs/m4.md)) |
| M5 | Miniatures, Aero Peek | fait ([note](docs/m5.md)) |
| M6 | Horloge, « Afficher le bureau », zone de notification | fait ([note](docs/m6.md), [étude](docs/tray-research.md)) |
| M7 | Multi-moniteurs, DPI, démarrage, performances | à faire |

## Originalité

Le code et les visuels sont originaux : tout est dessiné par code. Aucune image, icône, aucun son ni aucune ressource de Windows n'est extrait, copié ou embarqué. Les icônes des applications sont demandées à Windows à l'exécution. Le projet n'est ni affilié à Microsoft ni approuvé par Microsoft.

## Licence

[MIT](LICENSE)
