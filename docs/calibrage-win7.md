# Calibrage sur une vraie barre de Windows 7

Le 9 décembre 2026, une machine virtuelle Windows 7 (VirtualBox 7.2, additions invitées, 3D activée, thème Aero) a servi de référence. Écran de la VM en 1920x1080 à 100 %, plein écran. Les captures sont prises sans perte par `VBoxManage controlvm <vm> screenshotpng` (pixels exacts de la VM, sans curseur) et rangées dans `docs/reference/vm/`, qui n'est pas versionné. Aucun pixel n'en est repris : elles servent seulement à mesurer.

## Méthode

Pour chaque état (survol, appui, bouton actif...), on compare la capture à celle de la barre au repos, au même endroit, et on exprime l'écart en opacité de blanc ajoutée (+) ou de noir ajoutée (−). On fait la même mesure sur notre rendu : `render_preview --etats <sortie.png> [dpi] [largeur] [exe]` dessine un état par ligne (repos en premier), un bouton à la position du premier bouton de la barre et la zone de droite à ses positions réelles, et affiche ces positions. Les deux séries de chiffres se lisent côte à côte.

## Barre

- Hauteur 40 (confirmée). Ligne 0 : filet sombre (environ 0,6 de noir sur le corps), ligne 1 : liseré clair (environ 0,4 de blanc), puis le corps. *Retirées dans la 1.2.0 par erreur de diagnostic, puis remises : voir [demarrage.md](demarrage.md#autres-demandes-du-même-jour).*
- Le corps est **uniforme** sur toute la hauteur : sur un fond uni, la couleur est la même de la ligne 2 à la ligne 39. Notre barre avait un reflet sur la moitié haute qui s'arrêtait net à mi-hauteur, et un assombrissement en dégradé : remplacés par un assombrissement constant (0,31, la moyenne de l'ancien dégradé). Le panneau des miniatures garde son dégradé.

### Verre exact (01/01/2027)
Barre et menu Démarrer de Windows 7 capturés devant sept fonds unis (noir, gris, blanc, rouge, vert, bleu, bleu ciel), couleur d'origine `#74B8FC`. Une seule formule redonne les sept couleurs du corps de la barre, à une unité près par canal :

`0,49 × fond flouté + 0,43 × couleur × luminosité du fond + 0,08 × couleur` (luminosité Rec. 709)

C'est celle déjà relevée pour le cadre du volume et du calendrier ([volets.md](volets.md)) ; elle est maintenant commune (`src/core/aero_glass.h`, `src/render/aero_glass.cpp`). L'ancien fond de la barre (teinte à 45 %, puis noir à 31 %) n'en tenait pas compte : trop clair devant du noir (36, 57, 78 au lieu de 9, 15, 20), bien trop sombre devant du blanc (133, 154, 175 au lieu de 184, 219, 253). Aucun réglage ne pouvait le compenser.

- **Filets du haut** : 0,60 de noir, puis 0,40 de blanc (avant : 0,55 et 0,38).
- **`barOpacity`** dose le verre : 100, celui de Windows 7 ; 0, le fond seul.
- **Fond `"clear"`** : il ne peut pas être lu ; une couche unie donne le même résultat devant un gris moyen.
- **Bouton Démarrer** : 54 unités contre le bord de l'écran, puis 5 de vide. Il était centré dans les 59 de sa zone, donc 2 pixels trop à droite.

Vérifié : `core_tests` et `symbol_tests` comparent le calcul puis le rendu aux valeurs relevées. Sur la barre réelle, avec `"color": "#74B8FC"`, une colonne vide **du milieu** est identique à celle de la machine virtuelle sur les 40 lignes et les sept fonds. Les bouts, non mesurés ce jour-là, ne l'étaient pas : voir ci-dessous.

Le panneau des miniatures garde son ancien verre, non comparé à Windows 7.

### Bouts plus sombres (01/01/2027)
Signalé par l'utilisateur, qui le voit aussi avec le thème Windows 7 Basic : la barre de Windows 7 est plus foncée à ses deux extrémités. Relevé colonne par colonne, à 1 niveau près sur les sept fonds :
- un voile noir de 23 %, le même du haut en bas, sauf sur les deux filets du haut qu'il ne touche pas ;
- **à gauche**, plein sous le bouton Démarrer (54 unités), effacé à 96 ;
- **à droite**, symétrique : plein à partir de 5 unités avant la zone de notification. Il la suit quand elle s'élargit (vérifié en 1280 et en 1920 de large).

