<div align="center">

<img src="assets/7taskbar.png" width="112" alt="Logo de 7taskbar : l'orbe bleue « 7 »">

# 7taskbar

**La barre des tâches de Windows 7, de retour sur Windows 11.**

[![Compilation](https://github.com/abdellah2o/7taskbar/actions/workflows/build.yml/badge.svg)](https://github.com/abdellah2o/7taskbar/actions/workflows/build.yml)
[![Licence MIT](https://img.shields.io/badge/licence-MIT-blue.svg)](LICENSE)
[![Windows 11](https://img.shields.io/badge/Windows-11-0078D4.svg)](#installer)

[**Télécharger**](https://github.com/abdellah2o/7taskbar/releases/latest) · [Guide](#guide) · [Réglages](#référence-de-configjson) · [Dépannage](#dépannage)

</div>

---

7taskbar remplace la barre des tâches de Windows 11 par une barre qui a l'allure et le comportement de celle de Windows 7 : boutons en verre avec halo de couleur au survol, épingles, miniatures avec aperçu, menus façon Windows 7, zone de notification avec sa flèche, horloge et « Afficher le bureau ».

Elle est faite pour fonctionner avec **[Open-Shell](https://github.com/Open-Shell/Open-Shell-Menu)**, qui fournit le menu Démarrer façon Windows 7 : 7taskbar lui laisse la place du bouton Démarrer et peut reprendre son image et sa couleur.

C'est un programme natif (C++, Win32, Direct2D), sans droits administrateur, sans injection dans d'autres programmes et sans accès au réseau. Il occupe environ 60 Mo de mémoire au lancement, 80 après usage. Quand on le quitte, la barre de Windows revient telle qu'elle était.

## Sommaire

- [Installer](#installer)
- [Fonctionnalités](#fonctionnalités)
- [Guide](#guide) : [bouton Démarrer](#bouton-démarrer-et-open-shell) · [applications](#boutons-dapplications) · [épingles](#épingles) · [menu du clic droit](#menu-du-clic-droit) · [miniatures et aperçu](#miniatures-et-aperçu) · [zone de notification](#zone-de-notification) · [apparence](#apparence) · [paramètres](#fenêtre-paramètres) · [démarrage](#démarrage-avec-windows) · [jeux](#jeux-en-plein-écran) · [quitter](#quitter-et-sécurité)
- [Référence de config.json](#référence-de-configjson) · [Commandes](#commandes) · [Dépannage](#dépannage) · [Compiler](#compiler)

## Installer

1. Fermez toute application qui modifie votre barre des tâches.
2. Installez [Open-Shell](https://github.com/Open-Shell/Open-Shell-Menu) si ce n'est pas déjà fait (recommandé, pas obligatoire).
3. Téléchargez `7taskbar-1.3.0-setup.exe` depuis la [page des versions](https://github.com/abdellah2o/7taskbar/releases/latest) et lancez-le.

L'installation se fait pour votre compte seulement, sans droits administrateur, dans `%LOCALAPPDATA%\Programs\7taskbar`. Une case propose de lancer 7taskbar à l'ouverture de session. L'application apparaît ensuite dans **Paramètres > Applications > Applications installées**, d'où on la désinstalle : la barre de Windows est rétablie, et l'on choisit de garder ou non ses réglages.

Configuration requise : Windows 11, 64 bits.

## Fonctionnalités

| | |
|---|---|
| **Boutons d'applications** | Regroupés par application, icônes seules ou avec le titre, cadre de verre, halo de la couleur de l'icône qui suit la souris, effet de pile quand il y a plusieurs fenêtres, bouton orange qui clignote quand une fenêtre demande l'attention. |
| **Épingles** | Applications épinglées toujours en tête, réorganisables par glisser-déposer, importables depuis Windows. |
| **Menus façon Windows 7** | Clic droit sur un bouton : nom de l'application, épingler, réduire ou restaurer, fermer. |
| **Miniatures et aperçu** | Miniatures vivantes au survol ; au survol d'une miniature, seule sa fenêtre reste visible. |
| **Zone de notification** | Flèche et panneau des icônes cachées, icônes des applications (option), son, réseau, batterie, horloge, fenêtres du volume et du calendrier de Windows 7, « Afficher le bureau » avec aperçu du bureau. |
| **Apparence** | Verre flouté ou transparent, intensité et opacité réglables, couleur de Windows, d'Open-Shell ou au choix. |
| **Confort** | Fenêtre Paramètres, démarrage avec Windows dès l'ouverture de session, barre cachée pendant les jeux en plein écran, fenêtre agrandie jusque sous la barre ramenée au-dessus, rétablissement automatique de la barre de Windows. |

## Guide

### Bouton Démarrer et Open-Shell

La zone de gauche est réservée au bouton Démarrer. Avec Open-Shell et un bouton personnalisé (« Custom button » dans ses réglages), 7taskbar affiche **la même image**, avec ses états survol et appui ; sinon il dessine son orbe « 7 ». Un clic ouvre le menu Démarrer. Réglages : `startButton` et `startZoneWidth` (largeur 0 = pas de bouton).

Réglages d'Open-Shell conseillés (cocher **Show all settings**, puis chercher par mot-clé) :
- **Align start menu to working area** : le menu se pose juste sur 7taskbar, sans écart (sinon il s'aligne sur la barre de Windows, plus haute).
- Couleur proche de Windows 7, avec le thème « Windows 7 » et son fond d'écran d'origine : décocher **Enable menu glass**, cocher **Override glass color**, mettre **Menu glass color** à `80D4FF`, et choisir **High** pour « Glass color intensity » dans les options du thème.
- Menu transparent : décocher **Enable menu glass**, puis cocher **Override glass color** et choisir la couleur dans **Menu glass color** (essayé avec un thème Aero de type Windows 7).

### Boutons d'applications

- **Clic** : active la fenêtre, ou la réduit si elle est déjà active. S'il y a plusieurs fenêtres, les miniatures s'affichent (ou la liste des titres si les miniatures sont désactivées).
- **Clic du milieu** ou **Maj+clic** : ouvre une nouvelle fenêtre de l'application.
- **Glisser-déposer** : change l'ordre des boutons.
- Les fenêtres d'une même application sont regroupées dans un seul bouton ; les bords décalés à droite montrent qu'il y en a plusieurs.
- `"labels": true` affiche de petites icônes suivies du titre de la fenêtre.

### Épingles

- **Épingler** : clic droit sur le bouton d'une application ouverte → *Épingler à la barre des tâches*. Elle se place à la fin des épingles.
- **Désépingler** : clic droit → *Désépingler de la barre des tâches*.
- **Importer** celles de Windows : clic droit sur une zone vide de la barre → *Importer les épingles de Windows*.
- Les épingles restent toujours avant les autres boutons ; le glisser-déposer garde chaque bouton dans sa zone.
- Au survol, une épingle non lancée montre deux filets fins et une lueur blanche ; après un court instant, une infobulle donne son nom.
- Elles sont enregistrées dans `config.json` (voir [pins](#épingles-pins)).

### Menu du clic droit

Sur un bouton : un menu en verre façon Windows 7 avec le **nom de l'application** (ouvre une nouvelle fenêtre), **Épingler/Désépingler**, **Réduire/Restaurer** et **Fermer la fenêtre** (ou toutes les fenêtres). Il s'utilise à la souris ou au clavier (flèches, Entrée, Échap) et se ferme au clic ailleurs.

Sur une zone vide de la barre : **Paramètres…**, import des épingles, ouverture de `config.json`, démarrage avec Windows et **Quitter 7taskbar**.

### Miniatures et aperçu

Survolez le bouton d'une application ouverte : ses fenêtres apparaissent en miniatures vivantes au-dessus de la barre.

- **Clic** sur une miniature : active la fenêtre ; la croix de la miniature la ferme.
- **Aperçu** : au survol d'une miniature, seule sa fenêtre reste visible et les autres s'effacent.
- Réglages : `thumbnails` et `aeroPeek`.

### Zone de notification

- **Flèche** : un clic ouvre le panneau des icônes cachées ; un clic sur la flèche ou en dehors du panneau le ferme. En bas du panneau, l'icône à flèche montante affiche la barre de Windows (utile pour ce que 7taskbar ne montre pas). Clic droit sur la flèche : la barre de Windows directement. Elle prend la place de la nôtre jusqu'au bouton **Masquer** posé sur elle, qui ferme aussi ses menus.
- **Icônes des applications** (Discord, Steam…) : avec l'option *Icônes de notification des applications*, celles que Windows affiche dans sa barre (Paramètres > Personnalisation > Barre des tâches > autres icônes de la barre des tâches) sont dans la barre, les autres dans le panneau. Clic et clic droit fonctionnent comme d'habitude. Option expérimentale : sans elle, ces icônes restent accessibles par la barre de Windows.
- **Langue** (« FR », à gauche de la flèche) : la langue de saisie de la fenêtre active ; un clic ouvre la liste des langues installées pour en changer.
- **Son, réseau, batterie** : leur infobulle donne le volume, le nom de la connexion et la charge ; les barres du Wi-Fi suivent la force du signal. Un clic sur le son ouvre la fenêtre du volume de Windows 7 (curseur, niveau du son, coupure, mélangeur) ; un clic sur le réseau ou la batterie, ou un clic droit sur le son, ouvre les réglages rapides de Windows.
- **Horloge** : l'infobulle donne la date complète ; un clic ouvre le calendrier et l'horloge de Windows 7, un clic droit le calendrier et les notifications de Windows.
- **Afficher le bureau** (le rectangle tout à droite) : un clic réduit toutes les fenêtres, un second les rétablit ; au survol, les fenêtres s'effacent pour montrer le bureau.

### Apparence

- **Fond** : `"blur"` floute ce qu'il y a derrière la barre (fond d'écran et fenêtres glissées dessous), `"clear"` le laisse voir net. Intensité : `blurRadius`.
- **Verre** : `barOpacity` dose la teinte, l'assombrissement et le reflet (0 = aucun, 100 = verre Aero).
- **Couleur** : celle de Windows, celle du menu d'Open-Shell (verre opaque comme son menu) ou une couleur au choix.

- **Comme Windows 7** : `"backdrop": "blur", "blurRadius": 4, "barOpacity": 100, "color": "#74B8FC"` (sa couleur d'origine).

Exemples : barre totalement transparente `"backdrop": "clear", "barOpacity": 0` ; verre Aero marqué `"backdrop": "blur", "blurRadius": 12, "barOpacity": 100`.

### Fenêtre Paramètres

Clic droit sur une zone vide de la barre → **Paramètres…** : tous les réglages, avec listes, curseurs, cases à cocher et sélecteur de couleur. **Appliquer** ou **OK** les applique tout de suite. Les réglages sans effet dans l'état choisi sont grisés.

### Démarrage avec Windows

Dans **Paramètres**, groupe *Démarrage*, cochez **Lancer 7taskbar à l'ouverture de session Windows**. 7taskbar s'inscrit alors comme tâche planifiée « 7taskbar (votre nom de compte) », limitée à votre compte et sans droits administrateur : elle part dès l'ouverture de session, plusieurs secondes avant les programmes du Gestionnaire des tâches (onglet Démarrage), où elle n'apparaît donc pas. La case montre l'état réel, même si la tâche a été désactivée dans le Planificateur de tâches, et la recocher la réactive. Une ancienne inscription (versions 1.1.1 et précédentes) est convertie au lancement suivant.

Au lancement, 7taskbar réserve sa place en bas de l'écran avant tout le reste : les icônes du bureau restent à leur place.

### Jeux en plein écran

La barre se cache pendant un jeu ou une vidéo en plein écran. Elle revient quand vous passez à une autre application (Alt+Tab), avec la touche Windows, ou quand le jeu est fermé ou réduit, puis se cache de nouveau quand vous y retournez. Si le jeu cède la main moins de 0,3 seconde, pendant un chargement par exemple, elle reste cachée.

### Quitter et sécurité

- **Quitter** : clic droit sur une zone vide → *Quitter 7taskbar*, ou **Ctrl+Alt+Maj+Q**. La barre de Windows revient telle qu'elle était.
- Si 7taskbar est arrêté de force (Gestionnaire des tâches, plantage), le petit programme `7taskbar-garde.exe`, lancé avec lui, rétablit la barre de Windows.
- Si l'Explorateur redémarre, 7taskbar se réinstalle tout seul.

## Référence de config.json

Les réglages sont dans `%APPDATA%\7taskbar\config.json`, modifiable par la fenêtre Paramètres ou à la main (clic droit sur la barre → *Ouvrir config.json*). Le fichier est relu une seconde après chaque enregistrement. Une clé absente prend sa valeur par défaut ; un fichier invalide est ignoré sans être écrasé. Les tailles sont en unités indépendantes de l'échelle d'affichage (à 125 %, 40 donne 50 pixels). Modèle complet : [config.example.json](config.example.json).

| Clé | Défaut | Valeurs | Effet |
|---|---|---|---|
| `barHeight` | `40` | 30 à 80 | Hauteur de la barre. |
| `iconSize` | `32` | 16 à 48 | Taille des icônes (24 au plus avec `labels`). |
| `labels` | `false` | booléen | Titre des fenêtres à côté des icônes. |
| `startZoneWidth` | `59` | 0 à 200 | Largeur du bouton Démarrer ; 0 le retire. |
| `startButton` | `"auto"` | `"auto"`, `"orb"` | Image du bouton d'Open-Shell, ou toujours l'orbe « 7 ». |
| `backdrop` | `"blur"` | `"blur"`, `"clear"` | Fond flouté ou transparent net. |
| `blurRadius` | `4` | 0 à 64 | Intensité du flou. |
| `barOpacity` | `100` | 0 à 100 | Dose du verre ; 100 : celui de Windows 7. |
| `color` | `"auto"` | `"auto"`, `"openshell"`, `"#RRGGBB"` | Teinte du verre : couleur de Windows, du menu d'Open-Shell, ou au choix. |
| `thumbnails` | `true` | booléen | Miniatures au survol. |
| `aeroPeek` | `true` | booléen | Aperçu au survol d'une miniature ou d'« Afficher le bureau ». |
| `systemIcons` | `true` | booléen | Indicateurs son, réseau, batterie. |
| `experimentalTrayHost` | `false` | booléen | Icônes de notification des applications ([étude](docs/tray-research.md)). |
| `pins` | `[]` | liste | Épingles (voir ci-dessous). |

### Épingles (`pins`)

Remplies par la barre elle-même ; on peut aussi les écrire à la main. Chaque épingle a un nom (`name`) et au moins un moyen de lancer l'application : `target` (chemin de l'exécutable, barres obliques inverses doublées), éventuellement `arguments`, `appUserModelId` (application du Store, voir la commande PowerShell `Get-StartApps`) ou `shortcut` (raccourci `.lnk`).

```json
"pins": [
  { "name": "Bloc-notes", "target": "C:\\Windows\\System32\\notepad.exe" },
  { "name": "Calculatrice", "appUserModelId": "Microsoft.WindowsCalculator_8wekyb3d8bbwe!App" }
]
```

## Commandes

| Commande | Effet |
|---|---|
| `7taskbar.exe` | Lance la barre (une seule à la fois). |
| `7taskbar.exe --restore` | Ferme la barre et rétablit celle de Windows. |
| `7taskbar.exe --settings` | Ouvre les paramètres de la barre lancée. |
| `7taskbar.exe --enable-startup` / `--disable-startup` | Active ou retire le démarrage avec Windows. |

## Dépannage

- **La barre de Windows ne revient pas** : lancez `7taskbar.exe --restore` (dans `%LOCALAPPDATA%\Programs\7taskbar`).
- **Deux barres ou des clignotements** : fermez toute application qui modifie votre barre des tâches.
- **Une icône d'application manque** : activez l'option *Icônes de notification des applications*, ou ouvrez la barre de Windows depuis le panneau de la flèche.
- **Journal** : `%LOCALAPPDATA%\7taskbar\journal.txt` note les événements rares (démarrage, arrêt et relance des icônes de notification). Rien n'est envoyé nulle part.
- **Icônes de notification enregistrées** : avec `experimentalTrayHost`, `%LOCALAPPDATA%\7taskbar\icones.bin` garde les icônes et leurs infobulles pour les retrouver quand 7taskbar est relancé. Vous pouvez le supprimer sans risque.

## Compiler

Visual Studio 2022 avec la charge de travail « Développement Desktop en C++ », depuis « Developer PowerShell for VS 2022 » :

```powershell
cmake --preset msvc
cmake --build --preset release
ctest --preset release
```

Les exécutables sont dans `build\Release` (`7taskbar.exe` et `7taskbar-garde.exe`, à garder ensemble). L'icône `assets\7taskbar.ico` est dessinée par code : `build\Release\render_preview.exe --ico assets\7taskbar.ico` la régénère. Notes de conception et détails techniques : dossier [docs](docs), en commençant par [la liste du contrôle final](docs/controle-final.md).

## Originalité

Le code et les visuels sont originaux : tout est dessiné par code, et aucune image, icône ou ressource de Windows n'est copiée ni distribuée. Les icônes des applications sont demandées à Windows au moment de l'affichage ; l'image du bouton Démarrer d'Open-Shell et le « ding » du volume sont lus, chez l'utilisateur, dans sa propre installation d'Open-Shell et de Windows. Projet personnel, ni affilié ni approuvé par Microsoft.

## Licence

[MIT](LICENSE)
