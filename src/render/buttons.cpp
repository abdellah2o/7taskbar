#include "render/buttons.h"

#include <d2d1effects.h>
#include <wrl/client.h>

#include <algorithm>
#include <cmath>

#include "core/icon_color.h"
#include "render/gradients.h"

using Microsoft::WRL::ComPtr;

namespace seventaskbar {
namespace {

// Largeur d'un bord de pile, en filets (Windows 7 : 3 de verre et 1 de
// contour), et nombre de bords au maximum.
constexpr float kStackStep = 4.0f;
constexpr int kMaxStackEdges = 2;

D2D1_COLOR_F White(float alpha) noexcept { return D2D1::ColorF(1.0f, 1.0f, 1.0f, alpha); }
D2D1_COLOR_F Black(float alpha) noexcept { return D2D1::ColorF(0.0f, 0.0f, 0.0f, alpha); }
D2D1_COLOR_F Tinted(const Rgba& c, float alpha) noexcept {
    return D2D1::ColorF(c.r, c.g, c.b, alpha);
}

D2D1_RECT_F Inset(const D2D1_RECT_F& r, float by) noexcept {
    return D2D1::RectF(r.left + by, r.top + by, r.right - by, r.bottom - by);
}

D2D1_ROUNDED_RECT Rounded(const D2D1_RECT_F& r, float radius) noexcept {
    return D2D1::RoundedRect(r, radius, radius);
}

float Mix(float a, float b, float t) noexcept { return a + (b - a) * t; }

// Contour sombre (plus marqué en haut), puis liseré clair intérieur. `light` :
// 0 pour un bouton inactif, 1 pour un bouton actif ou survolé. Valeurs
// mesurées sous Windows 7 (opacité de blanc ou de noir ajoutée au fond).
void DrawFrameEdges(ID2D1DeviceContext* context, const D2D1_RECT_F& frame, float line,
                    float light) noexcept {
    const D2D1_GRADIENT_STOP outline[] = {
        {0.0f, Black(0.72f)},
        {1.0f, Black(0.48f)},
    };
    if (const auto brush = VerticalGradient(context, frame.top, frame.bottom, outline)) {
        context->DrawRoundedRectangle(Rounded(Inset(frame, line * 0.5f), line * 2.0f),
                                      brush.Get(), line);
    }
    const D2D1_GRADIENT_STOP rim[] = {
        {0.0f, White(Mix(0.82f, 1.0f, light))},
        {0.5f, White(Mix(0.60f, 0.92f, light))},
        {1.0f, White(Mix(0.38f, 0.84f, light))},
    };
    if (const auto brush = VerticalGradient(context, frame.top, frame.bottom, rim)) {
        context->DrawRoundedRectangle(Rounded(Inset(frame, line * 1.5f), line * 1.0f),
                                      brush.Get(), line);
    }
}

// Remplissage vitreux d'un bouton ouvert : voile blanc dégressif vers le bas,
// avec un reflet venant du coin supérieur gauche. `light` : 0 inactif (0,30 en
// haut, 0,08 dès le milieu), 1 actif (0,66 en haut, 0,37 aux trois cinquièmes,
// 0,52 en bas), mesuré sous Windows 7.
void DrawFrameGlass(ID2D1DeviceContext* context, const D2D1_RECT_F& frame, float line,
                    float light, bool pressed) noexcept {
    const D2D1_ROUNDED_RECT shape = Rounded(Inset(frame, line), line * 1.0f);
    const D2D1_GRADIENT_STOP body[] = {
        {0.0f, White(Mix(0.30f, 0.66f, light))},
        {0.58f, White(Mix(0.08f, 0.37f, light))},
        {1.0f, White(Mix(0.08f, 0.52f, light))},
    };
    if (const auto brush = VerticalGradient(context, frame.top, frame.bottom, body)) {
        context->FillRoundedRectangle(shape, brush.Get());
    }
    const D2D1_GRADIENT_STOP glare[] = {
        {0.0f, White(Mix(0.60f, 0.56f, light))},
        {1.0f, White(0.0f)},
    };
    const float width = frame.right - frame.left;
    const float height = frame.bottom - frame.top;
    if (const auto brush = RadialGradient(context, D2D1::Point2F(frame.left, frame.top),
                                          width * 0.85f, height * 0.85f, glare)) {
        context->FillRoundedRectangle(shape, brush.Get());
    }
    if (pressed) {
        // Ombre intérieure : le bouton s'enfonce.
        const D2D1_GRADIENT_STOP shadow[] = {
            {0.0f, Black(0.38f)},
            {0.4f, Black(0.18f)},
            {1.0f, Black(0.08f)},
        };
        if (const auto brush = VerticalGradient(context, frame.top, frame.bottom, shadow)) {
            context->FillRoundedRectangle(shape, brush.Get());
        }
    }
}

// Orange de la demande d'attention.
void DrawAttention(ID2D1DeviceContext* context, const D2D1_RECT_F& frame, float line,
                   float level) noexcept {
    const D2D1_ROUNDED_RECT shape = Rounded(Inset(frame, line), line * 2.0f);
    const D2D1_GRADIENT_STOP orange[] = {
        {0.0f, D2D1::ColorF(1.0f, 0.78f, 0.42f, 0.85f)},
        {0.5f, D2D1::ColorF(0.93f, 0.47f, 0.07f, 0.80f)},
        {1.0f, D2D1::ColorF(1.0f, 0.62f, 0.12f, 0.90f)},
    };
    if (const auto brush = VerticalGradient(context, frame.top, frame.bottom, orange)) {
        brush->SetOpacity(level);
        context->FillRoundedRectangle(shape, brush.Get());
    }
    const D2D1_GRADIENT_STOP core[] = {
        {0.0f, D2D1::ColorF(1.0f, 0.93f, 0.62f, 0.75f)},
        {1.0f, D2D1::ColorF(1.0f, 0.75f, 0.25f, 0.0f)},
    };
    const float width = frame.right - frame.left;
    const float height = frame.bottom - frame.top;
    if (const auto brush = RadialGradient(
            context, D2D1::Point2F(frame.left + width * 0.5f, frame.bottom), width * 0.6f,
            height * 0.75f, core)) {
        brush->SetOpacity(level);
        context->FillRoundedRectangle(shape, brush.Get());
    }
}

// Halo teinté par l'icône, dont le foyer suit le curseur. Sous Windows 7, la
// couleur se concentre dans la moitié basse, surtout sous le curseur, sur un
// verre éclairci (voir DrawTaskButton).
void DrawHalo(ID2D1DeviceContext* context, const D2D1_RECT_F& frame, float line,
              const Rgba& color, float cursorX, float strength) noexcept {
    const D2D1_ROUNDED_RECT shape = Rounded(Inset(frame, line), line * 1.0f);
    const float width = frame.right - frame.left;
    const float height = frame.bottom - frame.top;
    const float x = std::clamp(cursorX, frame.left, frame.right);

    // Voile coloré, nul en haut.
    const D2D1_GRADIENT_STOP wash[] = {
        {0.0f, Tinted(color, 0.0f)},
        {0.45f, Tinted(color, 0.15f)},
        {1.0f, Tinted(color, 0.45f)},
    };
    if (const auto brush = VerticalGradient(context, frame.top, frame.bottom, wash)) {
        brush->SetOpacity(strength);
        context->FillRoundedRectangle(shape, brush.Get());
    }
    // Lumière colorée, posée sur le bas sous le curseur.
    const D2D1_GRADIENT_STOP glow[] = {
        {0.0f, Tinted(color, 0.75f)},
        {0.5f, Tinted(color, 0.36f)},
        {1.0f, Tinted(color, 0.0f)},
    };
    const D2D1_POINT_2F focus = D2D1::Point2F(x, frame.bottom);
    if (const auto brush =
            RadialGradient(context, focus, width * 0.75f, height * 0.85f, glow)) {
        brush->SetOpacity(strength);
        context->FillRoundedRectangle(shape, brush.Get());
    }
    // Cœur clair.
    const D2D1_GRADIENT_STOP core[] = {
        {0.0f, White(0.40f)},
        {1.0f, White(0.0f)},
    };
    if (const auto brush =
            RadialGradient(context, focus, width * 0.30f, height * 0.35f, core)) {
        brush->SetOpacity(strength);
        context->FillRoundedRectangle(shape, brush.Get());
    }
}

// Renvoie l'abscisse du bord droit de l'icône. `halo` : force du halo noir
// diffus de survol (0 : aucun).
float DrawIcon(ID2D1DeviceContext* context, const ButtonVisual& button,
               const D2D1_RECT_F& frame, ID2D1Bitmap1* icon, int iconSize, float line,
               float u, float halo) noexcept {
    // L'icône rétrécit avec le bouton ; enfoncée, elle descend d'un filet.
    const float size = std::min(static_cast<float>(iconSize),
                                std::max(1.0f, frame.right - frame.left - line * 4.0f));
    const float shift = button.pressed ? line : 0.0f;
    // Avec un libellé, l'icône est à gauche ; sinon centrée.
    const float x = (button.label.empty()
                         ? std::floor((frame.left + frame.right - size) * 0.5f)
                         : frame.left + line * 6.0f) +
                    shift;
    const float y = std::floor((static_cast<float>(button.bounds.top + button.bounds.bottom) -
                                size) *
                               0.5f) +
                    shift;
    const D2D1_RECT_F box = D2D1::RectF(x, y, x + size, y + size);
    DrawIconHalo(context, icon, box, u, halo);
    context->DrawBitmap(icon, box, 1.0f, D2D1_INTERPOLATION_MODE_HIGH_QUALITY_CUBIC);
    return x + size;
}

}  // namespace

void DrawIconHalo(ID2D1DeviceContext* context, ID2D1Bitmap* icon, const D2D1_RECT_F& box,
                  float u, float strength) noexcept {
    // « Très très léger » à la demande : large flou, peu d'opacité.
    constexpr float kHaloSigma = 3.0f;  // unités
    constexpr float kHaloAlpha = 0.32f;
    if (!icon || strength <= 0.0f) {
        return;
    }
    ComPtr<ID2D1CommandList> shape;
    ComPtr<ID2D1Image> previous;
    ComPtr<ID2D1Effect> shadow;
    if (FAILED(context->CreateCommandList(&shape)) ||
        FAILED(context->CreateEffect(CLSID_D2D1Shadow, &shadow))) {
        return;
    }
    context->GetTarget(&previous);
    context->SetTarget(shape.Get());
    context->DrawBitmap(icon, box, 1.0f, D2D1_INTERPOLATION_MODE_HIGH_QUALITY_CUBIC);
    context->SetTarget(previous.Get());
    if (FAILED(shape->Close())) {
        return;
    }
    shadow->SetInput(0, shape.Get());
    shadow->SetValue(D2D1_SHADOW_PROP_BLUR_STANDARD_DEVIATION, kHaloSigma * u);
    shadow->SetValue(D2D1_SHADOW_PROP_COLOR,
                     D2D1::Vector4F(0.0f, 0.0f, 0.0f, kHaloAlpha * std::min(strength, 1.0f)));
    // La liste a enregistré l'icône avec la transformation courante.
    D2D1_MATRIX_3X2_F transform{};
    context->GetTransform(&transform);
    context->SetTransform(D2D1::IdentityMatrix());
    context->DrawImage(shadow.Get());
    context->SetTransform(transform);
}

void DrawBottomGlow(ID2D1DeviceContext* context, const D2D1_RECT_F& box, float u,
                    float strength) noexcept {
    if (strength <= 0.0f) {
        return;
    }
    const float s = std::min(strength, 1.0f);
    const D2D1_GRADIENT_STOP glow[] = {
        {0.0f, White(0.75f * s)},
        {1.0f, White(0.0f)},
    };
    const float width = box.right - box.left;
    const D2D1_POINT_2F center = D2D1::Point2F((box.left + box.right) * 0.5f, box.bottom);
    const float radiusX = std::min(std::clamp(width * 0.17f, 10.0f * u, 14.0f * u), width * 0.45f);
    const float radiusY = 9.0f * u;
    if (const auto brush = RadialGradient(context, center, radiusX, radiusY, glow)) {
        context->FillRectangle(D2D1::RectF(center.x - radiusX, box.bottom - radiusY,
                                           center.x + radiusX, box.bottom),
                               brush.Get());
    }
}

void DrawEngravedHover(ID2D1DeviceContext* context, const D2D1_RECT_F& box, float line,
                       float u, EngravedShape shape, float strength, bool pressed) noexcept {
    if (strength <= 0.0f && !pressed) {
        return;
    }
    const float s = pressed ? 1.0f : std::min(strength, 1.0f);
    const bool slot = shape == EngravedShape::Slot;
    const float height = box.bottom - box.top;
    const float left = std::floor(box.left);
    const float right = std::floor(box.right);
    // Creux de l'appui : nul en haut et en bas, 0,35 au milieu.
    if (pressed) {
        const D2D1_GRADIENT_STOP bowl[] = {
            {0.07f, Black(0.0f)},
            {slot ? 0.38f : 0.48f, Black(0.35f)},
            {slot ? 0.65f : 0.50f, Black(0.35f)},
            {slot ? 0.95f : 0.88f, Black(0.0f)},
        };
        if (const auto brush = VerticalGradient(context, box.top, box.bottom, bowl)) {
            // Entre les filets, qui gardent leur propre teinte.
            context->FillRectangle(
                D2D1::RectF(left + 2.0f * line, box.top, right - 2.0f * line, box.bottom),
                brush.Get());
        }
    }
    // Filets : de 4 à 36 unités sur 40 en plateau (cases), de 4 à 38 en pointe
    // (épingles).
    // Enfoncée, une case garde ses filets jusqu'en bas.
    const float top = std::floor(box.top + height * 0.10f);
    const float bottom =
        std::ceil(box.bottom - height * (slot ? (pressed ? 0.0f : 0.10f) : 0.05f));
    const float darkAlpha = pressed ? 0.53f : 0.28f;
    const float lightAlpha = pressed ? (slot ? 0.23f : 0.06f) : 0.31f;
    const D2D1_GRADIENT_STOP darkSlot[] = {
        {0.0f, Black(0.0f)}, {0.34f, Black(darkAlpha)}, {0.69f, Black(darkAlpha)}, {1.0f, Black(0.0f)}};
    const D2D1_GRADIENT_STOP lightSlot[] = {
        {0.0f, White(0.0f)}, {0.34f, White(lightAlpha)}, {0.69f, White(lightAlpha)}, {1.0f, White(0.0f)}};
    const D2D1_GRADIENT_STOP darkPeak[] = {
        {0.0f, Black(0.0f)}, {0.5f, Black(darkAlpha)}, {1.0f, Black(0.0f)}};
    const D2D1_GRADIENT_STOP lightPeak[] = {
        {0.0f, White(0.0f)}, {0.5f, White(lightAlpha)}, {1.0f, White(0.0f)}};
    const auto darkBrush = slot ? VerticalGradient(context, top, bottom, darkSlot)
                                : VerticalGradient(context, top, bottom, darkPeak);
    const auto lightBrush = slot ? VerticalGradient(context, top, bottom, lightSlot)
                                 : VerticalGradient(context, top, bottom, lightPeak);
    if (darkBrush && lightBrush) {
        darkBrush->SetOpacity(s);
        lightBrush->SetOpacity(s);
        const auto strip = [&](float x, ID2D1Brush* brush) {
            context->FillRectangle(D2D1::RectF(x, top, x + line, bottom), brush);
        };
        // À gauche : sombre puis clair. À droite : clair puis sombre pour les
        // cases (sombre à l'extérieur), sombre puis clair pour les épingles.
        strip(left, darkBrush.Get());
        strip(left + line, lightBrush.Get());
        strip(right - 2.0f * line, slot ? lightBrush.Get() : darkBrush.Get());
        strip(right - line, slot ? darkBrush.Get() : lightBrush.Get());
    }
    DrawBottomGlow(context, box, u, s);
}

void DrawTaskButton(ID2D1DeviceContext* context, const ButtonVisual& button,
                    ID2D1Bitmap1* icon, int iconSize, float line, GlowText* text,
                    int dpi) noexcept {
    // Comme sous Windows 7, le cadre occupe toute la hauteur, filet du haut de
    // la barre compris.
    D2D1_RECT_F frame = D2D1::RectF(static_cast<float>(button.bounds.left),
                                    static_cast<float>(button.bounds.top),
                                    static_cast<float>(button.bounds.right),
                                    static_cast<float>(button.bounds.bottom));

    const int edges =
        button.running ? std::clamp(button.windows - 1, 0, kMaxStackEdges) : 0;
    const float stack = static_cast<float>(edges) * kStackStep * line;
    const float fullRight = frame.right;
    frame.right = std::max(frame.left + line * 4.0f, frame.right - stack);

    // Bords de la pile, du plus éloigné au plus proche : seule la tranche qui
    // dépasse à droite reste visible.
    for (int i = edges; i >= 1; --i) {
        D2D1_RECT_F behind = frame;
        behind.right = fullRight - static_cast<float>(edges - i) * kStackStep * line;
        context->PushAxisAlignedClip(
            D2D1::RectF(behind.right - kStackStep * line, behind.top, behind.right,
                        behind.bottom),
            D2D1_ANTIALIAS_MODE_ALIASED);
        DrawFrameGlass(context, behind, line, button.active ? 0.5f : 0.0f, button.pressed);
        DrawFrameEdges(context, behind, line, button.active ? 0.5f : 0.0f);
        context->PopAxisAlignedClip();
    }

    const float u = static_cast<float>(dpi) / 96.0f;
    const bool pin = !button.running;
    if (pin) {
        // Appli épinglée non lancée : ni cadre ni halo coloré ; au survol, deux
        // filets gravés et la lueur du bas, enfoncée un creux.
        DrawEngravedHover(context, frame, line, u, EngravedShape::Button, button.hover,
                          button.pressed);
    } else {
        // Survolé, le verre s'éclaircit vers celui d'un bouton actif.
        const float light = button.active ? 1.0f : 0.55f * std::min(button.hover, 1.0f);
        DrawFrameGlass(context, frame, line, button.pressed ? 0.0f : light, button.pressed);
        if (button.attention > 0.0f) {
            DrawAttention(context, frame, line, button.attention);
        }
        if (button.hover > 0.0f) {
            const Rgba glow = button.icon ? button.icon->glow : kNeutralGlow;
            DrawHalo(context, frame, line, glow, button.cursorX,
                     button.hover * (button.pressed ? 0.45f : 1.0f));
        }
        DrawFrameEdges(context, frame, line,
                       button.active ? 1.0f : std::min(button.hover, 1.0f));
    }

    float textLeft = frame.left + line * 6.0f;
    if (icon) {
        textLeft = DrawIcon(context, button, frame, icon, iconSize, line, u,
                            pin && !button.pressed ? button.hover : 0.0f) +
                   line * 5.0f;
    }
    const float textRight = frame.right - line * 6.0f;
    if (text && !button.label.empty() && textRight - textLeft > line * 12.0f) {
        const float shift = button.pressed ? line : 0.0f;
        text->Draw(context, button.label,
                   D2D1::RectF(textLeft, frame.top + shift, textRight,
                               frame.bottom + shift),
                   dpi);
    }
}

}  // namespace seventaskbar
