# 7taskbar

Une AppBar Win32 en C++20 qui vise à remplacer la barre des tâches de Windows 11 par une barre au comportement et au style de Windows 7 (Aero). Projet personnel, conçu pour fonctionner à côté d'[Open-Shell](https://github.com/Open-Shell/Open-Shell-Menu).

**État : les jalons M0 à M7 sont développés.** Le contrôle manuel final reste à faire : voir [la liste](docs/controle-final.md). Essayé sur une seule machine (Windows 11 build 26300, un écran à 125 %).

La barre remplace la barre native sur l'écran principal : bouton Démarrer, boutons regroupés par application, épingles, menus, glisser-déposer, miniatures avec aperçu, horloge, « Afficher le bureau » et indicateurs son, réseau et batterie. Les icônes des applications ne sont dans la barre qu'avec une [option expérimentale](docs/m6.md#hébergement-expérimental) : celles que Windows affiche sont dans la barre, les autres dans le panneau de la flèche. Ce panneau a toujours une icône qui fait remonter la barre de Windows.

Depuis M7 :
- **fond réglable** : flou calculé par 7taskbar, d'intensité réglable, sur le fond d'écran et sur les fenêtres que l'on fait passer sous la barre, à la fréquence de l'écran ; ou vraie transparence nette ; le panneau des miniatures prend le même fond ([détails](docs/flou.md)) ;
- **Open-Shell** : la barre peut reprendre l'image du bouton Démarrer personnalisé d'Open-Shell et la couleur de son menu ([détails](docs/m1.md#image-du-bouton-démarrer-reprise-dopen-shell-30112026)) ;
- **jeux en plein écran** : la barre reste cachée pendant la partie et revient avec la touche Windows ou à la fermeture du jeu ([détails](docs/m7.md#correctif--barre-invisible-avec-la-touche-windows-dans-un-jeu-plein-écran-30112026)) ;
- correctifs : « Afficher le bureau » ne cache plus la barre, icônes des applications empaquetées sans liseré, nom de la connexion dans l'infobulle du réseau, indicateurs plus fins avec une ombre diffuse ;
- **fenêtre Paramètres** : régler la barre sans éditeur de texte ([détails](docs/m7.md#fenêtre-paramètres-01122026)) ;
- mémoire divisée par deux environ (45 Mo au démarrage, voir [flou.md](docs/flou.md#mémoire)).

## Utiliser

Lancer `build/Release/7taskbar.exe`. Garder `7taskbar-garde.exe` dans le même dossier : il rétablit la barre de Windows si 7taskbar est arrêté de force. Pour quitter : clic droit sur la barre, ou **Ctrl+Alt+Maj+Q**. La barre de Windows est alors rétablie. Fermer TranslucentTB et les outils similaires avant.

Si la barre de Windows ne revient pas :

```powershell
.\build\Release\7taskbar.exe --restore
```

Clic droit sur la barre → **Paramètres…** pour régler la barre sans éditeur de texte (ou `7taskbar.exe --settings`). La case **Lancer 7taskbar à l'ouverture de session Windows** (groupe Démarrage) active ou retire le lancement automatique, même s'il a été désactivé dans le Gestionnaire des tâches. Le même menu importe vos épingles de Windows ou ouvre [`config.json`](docs/m4.md#configjson).

### Icône
`7taskbar.exe` porte l'orbe bleue « 7 », dessinée par code comme le reste : `assets/7taskbar.ico` est produit par `build\Release\render_preview.exe --ico assets\7taskbar.ico` (8 tailles, de 16 à 256 px) et intégré par `src/7taskbar.rc`. Le régénérer après une retouche de l'orbe.

## Commandes

| Commande | Effet |
|---|---|
| `7taskbar.exe` | lance la barre (une seule instance) |
| `7taskbar.exe --restore` | ferme la barre et rétablit celle de Windows |
| `7taskbar.exe --enable-startup` | lance 7taskbar à l'ouverture de session |
| `7taskbar.exe --disable-startup` | retire ce démarrage |
| `7taskbar.exe --settings` | ouvre les paramètres de la barre lancée |

## config.json

### La fenêtre Paramètres
Clic droit sur la barre → **Paramètres…**, ou `7taskbar.exe --settings` : toutes les clés ci-dessous sauf les épingles, avec des listes déroulantes pour les choix fermés (fond, bouton Démarrer, couleur), des curseurs pour les nombres, des cases à cocher pour les options et le sélecteur de couleur de Windows pour une couleur personnalisée. Les réglages sans effet dans l'état choisi sont grisés (intensité du flou en mode net, par exemple). **Appliquer** ou **OK** enregistre et applique tout de suite ; les épingles, les clés inconnues et l'ordre du fichier sont gardés (les commentaires sont perdus, comme pour tout enregistrement par 7taskbar).

### Où il se trouve
`%APPDATA%\7taskbar\config.json` (collez ce chemin dans l'Explorateur). Le fichier est créé au premier épinglage ou par le clic droit sur la barre → « Ouvrir config.json ». Il est relu automatiquement environ une seconde après chaque enregistrement : inutile de relancer 7taskbar.

Le dépôt contient [config.example.json](config.example.json) : toutes les clés, avec leurs valeurs par défaut. Il suffit de le copier à cet emplacement sous le nom `config.json`, puis de modifier ce que l'on veut.

```json
{
  "barHeight": 40,
  "iconSize": 28,
  "startZoneWidth": 56,
  "startButton": "auto",
  "color": "auto",
  "backdrop": "blur",
  "barOpacity": 60,
  "blurRadius": 4,
  "labels": false,
  "thumbnails": true,
  "aeroPeek": true,
  "systemIcons": true,
  "experimentalTrayHost": false,
  "pins": []
}
```

### Règles générales
- Une clé absente prend sa valeur par défaut : le fichier peut ne contenir que ce que l'on change.
- Un nombre hors bornes est ramené dans les bornes ; une valeur d'un mauvais type ou inconnue est ignorée (valeur par défaut).
- Un fichier invalide (JSON cassé) est ignoré : la dernière configuration valide reste en place, et le fichier n'est jamais écrasé.
- Les tailles sont en unités indépendantes de l'échelle d'affichage : à 125 %, 40 donne 50 pixels.
- Les clés inconnues sont conservées quand 7taskbar enregistre les épingles ; **les commentaires, eux, sont perdus**.

### Taille et disposition

| Clé | Défaut | Valeurs | Effet |
|---|---|---|---|
| `barHeight` | `40` | 30 à 80 | Hauteur de la barre. La zone de travail des fenêtres s'ajuste. |
| `iconSize` | `28` | 16 à 48 | Taille des icônes d'applications. Limitée à 24 quand `labels` est activé. |
| `labels` | `false` | `true`, `false` | `true` : petites icônes suivies du titre de la fenêtre. |
| `startZoneWidth` | `56` | 0 à 200 | Largeur réservée au bouton Démarrer, à gauche. `0` retire le bouton. |
| `startButton` | `"auto"` | `"auto"`, `"orb"` | `"auto"` : si Open-Shell utilise un bouton personnalisé (« Custom button »), 7taskbar affiche la même image, avec ses états survol et appui ; changer l'image dans Open-Shell la change sur la barre. Sinon, l'orbe « 7 » de 7taskbar. `"orb"` : toujours l'orbe « 7 ». 7taskbar ne fournit aucune image de Windows. |

### Apparence du fond

| Clé | Défaut | Valeurs | Effet |
|---|---|---|---|
| `backdrop` | `"blur"` | `"blur"`, `"clear"` | `"blur"` : ce qu'il y a derrière la barre est flouté, fond d'écran comme fenêtres que l'on fait passer dessous. `"clear"` : vraie transparence, ce qu'il y a derrière se voit net, en direct. Le panneau des miniatures prend le même fond. |
| `blurRadius` | `4` | 0 à 64 | Intensité du flou de `"blur"` : 0 = net, 4 = léger, 12 = marqué, 32 et plus = très flou. Le flou est calculé par 7taskbar ; les fenêtres sous la barre sont reprises à la fréquence de l'écran ([détails, coût et limites](docs/flou.md)). |
| `barOpacity` | `60` | 0 à 100 | Dose du verre dessiné par-dessus : teinte de couleur, assombrissement et reflet. 0 = aucun (seuls les liserés du haut restent), 100 = verre façon Aero. |
| `color` | `"auto"` | `"auto"`, `"openshell"`, `"#RRGGBB"` | Teinte du verre. `"auto"` : couleur d'accentuation de Windows. `"openshell"` : la barre prend l'aspect du menu Démarrer d'Open-Shell, verre **opaque** dans la couleur choisie dans Open-Shell (« Menu glass color »), assombrie comme le menu ; `backdrop`, `blurRadius` et `barOpacity` sont alors ignorés, pour la barre comme pour le panneau des miniatures. Si Open-Shell n'a pas de couleur personnalisée, couleur de Windows ; un changement dans Open-Shell est suivi en une seconde environ. `"#RRGGBB"` : couleur au choix, par exemple `"#2E6BC4"`. Visible seulement si `barOpacity` dépasse 0. |

Exemples :
- Barre totalement transparente : `"backdrop": "clear", "barOpacity": 0`.
- Verre Aero de Windows 7 : `"backdrop": "blur", "blurRadius": 12, "barOpacity": 100`.

### Fonctions

| Clé | Défaut | Valeurs | Effet |
|---|---|---|---|
| `thumbnails` | `true` | `true`, `false` | Miniatures des fenêtres au survol d'un bouton d'application ouverte ; un clic sur une miniature active la fenêtre. |
| `aeroPeek` | `true` | `true`, `false` | Au survol d'une miniature, seule sa fenêtre reste visible, les autres s'effacent. Au survol du bouton « Afficher le bureau » (tout à droite), toutes les fenêtres s'effacent. Ne joue sur les miniatures que si `thumbnails` est activé. |
| `systemIcons` | `true` | `true`, `false` | Indicateurs son, réseau et batterie dans la zone de notification. L'horloge, la flèche et « Afficher le bureau » restent dans tous les cas. |
| `experimentalTrayHost` | `false` | `true`, `false` | Expérimental : affiche les icônes de notification des applications ([recherche](docs/tray-research.md)). Celles que Windows affiche dans sa barre (Paramètres > Personnalisation > Barre des tâches > autres icônes) vont dans la barre, les autres dans le panneau de la flèche. L'ancienne clé `trayVisibleIcons` est ignorée. |

### Épingles (`pins`)
Liste des applications épinglées, dans l'ordre de la barre. Elle est remplie par la barre elle-même (clic droit sur un bouton → épingler, glisser-déposer, ou clic droit sur la barre → importer les épingles de Windows) ; on peut aussi l'écrire à la main. Chaque épingle a un nom et au moins une façon de lancer l'application :

| Champ | Effet |
|---|---|
| `name` | Nom affiché dans les menus. |
| `target` | Chemin de l'exécutable, par exemple `"C:\\Windows\\System32\\notepad.exe"` (barres obliques inverses doublées en JSON). |
| `arguments` | Arguments passés à `target` (facultatif). |
| `appUserModelId` | Identifiant d'une application du Store ou empaquetée, par exemple `"Microsoft.WindowsCalculator_8wekyb3d8bbwe!App"`. La commande PowerShell `Get-StartApps` les liste. |
| `shortcut` | Raccourci `.lnk` d'origine (rempli par l'import des épingles de Windows). |

```json
"pins": [
  { "name": "Bloc-notes", "target": "C:\\Windows\\System32\\notepad.exe" },
  { "name": "Calculatrice", "appUserModelId": "Microsoft.WindowsCalculator_8wekyb3d8bbwe!App" }
]
```

Une épingle sans `target`, `appUserModelId` ni `shortcut` est ignorée.

### Pour les essais
La variable d'environnement `SEVENTASKBAR_CONFIG_DIR` désigne un autre dossier que `%APPDATA%\7taskbar` (le journal y est alors écrit aussi).

### Journal
`%LOCALAPPDATA%\7taskbar\journal.txt` : quelques lignes horodatées sur les événements rares (barre activée ou désactivée, hébergement des icônes démarré, arrêté ou relancé, et pourquoi). Il reste sur le PC, rien n'est envoyé. Au-delà de 256 Ko il devient `journal.ancien.txt` ; il peut être supprimé à tout moment.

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
| Après M7 | Fond réglable et vraie transparence, Open-Shell (bouton, couleur), jeux plein écran, fenêtre Paramètres, correctifs, mémoire | fait ([flou](docs/flou.md), [Open-Shell](docs/m1.md), [plein écran](docs/m7.md), [zone de notification](docs/m6.md)) |

## Originalité

Le code et les visuels sont originaux : tout est dessiné par code. Aucune image, icône, aucun son ni aucune ressource de Windows n'est extrait, copié ou embarqué. Les icônes des applications sont demandées à Windows à l'exécution. Avec `"startButton": "auto"`, l'image du bouton Démarrer est celle que l'utilisateur a choisie dans Open-Shell, lue à l'exécution : le projet n'en contient ni n'en distribue aucune. Le projet n'est ni affilié à Microsoft ni approuvé par Microsoft.

## Licence

[MIT](LICENSE)
