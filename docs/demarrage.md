# Démarrage avec Windows : lancement plus tôt, icônes du bureau à leur place

## Constat (17/12/2026)
À l'allumage, la barre mettait du temps à apparaître et, pendant ce temps, les icônes du bureau étaient en désordre. Aucune barre n'était visible pendant l'attente (constat de l'utilisateur).

## Mesures
- **Délai.** Journaux de Windows (ouverture de session, Winlogon 7001) et de 7taskbar (« Barre activée ») sur sept démarrages : 7taskbar s'activait 10 à 18 s après l'ouverture de session. Le 17/12 : Explorateur lancé à 08:59:09, barre activée à 08:59:18,8. Environ 8,5 s viennent du retard que Windows impose aux programmes de la clé Run ; 1,2 s venait de 7taskbar.
- **Barre de Windows à l'ouverture de session.** Le registre de l'Explorateur (`StuckRects3`) indique le masquage automatique pendant que 7taskbar tourne. 7taskbar le retire à la fermeture de session, mais Windows n'enregistre pas ce retour à temps (voir [native-taskbar.md](native-taskbar.md#réglage-périmé-après-un-plantage-de-lexplorateur)). La session suivante démarre donc barre masquée, avec une zone de travail égale à tout l'écran (1080 sur 1080).
- **Icônes du bureau.** Script local `suivi_demarrage.ps1` : toutes les 50 ms, zone de travail, barre de Windows, bas des fenêtres maximisées et position de chaque icône. Les positions sont lues par `IFolderView` du bureau, en lecture seule. L'Explorateur garde **une disposition par hauteur de zone de travail**. À 1040 (7taskbar) et 1032 (barre de Windows), les 40 icônes sont rangées comme l'utilisateur les a placées, à 1032 en proportion. À 1080, il ressort une ancienne disposition sans rapport : c'est le désordre observé. Il durait donc de l'ouverture de session jusqu'à la réservation de la place par 7taskbar. Le rangement automatique est désactivé sur cette machine.
- Au lancement de 7taskbar, même barre de Windows visible, la zone passait aussi par 1080 pendant environ 300 ms (masquage de la barre de Windows avant la réservation de notre place) : icônes brièvement déplacées.

