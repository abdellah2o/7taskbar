# 7taskbar

Une AppBar Win32 en C++20 qui vise à remplacer la barre des tâches de Windows 11 par une barre au comportement et au style de Windows 7 (Aero). Projet personnel, conçu pour fonctionner à côté d'[Open-Shell](https://github.com/Open-Shell/Open-Shell-Menu).

**État : M0 (socle).** L'exécutable n'affiche encore rien et ne modifie rien dans Windows.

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
| M1 | AppBar en verre, zone de travail, barre native masquée et restaurée | à faire |
| M2 | Boutons de tâches | à faire |
| M3 | Apparence Windows 7 | à faire |
| M4 | Regroupement, épingles, menu, glisser-déposer | à faire |
| M5 | Miniatures, Aero Peek | à faire |
| M6 | Horloge, « Afficher le bureau », zone de notification | à faire |
| M7 | Multi-moniteurs, DPI, démarrage, performances | à faire |

## Originalité

Le code et les visuels sont originaux : tout est dessiné par code. Aucune image, icône, aucun son ni aucune ressource de Windows n'est extrait, copié ou embarqué. Les icônes des applications sont demandées à Windows à l'exécution. Le projet n'est ni affilié à Microsoft ni approuvé par Microsoft.

## Licence

[MIT](LICENSE)
