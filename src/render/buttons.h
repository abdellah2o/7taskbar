#pragma once

#include <d2d1_1.h>

#include <string>

#include "core/geometry.h"
#include "render/flyout_paint.h"
#include "shell/icons.h"

namespace seventaskbar {

struct ButtonVisual {
    Rect bounds;
    IconPtr icon;
    bool running = true;     // sans cadre sinon (appli épinglée non lancée)
    bool active = false;
    bool pressed = false;
    float hover = 0.0f;      // 0 à 1, pour le fondu du halo
    float cursorX = 0.0f;    // abscisse du curseur dans la barre, en pixels
    float attention = 0.0f;  // 0 à 1, intensité de l'orange
    int windows = 1;         // au-delà de 1 : effet de pile
    std::wstring label;      // vide : icône seule, centrée
};

// Très léger halo noir diffus autour d'une icône survolée (silhouette floutée),
// à dessiner juste avant l'icône. `u` : pixels par unité ; `strength` : 0 à 1.
void DrawIconHalo(ID2D1DeviceContext* context, ID2D1Bitmap* icon, const D2D1_RECT_F& box,
                  float u, float strength) noexcept;

// Lueur blanche posée sur le bord bas d'un élément survolé (`box`), comme sous
// Windows 7 : demi-ellipse d'environ 10 unités de rayon (14 au plus pour un
// élément large), 9 de haut, presque blanche au ras du bord.
void DrawBottomGlow(ID2D1DeviceContext* context, const D2D1_RECT_F& box, float u,
                    float strength) noexcept;

// Forme des filets d'une case gravée.
enum class EngravedShape {
    Button,  // épingle non lancée : filets en pointe, trait sombre puis clair de chaque côté
    Slot,    // icônes et horloge de la zone de droite : filets en plateau, trait sombre à l'extérieur
};

// Case survolée sans cadre, mesurée sous Windows 7 : un filet gravé de chaque
// côté (trait sombre et trait clair) estompé vers ses extrémités, et la lueur
// du bas. Enfoncée : un creux sombre sur toute la case et des filets plus
// marqués. `strength` : fondu du survol, 0 à 1.
void DrawEngravedHover(ID2D1DeviceContext* context, const D2D1_RECT_F& box, float line,
                       float u, EngravedShape shape, float strength, bool pressed) noexcept;

// `line` : épaisseur d'un filet en pixels. `icon` peut être nul.
void DrawTaskButton(ID2D1DeviceContext* context, const ButtonVisual& button,
                    ID2D1Bitmap1* icon, int iconSize, float line, GlowText* text = nullptr,
                    int dpi = 96) noexcept;

}  // namespace seventaskbar