Courbe du fondu dans `src/core/bar_shade.h`, testée ; rendu comparé dans `symbol_tests`. Barre réelle devant les sept fonds : 1 niveau d'écart au plus dans les deux fondus. Non relevé : sans bouton de langue, ni avec une autre échelle que 100 %.

**Menu Démarrer de Windows 7** : le même verre, sous un voile noir qui en garde 85 % en haut, 40 % au milieu et 99 % en bas ; ni ombre autour du menu, ni ombre sous le texte, ni bandes de reflet dans la machine virtuelle. Ce que permet Open-Shell : voir [m1.md](m1.md#menu-dopen-shell-au-plus-près-de-windows-7-01012027).

### Horloge sans halo et bouton du bureau (01/01/2027)
**Horloge** : nos chiffres avaient un halo sombre. Devant les sept fonds, Windows 7 n'a aucun pixel plus sombre que la barre autour des siens : halo retiré, sur un aperçu validé par l'utilisateur. Devant une fenêtre blanche, le contraste des chiffres passe de 5,0 à 2,4, comme sous Windows 7.

**« Afficher le bureau »** : relevé pixel par pixel devant quatre fonds unis, au repos, survolé et enfoncé. Chaque pixel se décrit par un noir et un blanc ajoutés au verre, à 1 niveau près. De dessous en dessus (`src/render/show_desktop_paint.cpp`, opacités en tables) :
- un cadre noir d'un filet, le même dans les trois états ;
- à l'intérieur, un voile : noir au repos, de 35 % en haut à presque rien en bas ; blanc au survol (32 à 7 %) et à l'appui (67 à 50 %) ;
- un reflet en biais, de 39 % dans le coin du haut à gauche à rien, coupé par une courbe qui va du bord droit, au septième filet, au bord gauche, au dix-septième ;
- un liseré blanc, plus vif en haut à gauche et en bas à droite.

Le bouton est posé sur le verre nu : le voile des bouts de la barre et ses filets du haut s'arrêtent avant lui (`BarEnds::stop`).

Vérifié : `symbol_tests` compare les trois états à 23 points relevés, devant deux fonds. Barre réelle au repos, devant les sept fonds, tous les pixels du bouton : écart moyen de 0,4 à 0,8 niveau sur 255, 10 au plus, sur le bord de la courbe. Survol et appui non mesurés sur la barre réelle.

## Boutons

- Premier bouton à x = 59, boutons de 60 de large (avec des icônes de 32), séparés de 2 (avant : 56, 56 et 1). Avec `iconSize` 28, le bouton fait 56. La valeur par défaut de `startZoneWidth` passe à 59.
- Le cadre d'un bouton ouvert occupe toute la hauteur, filet du haut de la barre compris (avant : il commençait un filet plus bas). Coins de 2 environ.
- Bouton inactif : voile blanc 0,30 en haut, 0,08 dès le milieu, avec un reflet venant du coin supérieur gauche (0,73 au total dans ce coin) ; liseré clair 0,82 en haut, 0,38 en bas. Bouton actif : 0,66 en haut, 0,37 aux trois cinquièmes, 0,52 en bas, reflet jusqu'à 0,85 ; liseré 1,0 puis 0,84. Notre ancien rendu était nettement plus terne (0,36 au mieux) et coupé net au milieu.
- Survol d'un bouton ouvert : le verre s'éclaircit (le liseré devient celui d'un bouton actif), la couleur de l'icône se concentre dans la moitié basse, surtout sous le curseur.
- Pile : chaque bord visible fait 4 (3 de verre, 1 de contour) ; avant : 3.
- Épingle survolée : un filet sombre puis un filet clair sur chaque bord (0,28 et 0,30 au plus), en pointe : nuls à 4 et à 38, maximum au milieu. Lueur blanche posée sur le bord bas : environ 10 de rayon, 9 de haut, 0,75 au ras du bord.
- Épingle enfoncée : un creux sombre (0,35 au milieu, nul en haut et en bas) entre les filets, filet sombre 0,53 ; l'icône se décale d'un pixel.

Écarts restants (en opacité) : 0,05 environ sur le cadre, jusqu'à 0,15 dans le bas d'un bouton survolé (la couleur exacte du halo dépend de l'icône).

## Zone de droite (positions)

De droite à gauche : bouton du bureau 15, **collé** à l'horloge (avant : 6 d'écart) ; horloge, 79 pour « 09/12/2026 » (marge totale de 17 autour de la largeur mesurée du texte, avant 8) ; 4 d'écart (avant 6) ; cases d'icônes de 24 ; case de la flèche de 24 (le réglage de 18 de `RightZoneMetrics` n'était pas utilisé, la barre passait déjà 24). Notre rendu tombe maintenant exactement sur les colonnes mesurées : flèche 1702 à 1725, icônes 1726 à 1821, horloge 1826 à 1904, bureau 1905 à 1919.

Vérifié : `render_preview --etats` comparé colonne à colonne aux captures (script local), positions identiques ; builds Release et Debug sans avertissement, tests verts.

## Zone de droite (apparence)

Mesures sur les survols et appuis de la flèche, d'une icône (réseau), de l'horloge et du bouton du bureau.

- **Icônes et horloge** : la même case gravée que l'épingle, mais en plateau : filets de 4 à 36 sur 40 (0,28 de noir à l'extérieur, 0,31 de blanc à l'intérieur, des deux côtés), lueur posée sur le bord bas, plus large sous l'horloge (13 environ). Appui : creux de 0,35 entre les filets, filets 0,53 et 0,23 jusqu'en bas. L'ancien survol de l'horloge (rectangle de verre arrondi) et l'ancien survol des icônes (filets clairs à l'extérieur à droite, lueur décollée du bord) sont remplacés.
- **Flèche** : bouton de 21 sur 20 centré dans sa case, un pixel sous le milieu. Contour sombre 0,30, renforcé sur les côtés jusqu'à 0,65 au milieu ; ligne claire en haut (0,87) et en bas (0,40), liseré de côté 0,25 ; verre 0,66 vers 0,21 sur la moitié haute, cassure nette, 0,03 à 0,11 en bas. Enfoncé : 0,74 vers 0,39 puis 0,24 à 0,32. Le triangle descend d'un pixel, sur la ligne mesurée.
- **Bureau** (*refait le 01/01/2027, voir [plus haut](#horloge-sans-halo-et-bouton-du-bureau-01012027)*) : trait sombre de chaque côté (0,28), liseré clair d'un filet (0,6 en haut, 0,12 au milieu, 0,38 en bas), reflet sur le cinquième haut. Survolé : 0,40 de blanc en haut à 0,07 en bas ; enfoncé : 0,74 à 0,50 (avant : enfoncé était plus terne que survolé).
- **Horloge** : la date descend d'un pixel ; les deux lignes tombent sur celles de Windows 7 (haut des chiffres à 8 et à 25).

Écarts restants : 0,05 environ sur les cases et l'horloge, 0,1 au plus sur la flèche. Les symboles eux-mêmes ont été refaits le 27/12/2026 (voir plus bas).

## Flou

Un Bloc-notes glissé sous la barre de la VM donne un bord net au-dessus de la barre et le même bord flouté dans la barre. En ajustant un flou gaussien (puis une teinte par canal) entre les deux profils, l'écart type qui reproduit le mieux la barre vaut **4** pixels (3,75 à 4,5 selon les lignes). Notre `blurRadius` est cet écart type, en unités : 4, déjà la valeur par défaut.

## Valeurs par défaut (version 1.1.0)

Les valeurs par défaut de `config.json` reprennent maintenant ces mesures : icônes de 32 (`iconSize`, au lieu de 28 : boutons de 60 comme sous Windows 7), verre Aero complet (`barOpacity` 100 au lieu de 60), flou de 4, premier bouton à 59, fond flouté, couleur de Windows. Une clé déjà écrite dans un `config.json` existant garde sa valeur.

Essais de la version 1.1.0 (barre lancée sur un dossier de configuration vide, donc avec ces valeurs par défaut) : boutons et zone de droite aux positions mesurées ; halo de survol d'un bouton ; menu du bouton de langue avec les trois langues installées, passage à l'anglais puis retour au français dans la fenêtre active ; panneau de la flèche ouvert par un clic, refermé par un second ; infobulle de l'horloge. Trouvé pendant ces essais : réduite par un autre programme puis rétablie, la barre ne replaçait pas sa zone de droite (calculée à la taille réduite) ; elle le fait maintenant à chaque changement de taille (`WM_SIZE`).

## Bouton de langue

Windows 7 affiche, à gauche de la flèche, l'abréviation de la langue de saisie de la fenêtre active (« FR »). Mesures : texte blanc sans lueur, haut des capitales à 13 sur 40 ; bouton de 20 sur 24 (largeur du texte plus 6), à 6 du haut, 6 avant la case de la flèche. Survolé, et tant que son menu est ouvert : un anneau clair d'un filet en haut et en bas, un contour sombre, un verre opaque coupé net au milieu, bleu acier en haut (82,130,164 vers 62,112,142), cyan en bas (5,86,120 vers 20,150,180), liseré plus clair. Enfoncé : le même dessin presque noir. Un clic ouvre le menu des langues : abréviation et nom de chaque langue, coche sur la langue en cours, puis (à la place de « Afficher la Barre de langue », sans équivalent ici) « Préférences linguistiques... », qui ouvre les réglages de Windows.

Fonctionnement : la langue est celle de la dernière fenêtre active d'une autre application (`GetKeyboardLayout` de son fil), relue à chaque activation de fenêtre et à chaque changement de langue (`HSHELL_LANGUAGE`), et au plus tard toutes les secondes. Le choix d'une langue rend le premier plan à cette fenêtre et lui envoie `WM_INPUTLANGCHANGEREQUEST`, comme le menu de langue de Windows : ni crochet ni injection. Le bouton suit le réglage `systemIcons`. Position dans l'aperçu : 1676 à 1695, comme sous Windows 7 ; texte sur les mêmes pixels.

Au passage : le halo des symboles et celui des icônes passent par une liste de commandes qui enregistre la transformation courante ; elle était appliquée une seconde fois au dessin. Sans effet dans la barre (aucune transformation), mais faux dès qu'il y en a une, comme dans l'aperçu : corrigé.

## Flèche, batterie, réseau et son (27/12/2026)
Les anciens symboles étaient lissés et posés sur une ombre floue ; ceux de Windows 7 sont nets et cernés d'un filet. Mesures dans la VM : la barre elle-même (flèche, batterie sur secteur, réseau filaire, son), et les états qu'elle n'affiche pas (Wi-Fi, niveaux de son, coupures) dessinés en 16 pixels sur fond noir puis blanc, ce qui donne couleur et opacité. Tout est redessiné par code (`src/render/notification_paint.cpp`), aucune image de Windows n'est reprise.

- **Commun** : grille de 16 unités au milieu de la case de 24, une unité sous le milieu de la barre ; formes blanches opaques, contour noir d'un pixel à 50 %, gris moyen pour les creux. L'ombre floue ne sert plus qu'au survol et à l'appui sur la flèche.
- **Flèche** : triangle en escalier de 7 sur 4, du blanc au gris bleuté (212, 217, 224), ombre plus dense en dessous.
- **Batterie** : corps de 9 sur 14 et niveau de 9 lignes ; sur secteur, une prise et son câble devant, au lieu de l'éclair. Débranchée (mesurée le 31/12/2026, VM débranchée) : même corps, sans la prise, recentré dans la grille : colonnes 8 à 16 de la case de 24, au lieu de 5 à 13 auparavant. Aux échelles où il reste un nombre impair de pixels, le pixel en trop est à gauche, comme sous Windows 7. Écart moyen avec Windows 7 : 0,9 niveau sur 255, 6 au plus. `tests/symbol_tests.cpp` mesure le centrage de 100 à 200 %.
- **Wi-Fi** : cinq barres de 2, espacées de 1, hautes de 2 à 10. Barre éteinte (mesurée le 29/12/2026 sur la même planche, qui contient les six états de 0 à 5) : même contour, intérieur noir à 30 % au lieu de 50 %, sous un voile blanc réglé sur la hauteur dans la grille et non dans la barre : 12 % à la ligne 3, 19 % à la ligne 6, 38 % à la ligne 12.
- **Réseau filaire** : écran sur pied avec un reflet coupé en biais, prise devant ; croix rouge sans connexion.
- **Son** : une, deux ou trois ondes (la première n'est alors qu'un point) ; le haut-parleur se recentre quand il y a moins de deux ondes. Coupé : pastille rouge « sens interdit » ; sans sortie audio : pastille à croix.

Vérifié avec `render_preview --symboles`, comparé pixel à pixel : Wi-Fi identique, écart moyen de 0,6 à 3 niveaux sur 255 pour les autres (4 à 6 pour les états barrés de rouge). Rendu aussi à 125, 150 et 200 %.

Limites : pas d'avertissement de batterie faible. Force du Wi-Fi : les six dessins sont ceux de Windows 7 (écart moyen de 0,3 niveau sur 255 au plus, 2,3 au pire pixel), mais pas forcément ses seuils, que la VM en réseau filaire ne montre pas ; voir [m6.md](m6.md#force-du-signal-wi-fi-29122026).
