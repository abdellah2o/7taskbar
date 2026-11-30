# Flou réglable du fond de barre

## Pourquoi
Le flou de Windows (`SetWindowCompositionAttribute`, `ACCENT_ENABLE_BLURBEHIND`) était jugé trop fort, et cette API n'a aucun paramètre d'intensité. En mode `"backdrop": "blur"`, la barre calcule désormais elle-même son fond : elle relit l'image du fond d'écran, redessine la zone située derrière elle et la floute avec Direct2D.

## Réglage
`"blurRadius"` dans config.json : écart type du flou gaussien, en unités indépendantes du DPI (×1,25 à 125 %). 0 = fond d'écran net, 64 au plus, 12 par défaut. Relu à chaud comme les autres clés. Le mode `"clear"` est inchangé.

## Fonctionnement
- `src/shell/wallpaper.cpp` : image, ajustement et couleur de fond par l'API officielle `IDesktopWallpaper` (image propre à l'écran principal, sinon commune) ; décodage WIC. Si l'image est illisible, la copie de Windows (`%APPDATA%\Microsoft\Windows\Themes\TranscodedWallpaper`) est essayée. Seule la bande utile est conservée : la barre et, au-dessus, trois écarts types pour alimenter le flou.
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
