# Fenêtres du volume et du calendrier (31/12/2026)

Un clic sur le son ou sur l'horloge ouvrait les panneaux de Windows 11. Il ouvre maintenant des fenêtres refaites d'après Windows 7. Un clic droit garde l'accès aux panneaux de Windows : réglages rapides (Win+A) sur le son, calendrier et notifications (Win+N) sur l'horloge. Réseau et batterie ne changent pas.

## Mesures

Machine virtuelle Windows 7 (voir [calibrage-win7.md](calibrage-win7.md)), en 1280 x 954. La souris de la machine virtuelle est pilotée par l'interface COM de VirtualBox, ce qui permet de relever chaque état : survols, appuis, glissement, son coupé, niveau sonore, vues du calendrier. Cadre et ombre mesurés sur fond noir puis blanc. Captures non versionnées ; aucun pixel n'en est repris.

**Cadre** (`src/render/aero_panel.cpp`) : 8 unités, soit un filet noir et un filet blanc à 80 %, 4 de verre, un filet blanc à 56 % et un filet gris foncé. Volume 84 x 305, calendrier 345 x 263, à 8 unités de la barre et du bord de l'écran. Panneau blanc, bande basse de 43.

**Verre** : couleur = 0,49 x fond flouté + 0,43 x couleur x luminosité du fond + 0,08 x couleur, avec la luminosité Rec. 709. Cette formule redonne les valeurs relevées à une unité près, sur noir, sur blanc et sur le fond d'écran bleu.

**Reflet** : sur les côtés, de 37 % à 83 % jusqu'à 26 % de la hauteur, puis chute nette et extinction à 160 unités du haut ; en haut, 37 % près des coins, 6 % à 170 unités.

**Ombre et coins** : ceux d'une fenêtre active d'Aero Peek (`src/render/window_frame.cpp`, mis en commun ; rendu de l'aperçu inchangé au pixel près).

**Volume** : curseur de 0 (191) à 100 (77,5). Dans la glissière, le niveau du son : en gris tel qu'il est produit, en vert multiplié par le volume.

**Horloge** : cadran de 62 de rayon ; son reflet est un cercle de rayon 102 centré à (30, 85) du centre. Les aiguilles avancent par à-coups, celle des heures toutes les 12 minutes.

**Enceinte** : redessinée avec les reflets relevés sur celle de Windows 7. Sur le cône, des secteurs clairs et sombres en éventail autour du dôme ; sur les deux couronnes, des arcs plus ou moins brillants ; sur le côté droit, une tache bleutée entre deux zones claires. Le haut-parleur est légèrement incliné, comme la façade.

## Comportement relevé et repris

- Ouverture et fermeture immédiates, sans fondu.
- Volume : flèches 1, molette 2, page et clic sur la glissière 20, Origine et Fin 100 et 0. Bouger le curseur rétablit un son coupé. Un son se joue une fois le réglage fini. Bulle de valeur pendant le glissement.
- Calendrier : de 1900 à 2099. Un mois qui commence le premier jour de la semaine garde au-dessus une semaine du mois précédent. Une flèche choisit le premier du mois ; Page précédente ou suivante garde le jour. Un clic sur le titre passe à l'année, la décennie puis le siècle ; un clic sur la date du haut revient à aujourd'hui.
- Animations : le mois glisse en 260 ms, l'année zoome en 200 ms (durées estimées sur des rafales d'images espacées de 20 ms).

Non relevé, choisi ici : la molette change de mois dans le calendrier.

## Fonctionnement

