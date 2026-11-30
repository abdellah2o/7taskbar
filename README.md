# 7taskbar

Une AppBar Win32 en C++20 qui vise à remplacer la barre des tâches de Windows 11 par une barre au comportement et au style de Windows 7 (Aero). Projet personnel, conçu pour fonctionner à côté d'[Open-Shell](https://github.com/Open-Shell/Open-Shell-Menu).

**État : les jalons M0 à M7 sont développés.** Le contrôle manuel final reste à faire : voir [la liste](docs/controle-final.md). Essayé sur une seule machine (Windows 11 build 26300, un écran à 125 %).

La barre remplace la barre native sur l'écran principal : bouton Démarrer, boutons regroupés par application, épingles, menus, glisser-déposer, miniatures avec aperçu, horloge, « Afficher le bureau » et indicateurs son, réseau et batterie. Les icônes des applications ne sont dans la barre qu'avec une [option expérimentale](docs/m6.md#hébergement-expérimental) ; sinon la flèche fait remonter la barre de Windows.

## Utiliser

Lancer `build/Release/7taskbar.exe`. Garder `7taskbar-garde.exe` dans le même dossier : il rétablit la barre de Windows si 7taskbar est arrêté de force. Pour quitter : clic droit sur la barre, ou **Ctrl+Alt+Maj+Q**. La barre de Windows est alors rétablie. Fermer TranslucentTB et les outils similaires avant.

Si la barre de Windows ne revient pas :

```powershell
.\build\Release\7taskbar.exe --restore
```

Clic droit sur la barre pour importer vos épingles de Windows ou ouvrir [`config.json`](docs/m4.md#configjson).

## Commandes

| Commande | Effet |
|---|---|
| `7taskbar.exe` | lance la barre (une seule instance) |
| `7taskbar.exe --restore` | ferme la barre et rétablit celle de Windows |
| `7taskbar.exe --enable-startup` | lance 7taskbar à l'ouverture de session |
| `7taskbar.exe --disable-startup` | retire ce démarrage |

## config.json

`%APPDATA%\7taskbar\config.json`, relu à chaud.

| Clé | Défaut | Effet |
|---|---|---|
| `barHeight` | 40 | hauteur de la barre (30 à 80) |
| `iconSize` | 32 | taille des icônes (16 à 48) |
| `labels` | `false` | petites icônes avec le titre des fenêtres |
| `startZoneWidth` | 56 | zone du bouton Démarrer (0 le masque) |
| `startButton` | `"auto"` | `"auto"` : image du bouton personnalisé d'Open-Shell s'il y en a une, sinon l'orbe ; `"orb"` : toujours l'orbe |
| `backdrop` | `"clear"` | `"clear"` : fond d'écran net à travers la barre ; `"blur"` : fond d'écran flouté |
| `blurRadius` | 12 | intensité du flou de `"blur"` (0 = net, jusqu'à 64) ; voir [docs/flou.md](docs/flou.md) |
| `barOpacity` | 0 | teinte, ombre et reflet (0 à 100) ; `"blur"` et 100 donnent le verre façon Aero |
| `color` | `"auto"` | couleur de Windows, ou `"#RRGGBB"` ; visible seulement si `barOpacity` dépasse 0 |
| `thumbnails` | `true` | miniatures au survol |
| `aeroPeek` | `true` | aperçu d'une fenêtre ou du bureau |
| `systemIcons` | `true` | indicateurs son, réseau, batterie |
| `experimentalTrayHost` | `false` | héberge les icônes des applications (**non documenté**) |
| `trayVisibleIcons` | 4 | icônes hébergées dans la barre |
| `pins` | `[]` | applications épinglées ([format](docs/m4.md#configjson)) |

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
| M7 | Multi-moniteurs, DPI, démarrage, performances | fait, DPI et écrans non essayés ([note](docs/m7.md)) |

## Originalité

Le code et les visuels sont originaux : tout est dessiné par code. Aucune image, icône, aucun son ni aucune ressource de Windows n'est extrait, copié ou embarqué. Les icônes des applications sont demandées à Windows à l'exécution. Le projet n'est ni affilié à Microsoft ni approuvé par Microsoft.

## Licence

[MIT](LICENSE)
