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

// Largeur d'un bord de pile, en filets, et nombre de bords au maximum.
constexpr float kStackStep = 3.0f;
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

// Appli épinglée non lancée, survolée : comme sous Windows 7, ni cadre ni halo,
// seulement un filet gravé (trait sombre puis trait clair à sa droite) sur
// chaque bord du bouton, estompé à ses extrémités.
void DrawPinnedHoverEdges(ID2D1DeviceContext* context, const D2D1_RECT_F& frame, float line,
                          float strength) noexcept {
    const float height = frame.bottom - frame.top;
    const float top = std::floor(frame.top + height * 0.20f);
    const float bottom = std::ceil(frame.bottom - height * 0.15f);
    const D2D1_GRADIENT_STOP dark[] = {
        {0.0f, Black(0.0f)},
        {0.18f, Black(0.42f)},
        {0.82f, Black(0.42f)},
        {1.0f, Black(0.0f)},
    };
    const D2D1_GRADIENT_STOP light[] = {
        {0.0f, White(0.0f)},
        {0.18f, White(0.34f)},
        {0.82f, White(0.34f)},
        {1.0f, White(0.0f)},
    };
    const auto darkBrush = VerticalGradient(context, top, bottom, dark);
    const auto lightBrush = VerticalGradient(context, top, bottom, light);
    if (!darkBrush || !lightBrush) {
        return;
    }
    darkBrush->SetOpacity(strength);
    lightBrush->SetOpacity(strength);
    for (const float x : {std::floor(frame.left) + line, std::floor(frame.right) - 2.0f * line}) {
        context->FillRectangle(D2D1::RectF(x, top, x + line, bottom), darkBrush.Get());
        context->FillRectangle(D2D1::RectF(x + line, top, x + 2.0f * line, bottom),
                               lightBrush.Get());
    }
}

// Contour sombre puis liseré clair, plus vif en haut.
void DrawFrameEdges(ID2D1DeviceContext* context, const D2D1_RECT_F& frame, float line,
                    float strength) noexcept {
    ComPtr<ID2D1SolidColorBrush> dark;
    if (SUCCEEDED(context->CreateSolidColorBrush(Black(0.55f), &dark))) {
        context->DrawRoundedRectangle(Rounded(Inset(frame, line * 0.5f), line * 2.5f),
                                      dark.Get(), line);
    }
    const D2D1_GRADIENT_STOP rim[] = {
        {0.0f, White(0.85f * strength)},
        {0.45f, White(0.40f * strength)},
        {1.0f, White(0.30f * strength)},
    };
    if (const auto brush = VerticalGradient(context, frame.top, frame.bottom, rim)) {
        context->DrawRoundedRectangle(Rounded(Inset(frame, line * 1.5f), line * 1.5f),
                                      brush.Get(), line);
    }
}

