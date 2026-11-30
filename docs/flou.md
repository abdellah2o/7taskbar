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
- **Compromis accepté** : le panneau s'ouvre souvent devant des fenêtres ; en mode `"blur"`, il montre le fond d'écran flouté à leur place.
- Pour cela, le fond d'écran est lu pour **tout l'écran** (une fois par changement d'image ou d'écran, environ 8 Mo en mémoire), et partagé par la barre et le panneau ; `BackdropCache` (`src/render/backdrop.cpp`) ne calcule le flou que pour la zone affichée, à la position réelle du panneau (glissement d'ouverture compris).
- Vérifié : capture du panneau ouvert au survol (souris posée sur un bouton puis remise en place) au-dessus de la barre, même rendu ; builds Release et Debug sans avertissement, tests verts. Non vérifié à l'écran : modes `"clear"` et `"openshell"` pour le panneau, secours par le flou de Windows.