- `PanelWindow` (`src/ui/panel_window.cpp`) : place, cadre, ombre et fermeture, communs aux deux. L'ombre est une fenêtre à part, que la souris traverse. Le fond du verre est une copie de l'écran prise à l'ouverture : il ne suit pas une vidéo qui joue derrière.
- Fermeture : Échap, second clic, autre fenêtre au premier plan, ou clic ailleurs (l'état des boutons de la souris est relu toutes les 40 ms, sans crochet).
- Volume et niveau sonore : `IAudioEndpointVolume` et `IAudioMeterInformation`, relus 30 fois par seconde tant que la fenêtre est ouverte.
- Liens : mélangeur (`sndvol.exe`), appareils (`mmsys.cpl`), date et heure (`timedate.cpl`), lancés depuis le dossier System32. Ce sont les fenêtres d'origine, encore présentes dans Windows 11.
- Dates : `src/core/calendar.h`, sans Windows. Noms des jours et des mois, premier jour de la semaine et formats : ceux du compte.

## Vérifié

- `core_tests` : tous les jours de 1900 à 2099, navigation, limites, zones cliquables.
- `render_preview --volume` et `--calendrier`, comparés aux captures : 0,3 à 1 niveau d'écart moyen sur 255 pour le cadre et l'ombre, 0,8 pour la glissière, 0,1 à 0,4 pour les lettres. L'enceinte (5,1) et le cadran (4,5) sont redessinés d'après leur allure, pas copiés. Rendu aussi à 125, 150 et 200 %.
- Barre réelle, par messages envoyés à ses fenêtres : ouverture, glissement, touches, molette, coupure, clic sur la glissière, volume changé ailleurs, Échap, navigation et animations du calendrier. Ouverture en 20 ms, 0,3 s la première fois. 43 ouvertures de chaque fenêtre : handles et mémoire stables.
- Barre réelle, avec de vrais clics : la fenêtre prend le clavier, un clic ailleurs la ferme et arrive à sa cible, le second clic la ferme et rend le premier plan. Les trois liens ouvrent la bonne fenêtre de Windows.
- Non vérifiés : plusieurs écrans, changement d'échelle à chaud, autre langue que le français.

## Casque branché, fenêtre ouverte (31/12/2026)

Constaté par l'utilisateur, avec un casque en jack : la fenêtre du volume suivait la nouvelle sortie à sa prochaine ouverture, mais pas tant qu'elle restait ouverte. La prise jack est ici un **second appareil** (« Headphone » à côté de « Speaker ») : l'ancien reste actif et répond toujours, alors que la fenêtre ne changeait que s'il ne répondait plus.

- Elle compare maintenant la sortie par défaut à la sienne quatre fois par seconde (`VolumeControl::Follow`) : volume, coupure, nom et indicateur de la barre suivent.
- Un glissement ou un appui en cours est abandonné au changement : poursuivi, il porterait d'un coup le casque au volume des haut-parleurs.
- Sans aucune sortie pendant une seconde, elle se ferme ; un instant sans sortie entre deux appareils ne la ferme plus.

`volume_tests` vérifie la reprise avec de faux appareils : casque branché, débranché, absence passagère, connexion perdue. L'abandon du glissement n'est vérifié que par relecture.

## Son au relâchement du curseur (31/12/2026)

`MessageBeep` jouait le son par défaut de Windows 11 (« Windows Background.wav »). La fenêtre joue maintenant « Windows Ding.wav », celui de Windows 7, que Windows 11 garde dans son dossier `Media` (`src/shell/volume_sample.cpp`). Il y est lu au moment de le jouer : aucun son n'est fourni avec 7taskbar. Reconnu à l'oreille par l'utilisateur, pas comparé au fichier de Windows 7.

Seul le son d'origine de Windows 11 est remplacé (`src/core/volume_sample.h`, testé) : un autre son choisi dans les réglages, ou aucun, est respecté. Si le fichier manque, le son par défaut est joué. Le fil d'interface n'attend pas la lecture (0,5 ms au plus).

Quand il sonne, relevé dans la machine virtuelle en écoutant sa sortie audio, et refait à l'identique :

| Geste | « Ding » |
|---|---|
| relâcher le curseur ou la glissière, même sans avoir rien changé | oui |
| relâcher une flèche, Page ou Début, même à la limite | oui |
| molette | non |
| Maj ou Ctrl enfoncée et molette | non, et le volume ne bouge pas |
| relâcher Maj ou Tab ; couper ou rétablir le son | non |

Les lettres, elles, sonnent à l'appui : voir plus bas.

La première version ne sonnait que si le volume avait changé, et gardait ce son en attente après la molette, jusqu'à la touche suivante. Vérifié sur la barre réelle, son compris.

## Clic maintenu et touches (01/01/2027)

**Défaut :** en gardant le bouton enfoncé sur la glissière, le curseur pouvait faire des allers-retours sans fin (50, 70, 50… en visant 60). Le sens était recalculé à chaque page, toutes les 90 ms, une cadence estimée et non relevée.

Relevé dans la machine virtuelle, image par image, et refait à l'identique :
- le **sens est fixé à l'appui** et ne change plus. De 70 en visant 60, le volume passe à 50 et y reste ;
- une page tout de suite, puis une **toutes les 500 ms**, et une à chaque mouvement de la souris, tant qu'elle est plus loin dans ce sens. De 70 en visant 60 puis 20 : 50, 30, 10. Remonter la souris ne fait rien ;
- arrêt quand la souris est sur le curseur : jusqu'à 6 unités de son milieu, mesuré au pixel dans les deux sens.

| Touche | Effet sous Windows 7 |
|---|---|
| lettres (avec Maj ou Ctrl aussi), é, chiffres, virgule, Retour arrière | « ding » à l'appui |
| M | ferme la fenêtre et ouvre le mélangeur, sans « ding » |
| V, Espace | rien |
| Suppr, F5 | rien |
| Entrée | ferme la fenêtre, sans « ding » |

Les 26 lettres ont été essayées une par une. V n'a aucun effet visible ; c'est sans doute un raccourci vers le curseur, qui a déjà le clavier (supposé).

Décisions dans `src/core/panel_layout.h` (`VolumePageWay`, `VolumeAfterPage`, `VolumeAfterCharacter`), testées. Les mêmes gestes, refaits sur la vraie fenêtre avec un faux volume (hors git), donnent les mêmes valeurs que Windows 7. Touches essayées aussi sur la barre réelle, son compris.

## Écarts connus

- Alt avec une lettre ne fait rien sous Windows 7 ; non essayé ici.
- Les chiffres diffèrent un peu : Segoe UI a changé depuis Windows 7.
- L'image de l'appareil est toujours une enceinte, même avec un casque.
- Pas de navigation au clavier entre les boutons du volume (touche Tab).