## Corrections
1. **Tâche planifiée au lieu de la clé Run** (`src/shell/startup.cpp`). La tâche « 7taskbar (*compte*) » a un déclencheur « à l'ouverture de session » limité au compte courant et s'exécute avec ses droits normaux (`TASK_RUNLEVEL_LUA`). Ses réglages : sans limite de durée, priorité 4 (processus en priorité normale ; celle d'une tâche est basse par défaut), pas d'arrêt sur batterie, une seule instance. Créée par l'API du Planificateur sans droits administrateur (vérifié ; `schtasks /sc onlogon` est en revanche refusé). Le nom est calculé par `StartupTaskName` (`src/core/startup_task.h`, testé).
   - La case des Paramètres, le menu de la barre, `--enable-startup` et `--disable-startup` gardent leur rôle. L'installateur, qui appelle ces options, n'a pas changé.
   - Si le Planificateur refuse la tâche, 7taskbar revient à la clé Run.
   - Une ancienne entrée Run active est convertie au lancement suivant (`ShouldMigrateRunEntry`, testé). Une entrée désactivée dans le Gestionnaire des tâches est laissée telle quelle.
   - La tâche n'apparaît plus dans l'onglet Démarrage du Gestionnaire des tâches (compromis accepté par l'utilisateur).
   - Comme la tâche peut partir avant que l'Explorateur réponde, l'activation est retentée jusqu'à 20 fois, à 500 ms d'intervalle.
2. **Place réservée en premier** (`BarWindow::Create`). Si la barre de Windows est en masquage automatique au lancement (le cas de l'ouverture de session), 7taskbar réserve sa bande dès la création de sa fenêtre. Seule la configuration est lue avant : pas de dessin, de surveillance ni d'icônes. La zone de travail passe alors **directement de 1080 à 1040**.
   - Si la barre de Windows est visible, cet ordre est évité : notre barre, encore invisible, se poserait au-dessus d'elle pendant toute l'animation de masquage. Mesuré : 1 s de bande vide de 40 px, fenêtres maximisées raccourcies d'autant.
   - Dans ce cas, la place est réservée juste après le masquage, avant les rafraîchissements de couleurs et d'images.
3. **Journal** : une ligne « Lancement » donne :
   - l'âge de l'Explorateur au lancement de 7taskbar ;
   - l'état trouvé : barre de Windows masquée ou non, bas de la zone de travail ;
   - le délai de la réservation et celui de la barre prête.
   La mise en forme est dans `FormatStartupReport` (`src/core/startup_report.h`, testé).

## Vérifié
- Inscription : `--enable-startup` crée la tâche (compte, priorité 4, durée illimitée, déclencheur à l'ouverture de session, lu dans son XML) et retire l'entrée Run. `--disable-startup` retire les deux.
- Conversion : avec l'entrée Run d'origine, le lancement de la nouvelle version l'a remplacée par la tâche. L'inscription d'origine a été rétablie ensuite.
- Barre de Windows déjà masquée (simulée par l'arrêt forcé de la surveillance puis de la barre ; l'état d'origine restait sur disque), relevé du script :
  - zone de travail 1080 → 1040 sans état intermédiaire ;
  - icônes passées directement de la disposition « 1080 » à la bonne ;
  - fenêtres maximisées à 1040 dans les 70 ms suivantes.
- Repères temporaires (retirés ensuite) : 7taskbar commence sa réservation 21 ms après le lancement de son processus. L'appel à l'Explorateur (`ABM_NEW`, `ABM_QUERYPOS`, `ABM_SETPOS`) dure ensuite environ 525 ms, temps pendant lequel l'Explorateur recalcule la zone de travail et redimensionne les fenêtres. Le journal donne : place réservée après 620 à 633 ms, barre prête après 1,1 à 1,2 s.
- Barre de Windows visible au lancement : 1032 → 1080 pendant environ 290 ms → 1040, comme avant. Ce délai appartient à l'Explorateur, une fois le masquage fini.
- Builds Release et Debug sans avertissement, tests verts.

## Ouverture de session réelle (17/12/2026, build de dev inscrite par la tâche)
- Ouverture de session à 22:44:44, Explorateur lancé à 22:44:45,020, 7taskbar à 22:44:45,067 : **47 ms après l'Explorateur**, contre environ 9,7 s avec la clé Run.
- Ce jour-là, la barre de Windows était visible au départ (zone de travail 1032) : icônes à leur place pendant l'attente. Barre prête 5,1 s après son lancement, l'Explorateur venant de démarrer (« Barre activée » à 22:44:48,0). Constat de l'utilisateur : la barre arrive tôt.
- Le cas « barre de Windows déjà masquée » n'est vérifié que par simulation (voir plus haut).

## Pas encore vérifié
- Un compte sans droits d'administrateur. L'essai a été fait depuis un processus non élevé d'un compte administrateur.

## Point ouvert
À l'ouverture de session, la barre de Windows est en masquage automatique sans que 7taskbar l'ait demandé dans cette session. Son fichier d'état ayant été rangé à la fermeture précédente, 7taskbar prend cet état pour l'état d'origine : quitter 7taskbar laisserait alors la barre de Windows en masquage automatique. `--restore` rétablit l'état d'avant (voir [native-taskbar.md](native-taskbar.md)). Déduit du code et des mesures, non reproduit.

## Autres demandes du même jour
- **« Marge » entre une fenêtre maximisée et la barre.** Deux lignes de 1038 à 1039, au-dessus de la barre, presque blanches (243, 243, 243) sous VS Code et gris foncé (32, 32, 32) sous Claude.
  - **Premier diagnostic faux (17/12/2026).** Seul le cadre des fenêtres avait été mesuré (il va bien jusqu'à 1040), pas leur contenu, qui s'arrête à 1038. Le défaut avait été attribué au filet sombre et au liseré clair du haut de la barre, retirés dans la 1.2.0. Ils n'y étaient pour rien et font partie du style de Windows 7 : **remis à l'identique** (`PaintBarBackground`, `src/render/bar_background.cpp`).
  - **Cause.** Les applications fondées sur Chromium (VS Code, Claude, Chrome, Discord) laissent 2 px libres en bas d'une fenêtre agrandie quand une barre en masquage automatique existe sur ce bord (`kAutoHideTaskbarThicknessPx`, lu dans les sources de Chromium et d'Electron). C'est ainsi que 7taskbar cache la barre de Windows. Elles le demandent par `ABM_GETAUTOHIDEBAR`, puis `ABM_GETSTATE`.
  - **Correction** (`src/core/appbar_protocol.h`, testé ; `TrayHost::OnCopyData`). Avec l'hébergement des icônes, ces questions passent par notre fenêtre : elle répond qu'aucune barre n'est masquée. L'Explorateur, donc Open-Shell, garde la vraie réponse. Une barre masquée d'un autre programme reste annoncée.
  - **Limites.** Sans l'hébergement (`experimentalTrayHost`, désactivé par défaut), les 2 px restent.
  - **Vérifié (27/12/2026)**, barre réelle avec l'hébergement : VS Code et Claude agrandis ont leur contenu jusqu'à 1040 (1038 avant) ; sous VS Code, les lignes 1038 et 1039 ont la couleur de la fenêtre, puis viennent le filet sombre (1040) et le liseré clair (1041) de la barre. 2 000 questions de suite : jamais de barre masquée annoncée. Builds Release et Debug sans avertissement, tests verts.
  - **Fenêtres déjà agrandies au lancement (après la 1.2.1).** Une fenêtre agrandie avant que l'hébergement réponde gardait ses 2 px jusqu'à son prochain recalcul de cadre ; la remettre au premier plan ne suffisait pas. Après chaque démarrage de l'hébergement, 7taskbar contrôle les fenêtres agrandies une fois par seconde pendant 8 s et demande ce recalcul à celles dont le contenu s'arrête exactement 2 px au-dessus de la zone de travail (`RefreshMaximizedWindows`, `src/ui/maximized_refresh.cpp`), sans les déplacer. Vérifié en relançant la barre avec Claude, VS Code et Chrome agrandis : 1038 pendant les 12 s de mesure avec la 1.2.1, 1040 au bout de 2,6 s avec la correction (deux fois sur deux). Non essayé : redémarrage du PC, fenêtre d'un programme lancé en administrateur (Windows refuse la demande).
- **Agrandir une fenêtre vers le bas, sous la barre.** L'empêcher demande un abonnement aux évènements de toutes les fenêtres (`SetWinEventHook`), contraire à la règle « pas de crochet global ». Windows 7 le permettait aussi. Premier choix de l'utilisateur : ne rien faire. Puis, avant la version 1.2.0 : le faire, en recadrant après coup.
  - `ResizeGuard` (`src/ui/resize_guard.cpp`) s'abonne hors processus (`WINEVENT_OUTOFCONTEXT`, sans injection) aux évènements de début et de fin de déplacement ou de redimensionnement. Au relâchement, `ClampBottomResize` (`src/core/resize_clamp.h`, testé) décide s'il faut corriger. C'est le cas pour un redimensionnement dont le bord bas a bougé et dont le cadre visible (DWM, sans bordures invisibles) finit sous le haut de la barre. La fenêtre est alors raccourcie jusqu'au haut de la barre, son haut ne bouge pas.
  - Non touchés : un déplacement ; un agrandissement par le haut ou les côtés ; une fenêtre maximisée, réduite, sur un autre écran, ou qui commence déjà dans la barre ; tout, tant que la barre est sous un plein écran.
  - Limites : la fenêtre passe sous la barre pendant le glissement ; Windows refuse de redimensionner les fenêtres d'un programme lancé en administrateur ; un programme qui redimensionne sans la boucle de Windows n'envoie pas ces évènements.
  - Mesures (script local `bord_bas.ps1`, fenêtre d'essai à cadre standard, barre à 1040) :
    - Bord bas ou coin tirés à la souris jusqu'à 1050, 1060, 1066 ou 1075 : l'ancrage vertical de Windows s'applique au relâchement (fenêtre de 0 à 1040), **déjà avec la version 1.1.1**. Pour une fenêtre ordinaire, Windows l'empêchait donc déjà.
    - Tirée jusqu'à 1030 : rien n'est changé.
    - Déplacée par sa barre de titre jusque sous la barre : rien n'est changé.
    - Sans ancrage, redimensionnement au clavier (« Taille », flèche bas) jusqu'à 1089 : ramenée à 1040, haut gardé à 300 (`bord_bas_clavier.ps1`). Témoin avec la 1.1.1 : restée à 1078.
  - Pas essayé : ancrage des fenêtres désactivé dans Windows (réglage non modifié), application lancée en administrateur.
