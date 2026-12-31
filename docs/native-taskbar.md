# Masquer la barre native de Windows 11

## Options étudiées

| Méthode | Pour | Contre |
|---|---|---|
| Masquage automatique seul (`ABM_SETSTATE`) | API documentée, libère la zone de travail | La barre peut resurgir au bord bas, par-dessus la nôtre |
| Masquage de `Shell_TrayWnd` seul (`ShowWindow`) | Aucun réglage modifié | La zone réservée par la barre native risque de rester, et l'Explorateur peut la réafficher |
| **Les deux (retenu)** | Zone de travail libérée et barre invisible | Deux états à restaurer |

Les deux premières lignes reposent sur le comportement attendu : seule la méthode retenue a été essayée.

## Mise en œuvre
1. L'état d'origine (`ABM_GETSTATE`) est écrit dans `%LOCALAPPDATA%\7taskbar\native-taskbar.state` **avant** toute modification. Sans cette écriture, rien n'est modifié.
2. Un état déjà présent n'est jamais écrasé : il vient d'une session qui n'a pas restauré.
3. Masquage automatique activé, puis `Shell_TrayWnd` et `Shell_SecondaryTrayWnd` masquées.
4. L'Explorateur réaffiche parfois sa barre, surtout juste après le changement d'état. Un contrôle la remasque toutes les 50 ms pendant les 100 premiers tics, puis toutes les 500 ms. Un bref réaffichage au démarrage reste possible.

La restauration retire d'abord notre AppBar, réaffiche les fenêtres, rétablit l'état, puis supprime le fichier uniquement si `ABM_GETSTATE` confirme la valeur.

## Filets de restauration

| Situation | Qui restaure |
|---|---|
| Fermeture normale, menu, Ctrl+Alt+Maj+Q | la barre |
| Fin de session Windows | la barre (`WM_ENDSESSION`) |
| Crash ou arrêt forcé de la barre, dont « Fin de tâche » | `7taskbar-garde.exe` |
| La barre et la surveillance arrêtées, coupure de courant | `7taskbar.exe --restore`, ou le prochain lancement suivi d'une fermeture |

Le processus de surveillance est préféré à un gestionnaire d'exceptions dans le processus : il couvre aussi les arrêts forcés et n'exécute rien dans un processus corrompu. La barre ne démarre pas si la surveillance ne démarre pas. **`7taskbar-garde.exe` doit rester dans le même dossier que `7taskbar.exe`.**

### Pourquoi un programme séparé
Jusqu'à M7, la surveillance était un second `7taskbar.exe`, enfant direct de la barre. **« Fin de tâche » dans le Gestionnaire des tâches arrêtait les deux** : la barre de Windows restait en masquage automatique. Signalé à l'usage, puis reproduit : la restauration échouait avec `taskkill /T`, `taskkill /IM` et l'arrêt par nom, et ne réussissait que si seul le processus principal était arrêté.

La surveillance a désormais un autre nom, et un intermédiaire qui se termine aussitôt la lance : elle n'est plus dans l'arbre de processus de la barre. Les quatre arrêts ci-dessus restaurent maintenant la barre.

**Limite :** arrêter aussi `7taskbar-garde.exe` empêche la restauration ; lancer alors `--restore`. S'il est arrêté seul, il n'est pas relancé.

## Réglage périmé après un plantage de l'Explorateur
Windows n'enregistre pas immédiatement le réglage de masquage automatique. Constaté en M7 :
- après une restauration réussie, le réglage courant était « toujours visible », alors que le registre contenait encore « masquage automatique » ;
- après des arrêts forcés de l'Explorateur pendant les essais, la barre s'est retrouvée en masquage automatique alors que 7taskbar avait été fermé ;
- un arrêt **propre** de l'Explorateur a remis le registre à jour.

Conséquence : après avoir utilisé 7taskbar, un plantage de l'Explorateur peut ramener la barre en masquage automatique. L'enregistrement normal à la fermeture de session devrait l'éviter au redémarrage de Windows (supposé).