// Remplissage vitreux d'un bouton ouvert.
void DrawFrameGlass(ID2D1DeviceContext* context, const D2D1_RECT_F& frame, float line,
                    bool active, bool pressed) noexcept {
    const D2D1_ROUNDED_RECT shape = Rounded(Inset(frame, line), line * 2.0f);
    const float level = pressed ? 0.30f : active ? 1.0f : 0.45f;

    const D2D1_GRADIENT_STOP body[] = {
        {0.0f, White(0.36f * level)},
        {0.48f, White(0.17f * level)},
        {0.52f, White(0.07f * level)},
        {1.0f, White(0.15f * level)},
    };
    if (const auto brush = VerticalGradient(context, frame.top, frame.bottom, body)) {
        context->FillRoundedRectangle(shape, brush.Get());
    }
    // Reflet venant du coin supérieur gauche.
    const D2D1_GRADIENT_STOP glare[] = {
        {0.0f, White(0.42f * level)},
        {1.0f, White(0.0f)},
    };
    const float width = frame.right - frame.left;
    const float height = frame.bottom - frame.top;
    if (const auto brush = RadialGradient(context, D2D1::Point2F(frame.left, frame.top),
                                          width * 0.95f, height * 0.75f, glare)) {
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

// Halo teinté par l'icône, dont le foyer suit le curseur.
void DrawHalo(ID2D1DeviceContext* context, const D2D1_RECT_F& frame, float line,
              const Rgba& color, float cursorX, float strength) noexcept {
    const D2D1_ROUNDED_RECT shape = Rounded(Inset(frame, line), line * 2.0f);
    const float width = frame.right - frame.left;
    const float height = frame.bottom - frame.top;
    const float x = std::clamp(cursorX, frame.left, frame.right);

    // Voile coloré sur tout le bouton.
    const D2D1_GRADIENT_STOP wash[] = {
        {0.0f, Tinted(color, 0.10f)},
        {1.0f, Tinted(color, 0.30f)},
    };
    if (const auto brush = VerticalGradient(context, frame.top, frame.bottom, wash)) {
        brush->SetOpacity(strength);
        context->FillRoundedRectangle(shape, brush.Get());
    }
    // Lumière colorée, centrée près du bas.
    const D2D1_GRADIENT_STOP glow[] = {
        {0.0f, Tinted(color, 0.95f)},
        {0.45f, Tinted(color, 0.55f)},
        {1.0f, Tinted(color, 0.0f)},
    };
    const D2D1_POINT_2F focus = D2D1::Point2F(x, frame.bottom - height * 0.12f);
    if (const auto brush =
            RadialGradient(context, focus, width * 0.85f, height * 0.95f, glow)) {
        brush->SetOpacity(strength);
        context->FillRoundedRectangle(shape, brush.Get());
    }
    // Cœur presque blanc.
    const D2D1_GRADIENT_STOP core[] = {
        {0.0f, White(0.65f)},
        {1.0f, White(0.0f)},
    };
    if (const auto brush =
            RadialGradient(context, focus, width * 0.38f, height * 0.40f, core)) {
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
    context->DrawImage(shadow.Get());
}

void DrawBottomGlow(ID2D1DeviceContext* context, const D2D1_RECT_F& box, float u,
                    float strength, bool pressed) noexcept {
    if (strength <= 0.0f) {
        return;
    }
    const float s = std::min(strength, 1.0f);
    const D2D1_GRADIENT_STOP glow[] = {
        {0.0f, White((pressed ? 0.85f : 0.60f) * s)},
        {0.45f, White((pressed ? 0.35f : 0.22f) * s)},
        {1.0f, White(0.0f)},
    };
    const D2D1_POINT_2F center =
        D2D1::Point2F((box.left + box.right) * 0.5f, box.bottom - 3.0f * u);
    const float radiusX = std::min((box.right - box.left) * 0.42f, 12.0f * u);
    const float radiusY = 5.0f * u;
    if (const auto brush = RadialGradient(context, center, radiusX, radiusY, glow)) {
        context->FillEllipse(D2D1::Ellipse(center, radiusX, radiusY), brush.Get());
    }
}

void DrawTaskButton(ID2D1DeviceContext* context, const ButtonVisual& button,
                    ID2D1Bitmap1* icon, int iconSize, float line, GlowText* text,
                    int dpi) noexcept {
    D2D1_RECT_F frame = D2D1::RectF(static_cast<float>(button.bounds.left),
                                    static_cast<float>(button.bounds.top) + line,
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
        DrawFrameGlass(context, behind, line, false, button.pressed);
        DrawFrameEdges(context, behind, line, button.active ? 0.85f : 0.65f);
        context->PopAxisAlignedClip();
    }

    const float u = static_cast<float>(dpi) / 96.0f;
    const bool idlePin = !button.running && !button.pressed;
    if (idlePin) {
        // Appli épinglée non lancée : deux filets et une lueur blanche en bas au
        // survol, sans cadre ni halo coloré.
        if (button.hover > 0.0f) {
            DrawPinnedHoverEdges(context, frame, line, button.hover);
            DrawBottomGlow(context, frame, u, button.hover);
        }
    } else {
        DrawFrameGlass(context, frame, line, button.active, button.pressed);
        if (button.attention > 0.0f) {
            DrawAttention(context, frame, line, button.attention);
        }
        if (button.hover > 0.0f) {
            const Rgba glow = button.icon ? button.icon->glow : kNeutralGlow;
            DrawHalo(context, frame, line, glow, button.cursorX,
                     button.hover * (button.pressed ? 0.45f : 1.0f));
        }
        DrawFrameEdges(context, frame, line,
                       button.active || button.hover > 0.5f ? 1.0f : 0.75f);
    }

    float textLeft = frame.left + line * 6.0f;
    if (icon) {
        textLeft = DrawIcon(context, button, frame, icon, iconSize, line, u,
                            idlePin ? button.hover : 0.0f) +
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
