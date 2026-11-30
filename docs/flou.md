# Flou réglable du fond de barre

## Pourquoi
Le flou de Windows (`SetWindowCompositionAttribute`, `ACCENT_ENABLE_BLURBEHIND`) était jugé trop fort, et cette API n'a aucun paramètre d'intensité. En mode `"backdrop": "blur"`, la barre calcule désormais elle-même son fond : elle relit l'image du fond d'écran, redessine la zone située derrière elle et la floute avec Direct2D.

## Réglage
`"blurRadius"` dans config.json : écart type du flou gaussien, en unités indépendantes du DPI (×1,25 à 125 %). 0 = fond d'écran net, 64 au plus, 12 par défaut. Relu à chaud comme les autres clés. Le mode `"clear"` est inchangé.

## Fonctionnement
- `src/shell/wallpaper.cpp` : image, ajustement et couleur de fond par l'API officielle `IDesktopWallpaper` (image propre à l'écran principal, sinon commune) ; décodage WIC. Si l'image est illisible, la copie de Windows (`%APPDATA%\Microsoft\Windows\Themes\TranscodedWallpaper`) est essayée. L'image est reproduite pour tout l'écran (depuis le 30/11/2026, pour servir aussi au panneau des miniatures).
- `src/core/wallpaper_layout.h` (testé) : placement de l'image pour Centrer, Mosaïque, Étirer, Ajuster, Remplir, Étendre.
- `src/render/renderer.cpp` : bords de l'écran prolongés (effet Border), flou gaussien, résultat mis en cache ; recalculé seulement si l'image, le rayon, la taille ou la position de la barre changent. Chaque image de la barre ne fait que recopier ce cache.
- Suivi des changements : `WM_SETTINGCHANGE` (`SPI_SETDESKWALLPAPER`) et, chaque seconde, une empreinte bon marché (registre `Control Panel\Desktop` et `Colors`, dates des fichiers de l'image et de la copie de Windows). L'image n'est relue que si l'empreinte, l'écran ou la zone change.
- En secours, si l'image ne peut pas être lue : flou de Windows, comme avant.

## Vérifié (30/11/2026, fond BMP 3840x2160 en « Remplir », 1920x1080 à 125 %)
- Build Release et Debug sans avertissement (/W4 /WX), tests unitaires verts (placement des six ajustements, marge du flou, lecture de `blurRadius`).
- Captures de la barre réelle (script local `flou.ps1`, config de test via `SEVENTASKBAR_CONFIG_DIR`) pour `clear` puis `blurRadius` 0, 4, 8, 12, 20, 32.
- Alignement : rayon 0 comparé au mode transparent (même dessin par-dessus) sur la zone vide de la barre : écart moyen 2/255, minimal sans décalage (un décalage d'un pixel ne fait pas mieux). Les écarts restants (max 50) sont sur les traits fins et nets de l'image : le filtre de réduction de WIC n'est pas exactement celui de Windows. Invisible dès que le flou dépasse quelques pixels.
- Barre native retrouvée dans son état d'origine après l'essai.

## Limites
- Une fenêtre glissée sous la barre ne se voit pas à travers en mode flou (le fond est le fond d'écran, pas l'écran).
- Fonds animés (Wallpaper Engine...) non suivis : c'est l'image fixe configurée dans Windows qui est floutée.
- Non testés : diaporama, Windows à la une, couleur unie, autres ajustements que « Remplir » sur l'écran réel (seulement en tests unitaires), plusieurs écrans, changement de DPI.

## Panneau des miniatures (30/11/2026)
Le panneau des miniatures a désormais le même fond que la barre, choix de l'utilisateur parmi trois options (flou calculé, flou de Windows, net) :
- `"blur"` : même flou calculé (même `blurRadius`), avec les mêmes couches de verre que la barre (`PaintGlassLayers`, `src/render/bar_background.cpp` : teinte, ombre et reflet dosés par `barOpacity`), même couleur ; `"clear"` : net ; `"color": "openshell"` : verre opaque façon menu d'Open-Shell. Le flou de Windows ne sert plus qu'en secours, quand l'image du fond d'écran est illisible, comme pour la barre.
- Première version : le panneau montrait le fond d'écran flouté à la place des fenêtres situées derrière lui ; jugé insuffisant (« pas de la vraie transparence »).
- **Version actuelle** (choix de l'utilisateur, option « capture ») : à chaque ouverture, 7taskbar capture la zone de l'écran située sous le panneau (`CaptureScreen`, `src/shell/screen_capture.cpp`, GDI), sa course de glissement et une marge pour le flou, sans la barre, puis la floute avec le même `blurRadius`. Si le panneau est déjà affiché (passage d'un bouton à l'autre), il est retiré des captures (`SetWindowDisplayAffinity`, `WDA_EXCLUDEFROMCAPTURE`) seulement le temps de la sienne (`DwmFlush`), puis remis : il reste visible dans les captures d'écran de l'utilisateur (une première version l'en excluait en permanence). La capture reste en mémoire le temps que le panneau est ouvert ; rien n'est enregistré ni envoyé.
- Limites : image figée à l'ouverture (une vidéo derrière ne bouge pas tant que le panneau est ouvert) ; sans exclusion possible, le fond d'écran sert de repli, puis le flou de Windows.
- Pour cela, le fond d'écran est lu pour **tout l'écran** (une fois par changement d'image ou d'écran, environ 8 Mo en mémoire), et partagé par la barre et le panneau ; `BackdropCache` (`src/render/backdrop.cpp`) ne calcule le flou que pour la zone affichée, à la position réelle du panneau (glissement d'ouverture compris).
- Vérifié (script local `panneau_derriere.ps1`) : fenêtre de test à bandes rouges et blanches derrière le panneau, ouvert au survol d'un bouton ; les bandes apparaissent floutées à travers le panneau, dans le prolongement des vraies ; le panneau figure dans la capture d'écran. Builds Release et Debug sans avertissement, tests verts. Non vérifié à l'écran : passage d'un bouton à l'autre panneau ouvert, modes `"clear"` et `"openshell"` pour le panneau, replis.

## Vraie transparence de la barre (30/11/2026)
Demande : voir, floutées, les fenêtres que l'on fait passer sous la barre.
- Aucune fenêtre sous la barre (cas normal, la zone de travail l'exclut) : le fond d'écran flouté, sans aucune capture.
- Des fenêtres passent dessous (`WindowsBehindBar` : visibles, non réduites, non masquées par DWM, hors bureau, hors fenêtres traversables et hors 7taskbar, d'après leurs **bords visibles** `DWMWA_EXTENDED_FRAME_BOUNDS` ; le rectangle d'une fenêtre agrandie déborde de 9 px sous la barre) : chacune est capturée par l'API de capture de fenêtres de Windows (`WindowCapturer`, `src/shell/window_capture.cpp`, Windows.Graphics.Capture : une session par fenêtre, sans bordure de capture ni curseur, au plus 8 fenêtres). Seule la partie qui recouvre la barre est copiée en mémoire ; les fenêtres sont posées sur le fond d'écran de la plus basse à la plus haute, puis l'ensemble est flouté comme d'habitude, **30 fois par seconde au plus** (réveil toutes les 15 ms, une image à chaque échéance de 33,3 ms, car les minuteurs de Windows n'ont qu'environ 15,6 ms de précision). Une fenêtre déplacée sans produire d'image nouvelle est recadrée à partir de sa dernière image.
- Première version écartée : capture de l'écran en retirant la barre des captures (`WDA_EXCLUDEFROMCAPTURE`) le temps de la sienne. Mesuré à 30 images/s : la barre était absente de 65 % des captures d'écran (223 relevés sur 342), donc des enregistrements. Piste « flou de Windows dosé par l'opacité de fenêtre » essayée aussi (banc `flou_dose.ps1`) : l'image reste nette sous un voile, pas un flou plus léger ; écartée.
- Limites : une fenêtre protégée contre la capture peut apparaître noire ou manquer ; une fenêtre dont la capture est refusée n'apparaît pas (fond d'écran à sa place) ; rien n'est enregistré ni envoyé ; pas de capture en mode `"clear"` (la transparence y est déjà réelle et en direct), en `"openshell"` (opaque) ni sous un jeu plein écran.
- Vérifié (instance de test en `"blur"`, `blurRadius` 4, `barOpacity` 60 ; scripts locaux `barre_derriere.ps1` et `barre_cadence.ps1`) : fenêtre à bandes sous la barre, visible floutée ; déplacée, la barre suit ; fermée, retour au fond d'écran ; pas de bordure jaune. Fenêtre changeant de couleur en continu : 30,3 changements d'image de la barre par seconde, **barre présente dans 431 relevés de capture d'écran sur 431**. Temps de calcul de 7taskbar sur 10 s : 63 ms sans fenêtre dessous, 141 ms avec une fenêtre fixe, 688 ms avec une fenêtre qui change en continu (environ 7 % d'un cœur). Builds Release et Debug sans avertissement, tests verts.