**Correction :** 7taskbar conserve le dernier réglage d'origine (`native-taskbar.last`). `7taskbar.exe --restore` le réapplique par l'API officielle. Cela vaut seulement quand **vous** lancez cette commande. Si vous avez choisi le masquage automatique après votre dernière session 7taskbar, elle le désactivera. Le registre n'est jamais écrit par 7taskbar.

Vérifié : fermeture, masquage automatique réactivé à la main pour imiter ce cas, puis `--restore` : le réglage d'origine est revenu.

## Barre remontée à la demande (31/12/2026)
L'icône du panneau de la flèche, ou un clic droit sur la flèche, fait remonter la barre de Windows (`Win+B`). Trois demandes : que nos menus se ferment quand un des siens s'ouvre, qu'un clic dans un de ses menus ne la chasse plus, et un bouton visible pour la remasquer avec tous ses menus.

### Fenêtres relevées
Windows 11, build 26300, fenêtre au premier plan après chaque clic :

| Menu | Classe | Programme |
|---|---|---|
| Barre, et son menu du clic droit | `Shell_TrayWnd` | `explorer.exe` |
| Icônes cachées | `TopLevelWindowForOverflowXamlIsland` | `explorer.exe` |
| Réglages rapides (réseau, son, batterie) | `ControlCenterWindow` | `ShellHost.exe` |
| Calendrier et notifications | `Windows.UI.Core.CoreWindow` | `ShellExperienceHost.exe` |

Les deux dernières n'étaient pas reconnues : la barre était remasquée 80 ms après l'ouverture du menu. Elles le sont maintenant par leur **programme**, qui n'affiche que des panneaux de Windows. Pour `explorer.exe`, la classe reste nécessaire : il ouvre aussi les dossiers. Le menu d'une icône d'application (fil de la fenêtre active en mode menu) compte aussi.

### Quand elle repart
Règles dans `src/core/native_reveal.h`, testées sans fenêtre :
- bouton « Masquer », ou une autre application garde le premier plan 120 ms ;
- jamais au premier plan après 1,5 s.

La limite de 2 minutes est supprimée. Une icône qui ouvre sa **propre fenêtre**, et non un menu, compte comme une autre application.

### Elle ne se rentre plus pendant qu'un menu est ouvert (01/01/2027)
Sa barre est en masquage automatique : quand la souris la quittait pour un menu, Windows la rentrait en une seconde environ, et le bouton « Masquer » partait avec elle. Une première version laissait faire, à tort : l'utilisateur avait demandé le contraire.

Windows ne rentre pas sa barre tant qu'une application **demande l'attention**. Pendant qu'un menu natif est ouvert, une fenêtre invisible à nous le fait, par `FlashWindowEx`, une fonction publique (`src/ui/native_keeper.cpp`). Rien n'est forcé, et aucune fenêtre ne change de taille. Relevé :
- la demande peut venir après l'ouverture du menu, mais doit durer autant que lui ;
- elle ne vaut que si la fenêtre a un bouton dans la barre de Windows : retiré par `ITaskbarList::DeleteTab`, ou pour une fenêtre outil, la barre se rentre.

**Le prix, accepté par l'utilisateur :** ce bouton se voit, teinté en rouge par Windows, tant que le menu est ouvert. Il porte notre dessin et le nom « Masquer la barre de Windows », et un clic dessus la masque. Il est retiré 400 ms après la fermeture du menu, jamais pendant un clic : appuyer dessus ferme déjà le menu.

Écartés :
- la reposer une fois rentrée : possible, mais Windows éteint aussi son contenu (`DesktopWindowContentBridge`), qu'il faut rallumer, et elle plonge un quart de seconde à chaque menu ;
- suspendre le masquage automatique : 2 s, fenêtres agrandies réduites de 48 pixels.

Si les icônes de Windows sont **centrées**, l'ajout de ce bouton devrait les décaler un peu ; vérifié seulement alignées à gauche.

