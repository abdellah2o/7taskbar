# Fond de la barre et du panneau des miniatures : flou, transparence, verre

État au 30/11/2026. Ce document décrit le fonctionnement actuel ; les versions écartées et leurs raisons sont dans l'[historique](#historique).

## Réglages (config.json)

| Clé | Effet |
|---|---|
| `"backdrop": "blur"` (défaut) | Ce qu'il y a derrière la barre (fond d'écran, et fenêtres qui passent dessous) est flouté par 7taskbar. |
| `"backdrop": "clear"` | Vraie transparence : ce qu'il y a derrière se voit net, en direct, sans aucune capture. |
| `"blurRadius"` | Intensité du flou de `"blur"` : écart type du flou gaussien, en unités indépendantes du DPI (×1,25 à 125 %). 0 = net, 64 au plus, 4 par défaut. |
| `"barOpacity"` | Dose du verre dessiné par-dessus : teinte, assombrissement, reflet (0 à 100, 60 par défaut). |
| `"color"` | Teinte du verre seulement, `"openshell"` compris depuis le 28/12/2026 : flou, transparence et dosage ne changent pas (voir [m1.md](m1.md#openshell-ne-change-plus-que-la-teinte-28122026)). |

Tout est relu à chaud. Le panneau des miniatures prend toujours le même fond que la barre.

## La barre

### Sans fenêtre dessous (cas normal)
Windows réserve la bande de la barre : les fenêtres agrandies s'arrêtent au-dessus. Derrière la barre, il n'y a donc d'habitude que le fond d'écran. 7taskbar le reproduit lui-même et le floute, sans aucune capture :
- `src/shell/wallpaper.cpp` : image, ajustement et couleur de fond par l'API officielle `IDesktopWallpaper` (image de l'écran principal, sinon commune) ; décodage WIC ; si l'image est illisible, la copie de Windows (`%APPDATA%\Microsoft\Windows\Themes\TranscodedWallpaper`). Seule la bande utile est reproduite : la barre et, au-dessus, la marge dont le flou a besoin (`BarWindow::BackdropArea`).
- `src/core/wallpaper_layout.h` (testé) : placement de l'image pour Centrer, Mosaïque, Étirer, Ajuster, Remplir, Étendre.
- Suivi des changements : `WM_SETTINGCHANGE` (`SPI_SETDESKWALLPAPER`) et, chaque seconde, une empreinte bon marché (registre `Control Panel\Desktop` et `Colors`, dates des fichiers). L'image n'est relue que si l'empreinte, l'écran ou la zone change.

### Fenêtres qui passent dessous
Quand on fait passer une fenêtre sous la barre, elle y apparaît floutée :
- **Détection**, toutes les 100 ms (`WindowsBehindBar`) : fenêtres visibles, non réduites, non masquées par DWM, hors bureau, hors fenêtres traversables et hors 7taskbar, d'après leurs **bords visibles** (`DWMWA_EXTENDED_FRAME_BOUNDS` : le rectangle d'une fenêtre agrandie déborde de 9 px sous la barre).
- **Capture fenêtre par fenêtre** (`src/shell/window_capture.cpp`, API Windows.Graphics.Capture), sur son propre fil depuis le 31/12/2026 (`WindowCapturer`, [plus bas](#capture-sur-son-propre-fil-31122026)) : une session par fenêtre, sans bordure de capture ni curseur, au plus 8 fenêtres. Seule la partie qui recouvre la barre est copiée en mémoire. Les fenêtres sont posées sur le fond d'écran de la plus basse à la plus haute, puis l'ensemble est flouté. La barre n'a jamais à être cachée des captures : elle reste visible dans les captures d'écran et les enregistrements de l'utilisateur.
- **Cadence : celle de l'écran** (fréquence réglée dans les paramètres d'affichage, `EnumDisplaySettingsW` ; 60 si inconnue). Les minuteurs ordinaires ne descendant pas sous environ 15,6 ms, un fil dédié attend sur un minuteur haute résolution (`FramePacer`, `src/ui/frame_pacer.cpp`) et prévient la barre, sans accumulation de messages. Il ne tourne que tant qu'une fenêtre est sous la barre. Entre deux détections, chaque image ne reprend que les fenêtres déjà repérées ; rien n'est recomposé si aucune image n'a changé.
- Pas de capture en `"clear"` (transparence déjà réelle) ni sous un jeu en plein écran.

### Rendu
`BackdropCache` (`src/render/backdrop.cpp`) : bords prolongés (effet Border), flou gaussien Direct2D, résultat gardé tant que l'image, le flou, la zone et le périphérique ne changent pas ; seule la zone affichée et la marge du flou sont envoyées à la carte graphique. Par-dessus, les couches de verre (`PaintGlassLayers`, `src/render/bar_background.cpp`) dosées par `barOpacity`.

## Le panneau des miniatures
Même fond que la barre (mêmes couches de verre, même couleur) :
- `"blur"` : à chaque ouverture, la zone de l'écran située sous le panneau (avec la course de son glissement et la marge du flou, sans la barre) est capturée (`CaptureScreen`, `src/shell/screen_capture.cpp`), puis floutée avec le même `blurRadius`. On voit donc les vraies fenêtres derrière lui. Si le panneau est déjà affiché (passage d'un bouton à l'autre), il est retiré des captures (`WDA_EXCLUDEFROMCAPTURE`) seulement le temps de la sienne (`DwmFlush`), puis remis. L'image est figée à l'ouverture.
- `"clear"` : net, transparent en direct.
- Si la capture est impossible : flou de Windows.

## Mémoire
Mesures (script local `memoire.ps1`, instance neuve avec la configuration de l'utilisateur en `"blur"`) :

| Moment | Avant optimisation | Après |
|---|---|---|
| Démarrage | 70,1 Mo | 44,7 Mo |
| Après des survols (panneau, aperçu) | 59,1 Mo | 33,7 Mo |
| Après une fenêtre sous la barre | 103,1 Mo, 2 424 handles, 40 fils | 48,6 Mo, 1 617 handles, 24 fils |

Corrections, sans effet sur le rendu : la capture des fenêtres utilise le même périphérique Direct3D que les surfaces (`AcquireSharedGraphics`, `src/render/surface.cpp`) au lieu d'en créer un second (+44 Mo jamais rendus), et le relâche quand plus aucune fenêtre n'est sous la barre ; seule la zone utile du fond d'écran est gardée et envoyée à la carte graphique (au lieu de l'écran entier, 8 Mo par copie). Au repos, rien ne croît (handles, objets GDI et mémoire stables sur une minute). Le reste est surtout le coût fixe du rendu par la carte graphique (pilote, Direct2D, DirectWrite) et des bibliothèques du shell (icônes).

**Relevé du 01/01/2027**, même grandeur (jeu de travail privé, la colonne « Mémoire » du Gestionnaire des tâches) : 59 Mo au démarrage, stables pendant 30 s ; 78 Mo après avoir ouvert le volume et le calendrier. L'écart avec les 44,7 Mo du tableau n'a pas été expliqué : les conditions diffèrent (fenêtres ouvertes, icônes hébergées) et les versions n'ont pas été comparées entre elles.

## Capture sur son propre fil (31/12/2026)
**Défaut :** la barre pouvait rester figée jusqu'à sa relance. Vu une fois pendant des essais, puis reproduit dans un programme à part, avec la même pile d'appels : `IGraphicsCaptureSession::Close()`, l'arrêt d'une capture, ne revient jamais quand le programme capturé vient d'être **arrêté de force**. L'appel était fait sur le fil d'interface.

| Fin du programme capturé | Résultat |
|---|---|
| arrêté de force, capture fermée aussitôt | bloqué, après 3 à 45 essais |
| arrêté de force, capture fermée 100 à 500 ms après | aucun blocage en 72 essais |
| fermeture normale | aucun blocage en 290 essais |
| fenêtre détruite proprement | aucun blocage en 138 essais |

Le type de fil COM (STA ou MTA) et `put_IsBorderRequired` n'y changent rien. L'incident d'origine suivait la fermeture normale d'un script : l'appel est le même, mais cette circonstance n'a pas été reproduite.

**Correction**, en deux protections :
1. **Fermeture retardée** (`CloseDelay`, `src/core/capture_watch.h`) : une capture devenue inutile est fermée 500 ms plus tard, et ce délai repart si la fenêtre vient de disparaître. Une fenêtre qui revient entre-temps garde sa capture. À l'écran, elle disparaît tout de suite.
2. **Fil séparé** (`src/shell/capture_thread.cpp`) : la barre envoie ses demandes et lit la dernière image, sans jamais attendre. Si un appel dure plus de 5 s, elle abandonne ce fil, en démarre un autre et l'écrit au journal. Au quatrième blocage, elle garde le fond d'écran seul jusqu'à sa relance.

Le périphérique graphique reste partagé avec le dessin de la barre : ses appels sur ce fil se font sous le verrou de Direct2D (`ID2D1Multithread`).

Vérifié :
- `capture_tests` : un faux Windows qui refuse, ou qui ne répond jamais (remplacement du fil, renoncement, fermeture de la barre pendant un blocage) ;
- vrai Windows, programme d'essai : 245 programmes arrêtés de force sans aucun blocage ; sans le délai, 4 blocages sur 230, pendant lesquels le fil d'interface n'a pas attendu plus de 0,2 ms ;
- vraie barre : 123 programmes arrêtés de force sous elle, images toujours composées, ni fil ni handle en plus ;
- fenêtre glissée en continu dessous : 143,7 images par seconde, environ 20 % d'un cœur.

## Coût processeur (écran à 144 Hz)
Script local `barre_cadence2.ps1` (message de diagnostic `kQueryBehindFramesMessage` : nombre d'images composées) :
- sans fenêtre sous la barre : négligeable (détection toutes les 100 ms) ;
- fenêtre immobile dessous : 47 ms de calcul sur 10 s ;
- fenêtre glissée en continu dessous : **144,7 images composées par seconde**, environ 27 % d'un cœur (recomposition et flou à chaque image).

## Vérifié
- Flou du fond d'écran : captures de la barre pour `blurRadius` 0, 4, 8, 12, 20, 32 (script local `flou.ps1`). Alignement : rayon 0 comparé au mode transparent, écart moyen 2/255, sans décalage ; écarts restants sur les traits fins (filtre de réduction de WIC différent de celui de Windows), invisibles dès que le flou dépasse quelques pixels.
- Fenêtres sous la barre (`barre_derriere.ps1`) : fenêtre à bandes floutée à travers la barre ; déplacée, la barre suit ; fermée, retour au fond d'écran ; pas de bordure jaune ; barre présente dans 431 relevés de capture d'écran sur 431 (`barre_cadence.ps1`).
- Panneau (`panneau_derriere.ps1`) : fenêtre à bandes floutée à travers le panneau, dans le prolongement des vraies ; panneau visible dans la capture d'écran.
- Builds Release et Debug sans avertissement, tests verts, après chaque étape.

## Limites
- Une fenêtre protégée contre la capture peut apparaître noire ou manquer ; une fenêtre dont la capture est refusée n'apparaît pas (fond d'écran à sa place).
- Fonds animés (Wallpaper Engine…) non suivis : c'est l'image fixe configurée dans Windows qui est floutée.
- Le panneau montre une image figée à son ouverture.
- Rien n'est enregistré ni envoyé : les captures restent en mémoire le temps de l'affichage.
- Non testés : diaporama, Windows à la une, couleur unie, ajustements autres que « Remplir » à l'écran (seulement en tests unitaires), plusieurs écrans, changement de DPI, panneau en `"clear"` et `"openshell"`, passage d'un bouton à l'autre panneau ouvert, replis par le flou de Windows.

## Historique
1. **Flou de Windows** (`SetWindowCompositionAttribute`, `ACCENT_ENABLE_BLURBEHIND`) : jugé trop fort, sans réglage d'intensité.
2. **Flou calculé sur le fond d'écran**, réglable par `blurRadius` (12 puis 4 par défaut) : les fenêtres glissées sous la barre ne se voyaient pas.
3. Panneau des miniatures : d'abord le fond d'écran flouté à la place des fenêtres derrière lui (« pas de la vraie transparence »), puis la capture à l'ouverture. Une première version l'excluait des captures en permanence : il disparaissait des captures d'écran de l'utilisateur.
4. Barre, fenêtres dessous : d'abord une capture de l'écran en cachant la barre des captures le temps de la sienne. Mesuré à 30 images/s, la barre était absente de **65 %** des captures d'écran (223 relevés sur 342), donc des enregistrements ; écartée.
5. Piste « flou de Windows dosé par l'opacité de fenêtre » (banc `flou_dose.ps1`) : l'image reste nette sous un voile, ce n'est pas un flou plus léger ; écartée.
6. Capture fenêtre par fenêtre (actuelle), d'abord à 30 images/s, puis à la fréquence de l'écran.
7. Optimisation de la mémoire (voir plus haut).