### Bouton « Masquer »
Rien n'est ajouté dans la barre de Windows (il faudrait une injection) : c'est une petite fenêtre à nous posée dessus (`src/ui/native_hide_button.cpp`), à gauche de sa zone de notification (`TrayNotifyWnd`). Aperçu : `render_preview --masquer`.
- **Menu ouvert, il monte sur le bord**, en languette à gauche du menu. Windows met alors sa barre dans une couche supérieure (relevé : 6 au lieu de 1), devant toutes les fenêtres ordinaires : resté dans la barre, le bouton serait caché dessous. Signe utilisé : la barre n'est plus dans la liste des fenêtres au premier plan permanent.
- **Il ne prend le premier plan qu'au clic.** `SetForegroundWindow` seul est refusé quand les réglages rapides ou le calendrier sont ouverts : c'est le clic lui-même qui les ferme. Le premier plan revient ensuite à la fenêtre qui l'avait.
- **Il suit la barre qui glisse** : toutes les 15 ms pendant la montée, puis toutes les 40 ms.

Au passage : pendant la montée, Windows nous demandait de nous replacer, et `SHAppBarMessage` attendait l'Explorateur, occupé par son animation : 200 ms de blocage de notre barre. Le replacement est reporté de 400 ms.

### Nos menus
Volume, calendrier et menu d'un bouton se ferment en perdant le premier plan. Le panneau de la flèche et les miniatures ne le prennent jamais : tant qu'ils sont ouverts, ils regardent toutes les 40 ms si un menu de Windows vient de l'obtenir (`NativeMenuWatch`), ce qui couvre aussi le clavier (`Win+A`, `Win+N`). Pas de crochet.

**Dans l'autre sens** (menu de Windows ouvert, puis clic sur notre barre), les deux se superposaient : la barre ne prend pas le premier plan, et les réglages rapides comme les notifications refusent de le céder à `SetForegroundWindow`. Le clic les ferme maintenant :
- tant que le curseur est sur la barre et qu'un menu de Windows est ouvert, elle accepte d'être activée (`WS_EX_NOACTIVATE` retiré, `BarWindow::OnHover`). Vérifié sur une fenêtre à part : au clic, Windows choisit la fenêtre active avant d'envoyer le moindre message ; retirer ce style dans `WM_NCHITTEST` ou `WM_MOUSEACTIVATE` est trop tard ;
- dès que le bouton s'enfonce, le style est remis et le premier plan rendu à la dernière application active (`OnButtonDown`) ;
- la barre retient quel menu ce clic a fermé : un second clic sur le réseau, ou un second clic droit sur l'horloge, le referme sans le rouvrir, et le bouton de l'application active ne la réduit pas.

### Vérifié
De vrais clics, à 100 % : réglages rapides, calendrier, icônes cachées et clic droit, chacun fermé par « Masquer » avec le premier plan rendu ; clic dans les réglages rapides, qui restent ouverts ; clic dans une autre application, qui le reçoit ; menu d'une application ouvert 1,6 s ; souris laissée 4 s dans les réglages rapides, le calendrier et les icônes cachées, barre immobile au pixel près ; clic sur le bouton rouge ; calendrier, volume, miniatures et menu d'un bouton fermés par `Win+A` et `Win+N`, et panneau de la flèche. Coût barre remontée : 0,6 % d'un cœur.

Réglages rapides puis notifications, chacun face au volume, au calendrier, au panneau de la flèche et au menu d'un bouton : le nôtre s'ouvre, celui de Windows se ferme, et un clic ailleurs rend le premier plan à l'application. Même chose souris immobile (clic droit puis clic gauche sur le son).

**Non essayé :** autres échelles que 100 % en réel (position testée par calcul à 150 %), plusieurs écrans, menu Démarrer de Windows (Open-Shell le remplace ici), widgets et recherche.

## Dernier recours, sans 7taskbar
Redémarrer « Explorateur Windows » dans le Gestionnaire des tâches réaffiche la barre. Si elle reste en masquage automatique : Paramètres > Personnalisation > Barre des tâches > Comportements.
