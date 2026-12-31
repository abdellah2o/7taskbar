#include "render/calendar_paint.h"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "render/metrics.h"
#include "render/panel_canvas.h"

using Microsoft::WRL::ComPtr;

// Mesures dans une machine virtuelle Windows 7, au pixel (docs/volets.md) ; aucune image
// de Windows n'est reprise.
namespace seventaskbar {
namespace {

constexpr D2D1_COLOR_F kBlack = Hex(0x000000);
constexpr D2D1_COLOR_F kBlue = Hex(0x0066CC);
constexpr D2D1_COLOR_F kOutside = Hex(0x6D6D6D);

D2D1_RECT_F Place(const PanelCanvas& g, const Rect& r) noexcept {
    return g.R(static_cast<float>(r.left), static_cast<float>(r.top),
               static_cast<float>(r.right), static_cast<float>(r.bottom));
}

// Fond d'une case choisie ou survolée, bordure, et pointillé du clavier.
void PaintCell(const PanelCanvas& g, const D2D1_RECT_F& box, bool selected, bool today,
               bool hover) noexcept {
    const float radius = 1.6f * g.line;
    const D2D1_RECT_F inside{box.left + g.line, box.top + g.line, box.right - g.line,
                             box.bottom - g.line};
    if (selected || hover) {
        const D2D1_GRADIENT_STOP chosen[] = {{0.0f, Hex(0xEEF6FF)}, {1.0f, Hex(0xCEE4FF)}};
        const D2D1_GRADIENT_STOP light[] = {{0.0f, Hex(0xFEFEFF)}, {1.0f, Hex(0xECF4FF)}};
        if (const auto fill = VerticalGradient(g.context, box.top, box.bottom,
                                               selected ? chosen : light)) {
            g.Rounded(box, radius, fill.Get());
        }
        g.Border(inside, g.line, Hex(0xFFFFFF, 0.38f));
    }
    if (today) {
        g.Border(box, radius, kBlue);
    } else if (selected || hover) {
        g.Border(box, radius, selected ? Hex(0x84ACDD) : Hex(0xB9D7FC));
    }
    if (selected) {
        // Pointillé du clavier : un damier fixe dans la fenêtre, le long du bord
        // intérieur.
        g.brush->SetColor(Hex(0x140B00));
        const auto dot = [&](float x, float y) {
            if (std::lround(x / g.line + y / g.line) % 2 != 0) {
                g.context->FillRectangle({x, y, x + g.line, y + g.line}, g.brush.Get());
            }
        };
        for (float x = inside.left + g.line; x < inside.right - g.line; x += g.line) {
            dot(x, inside.top);
            dot(x, inside.bottom - g.line);
        }
        for (float y = inside.top + g.line; y < inside.bottom - g.line; y += g.line) {
            dot(inside.left, y);
            dot(inside.right - g.line, y);
        }
    }
}

// La grille d'une page, sans le titre.
void PaintGrid(const PanelCanvas& g, const CalendarPage& page, int hover, int dpi,
               PanelText& text) noexcept {
    if (page.view == CalendarView::Month) {
        for (std::size_t i = 0; i < page.weekdays.size() && i < 7; ++i) {
            const float left = static_cast<float>(kCalendarGridDip.left) +
                               23.0f * static_cast<float>(i);
            text.Draw(g.context, page.weekdays[i], g.R(left - 4.0f, 81.0f, left + 27.0f, 97.0f),
                      dpi, kBlack, PanelAlign::Center);
        }
        g.Box(26.0f, 96.0f, 179.0f, 97.0f, Hex(0xF5F5F5));
    }
    for (std::size_t i = 0; i < page.cells.size(); ++i) {
        const CalendarCellVisual& cell = page.cells[i];
        if (cell.text.empty()) {
            continue;
        }
        const int index = static_cast<int>(i);
        const Rect box = CalendarCellDip(page.view, index);
        const D2D1_RECT_F place = Place(g, box);
        const bool today = index == page.today;
        const bool pointed = index == hover;
        PaintCell(g, place, index == page.selected, today, pointed);
        const D2D1_COLOR_F& color = today || pointed ? kBlue : cell.outside ? kOutside : kBlack;
        const auto left = static_cast<float>(box.left);
        const auto top = static_cast<float>(box.top);
        if (page.view == CalendarView::Month) {
            // Nombres alignés à droite, à cinq unités du bord.
            text.Draw(g.context, cell.text, g.R(left, top, left + 18.0f, top + 16.0f), dpi,
                      color, PanelAlign::Right);
        } else if (page.view == CalendarView::Century) {
            text.Draw(g.context, cell.text, g.R(left + 4.0f, top + 2.0f, left + 40.0f, top + 34.0f),
                      dpi, color, PanelAlign::Left);
        } else {
            text.Draw(g.context, cell.text, g.R(left - 6.0f, top + 10.0f, left + 46.0f, top + 26.0f),
                      dpi, color, PanelAlign::Center);
        }
    }
}

// Dessine `paint` à travers une transformation et une opacité.
template <typename Paint>
void Through(const PanelCanvas& g, PanelText& text, const D2D1_MATRIX_3X2_F& matrix,
             float opacity, const Paint& paint) noexcept {
    ComPtr<ID2D1Layer> layer;
    const bool layered = opacity < 1.0f;
    if (opacity <= 0.0f || (layered && FAILED(g.context->CreateLayer(&layer)))) {
        return;
    }
    if (layered) {
        g.context->PushLayer(
            D2D1::LayerParameters(D2D1::InfiniteRect(), nullptr,
                                  D2D1_ANTIALIAS_MODE_PER_PRIMITIVE, D2D1::IdentityMatrix(),
                                  opacity),
            layer.Get());
        text.SetLayered(true);
    }
    D2D1_MATRIX_3X2_F previous;
    g.context->GetTransform(&previous);
    g.context->SetTransform(matrix * previous);
    paint();
    g.context->SetTransform(previous);
    if (layered) {
        text.SetLayered(false);
        g.context->PopLayer();
    }
}

// Échelle et position qui amènent `from` sur `to`.
D2D1_MATRIX_3X2_F Map(const D2D1_RECT_F& from, const D2D1_RECT_F& to) noexcept {
    const float sx = (to.right - to.left) / (from.right - from.left);
    const float sy = (to.bottom - to.top) / (from.bottom - from.top);
    return {sx, 0.0f, 0.0f, sy, to.left - from.left * sx, to.top - from.top * sy};
}

D2D1_RECT_F Between(const D2D1_RECT_F& a, const D2D1_RECT_F& b, float t) noexcept {
    const auto mix = [t](float x, float y) { return x + (y - x) * t; };
    return {mix(a.left, b.left), mix(a.top, b.top), mix(a.right, b.right),
            mix(a.bottom, b.bottom)};
}

void PaintGrids(const PanelCanvas& g, const CalendarVisual& visual, PanelText& text) noexcept {
    const int dpi = visual.style.dpi;
    const int hover = visual.hover.part == CalendarPart::Cell ? visual.hover.cell : -1;
    if (visual.motion == CalendarMotion::None || visual.progress >= 1.0f) {
        PaintGrid(g, visual.page, hover, dpi, text);
        return;
    }
    const float t = std::clamp(visual.progress, 0.0f, 1.0f);
    const D2D1_RECT_F grid = Place(g, kCalendarGridDip);
    g.context->PushAxisAlignedClip(grid, D2D1_ANTIALIAS_MODE_ALIASED);
    const auto current = [&] { PaintGrid(g, visual.page, -1, dpi, text); };
    const auto before = [&] { PaintGrid(g, visual.previous, -1, dpi, text); };
    if (visual.motion == CalendarMotion::Next || visual.motion == CalendarMotion::Previous) {
        const float width = grid.right - grid.left;
        const float sign = visual.motion == CalendarMotion::Next ? -1.0f : 1.0f;
        const float shift = std::round(width * t);
        Through(g, text, D2D1::Matrix3x2F::Translation(sign * shift, 0.0f), 1.0f, before);
        Through(g, text, D2D1::Matrix3x2F::Translation(-sign * (width - shift), 0.0f), 1.0f, current);
    } else {
        const bool out = visual.motion == CalendarMotion::ZoomOut;
        // La petite page occupe sa case de la grande.
        const CalendarPage& large = out ? visual.page : visual.previous;
        const D2D1_RECT_F cell = Place(g, CalendarCellDip(large.view, visual.zoomCell));
        const float k = out ? t : 1.0f - t;  // 0 : petite page en entier, 1 : grande
        const D2D1_RECT_F shrunk = Between(grid, cell, k);
        const D2D1_MATRIX_3X2_F shrunkMap = Map(grid, shrunk);
        const D2D1_MATRIX_3X2_F grownMap = Map(cell, shrunk);
        if (out) {
            Through(g, text, grownMap, k, current);
            Through(g, text, shrunkMap, 1.0f - k, before);
        } else {
            Through(g, text, grownMap, k, before);
            Through(g, text, shrunkMap, 1.0f - k, current);
        }
    }
    g.context->PopAxisAlignedClip();
}

void PaintArrow(const PanelCanvas& g, bool forward, bool enabled, bool hover) noexcept {
    // Triangle en escalier, une colonne de plus par ligne jusqu'au milieu.
    const D2D1_GRADIENT_STOP dark[] = {{0.0f, Hex(0x3C3C3C)}, {0.45f, Hex(0x343434)},
                                       {0.6f, Hex(0x282828)}, {1.0f, Hex(0x060606)}};
    const float top = 62.0f;
    const auto fill = VerticalGradient(g.context, g.Y(top), g.Y(top + 7.0f), dark);
    ID2D1Brush* brush = fill.Get();
    if (hover && enabled) {
        g.brush->SetColor(kBlue);
        brush = g.brush.Get();
    }
    if (!brush) {
        return;
    }
    brush->SetOpacity(enabled ? 1.0f : 0.4f);
    for (int row = 0; row < 7; ++row) {
        const auto width = static_cast<float>(4 - std::abs(row - 3));
        const float y = top + static_cast<float>(row);
        g.context->FillRectangle(forward ? g.R(174.0f, y, 174.0f + width, y + 1.0f)
                                         : g.R(31.0f - width, y, 31.0f, y + 1.0f),
                                 brush);
    }
    brush->SetOpacity(1.0f);
}

// --- Horloge ---

constexpr float kClockX = 256.5f;
constexpr float kClockY = 114.5f;

void PaintClock(const PanelCanvas& g, const ClockTime& time) noexcept {
    const auto p = [&](float x, float y) { return g.At(kClockX + x, kClockY + y); };
    // Point à `radius` du centre, `turn` tours depuis le haut.
    const auto polar = [&](float radius, float turn) {
        const float a = turn * 2.0f * std::numbers::pi_v<float>;
        return p(radius * std::sin(a), -radius * std::cos(a));
    };
    const auto disc = [&](D2D1_POINT_2F center, float radius, ID2D1Brush* brush) {
        if (brush) {
            g.context->FillEllipse(D2D1::Ellipse(center, radius * g.u, radius * g.u), brush);
        }
    };
    const auto ring = [&](float radius, float width, ID2D1Brush* brush) {
        if (brush) {
            g.context->DrawEllipse(D2D1::Ellipse(p(0.0f, 0.0f), radius * g.u, radius * g.u),
                                   brush, width * g.u);
        }
    };
    // Ombre portée en bas à droite.
    constexpr float kDrop = 66.0f;
    const D2D1_GRADIENT_STOP drop[] = {
        {0.0f, Hex(0, 0.20f)},           {61.0f / kDrop, Hex(0, 0.20f)},
        {61.7f / kDrop, Hex(0, 0.15f)},  {62.7f / kDrop, Hex(0, 0.066f)},
        {63.7f / kDrop, Hex(0, 0.029f)}, {64.7f / kDrop, Hex(0, 0.011f)},
        {1.0f, Hex(0, 0.0f)},
    };
    if (const auto brush =
            RadialGradient(g.context, p(0.7f, 1.2f), kDrop * g.u, kDrop * g.u, drop)) {
        disc(p(0.7f, 1.2f), kDrop, brush.Get());
    }
    // Monture : claire à gauche, plus sombre à droite, cernée de gris.
    const D2D1_GRADIENT_STOP metal[] = {{0.0f, Hex(0xE4E6E9)}, {0.35f, Hex(0xE0E2E5)},
                                        {0.7f, Hex(0xBCBFC2)}, {1.0f, Hex(0xACAFB2)}};
    disc(p(0.0f, 0.0f), 62.3f, g.Linear(p(-60.0f, 12.0f), p(60.0f, -12.0f), metal).Get());
    const D2D1_GRADIENT_STOP rightEdge[] = {{0.0f, Hex(0x85888E, 0.0f)},
                                            {0.5f, Hex(0x85888E, 0.10f)},
                                            {1.0f, Hex(0x85888E, 0.75f)}};
    ring(61.1f, 1.0f, g.Linear(p(-60.0f, 0.0f), p(60.0f, 0.0f), rightEdge).Get());
    g.brush->SetColor(Hex(0x919198));
    ring(61.8f, 1.0f, g.brush.Get());
    const D2D1_GRADIENT_STOP inner[] = {{0.0f, Hex(0x8790A1)}, {1.0f, Hex(0x75849A)}};
    ring(58.2f, 1.4f, g.Linear(p(-40.0f, -40.0f), p(40.0f, 40.0f), inner).Get());

    // Cadran. Partie haute, claire, plus vive vers le milieu.
    const D2D1_ELLIPSE face = D2D1::Ellipse(p(0.0f, 0.0f), 57.4f * g.u, 57.4f * g.u);
    const D2D1_GRADIENT_STOP upper[] = {{0.0f, Hex(0xE1E8EB)}, {0.2f, Hex(0xE9EEEF)},
                                        {0.42f, Hex(0xECF0F1)}, {0.62f, Hex(0xE9EEF0)},
                                        {0.82f, Hex(0xE3E9EC)}, {1.0f, Hex(0xD8DFE3)}};
    const D2D1_POINT_2F axis0 = p(37.0f, -44.0f);  // du haut à droite au bas à gauche
    const D2D1_POINT_2F axis1 = p(-44.0f, 37.0f);
    if (const auto brush = g.Linear(axis0, axis1, upper)) {
        g.context->FillEllipse(face, brush.Get());
    }
    // Partie basse, sous un grand arc : sombre le long de l'arc, blanche en bas à droite.
    const D2D1_GRADIENT_STOP lower[] = {
        {0.0f, Hex(0xFEFFFF)},           {40.0f / 116.0f, Hex(0xFDFEFE)},
        {52.0f / 116.0f, Hex(0xFAFCFC)}, {60.0f / 116.0f, Hex(0xF4F8F9)},
        {68.0f / 116.0f, Hex(0xEAF0F2)}, {76.0f / 116.0f, Hex(0xDFE7EA)},
        {84.0f / 116.0f, Hex(0xD5DFE2)}, {92.0f / 116.0f, Hex(0xD0DADD)},
        {100.0f / 116.0f, Hex(0xCDD7DA)}, {1.0f, Hex(0xD6DEE0)},
    };
    ComPtr<ID2D1EllipseGeometry> dial;
    ComPtr<ID2D1Layer> layer;
    const auto light =
        RadialGradient(g.context, p(60.0f, 70.0f), 116.0f * g.u, 116.0f * g.u, lower);
    if (light && SUCCEEDED(g.factory->CreateEllipseGeometry(face, &dial)) &&
        SUCCEEDED(g.context->CreateLayer(&layer))) {
        const float reach = 58.0f * g.u;
        const D2D1_POINT_2F c = p(0.0f, 0.0f);
        g.context->PushLayer(
            D2D1::LayerParameters({c.x - reach, c.y - reach, c.x + reach, c.y + reach},
                                  dial.Get()),
            layer.Get());
        disc(p(30.3f, 85.2f), 102.2f, light.Get());
        // Ombre de la monture sur le cadran, en haut à gauche.
        const D2D1_GRADIENT_STOP rim[] = {{0.0f, Hex(0x7F9AAD, 0.0f)}, {0.885f, Hex(0x7F9AAD, 0.0f)},
                                          {0.94f, Hex(0x7F9AAD, 0.22f)}, {1.0f, Hex(0x7F9AAD, 0.40f)}};
        if (const auto shade =
                RadialGradient(g.context, p(1.6f, 2.0f), 59.5f * g.u, 59.5f * g.u, rim)) {
            g.context->FillEllipse(face, shade.Get());
        }
        g.context->PopLayer();
    }

    // Repères, plus foncés vers le bas.
    for (int minute = 0; minute < 60; ++minute) {
        const float turn = static_cast<float>(minute) / 60.0f;
        const float down = 0.5f - 0.5f * std::cos(turn * 2.0f * std::numbers::pi_v<float>);
        if (minute % 5 == 0) {
            const D2D1_COLOR_F from = Hex(0x718B94);
            const D2D1_COLOR_F to = Hex(0x43676F);
            g.brush->SetColor({from.r + (to.r - from.r) * down, from.g + (to.g - from.g) * down,
                               from.b + (to.b - from.b) * down, 1.0f});
            // Les repères droits, sur des pixels entiers.
            const D2D1_POINT_2F a = polar(44.5f, turn);
            const D2D1_POINT_2F b = polar(52.5f, turn);
            if (minute % 15 == 0) {
                const float half = std::max(1.0f, std::round(g.u));
                const float cx = std::round(p(0.5f, 0.5f).x);
                const float cy = std::round(p(0.5f, 0.5f).y);
                g.context->FillRectangle(
                    minute % 30 == 0
                        ? D2D1_RECT_F{cx - half, std::round(std::min(a.y, b.y)), cx + half,
                                      std::round(std::max(a.y, b.y))}
                        : D2D1_RECT_F{std::round(std::min(a.x, b.x)), cy - half,
                                      std::round(std::max(a.x, b.x)), cy + half},
                    g.brush.Get());
            } else {
                g.context->DrawLine(a, b, g.brush.Get(), 1.9f * g.u);
            }
        } else {
            const D2D1_POINT_2F at = polar(51.0f, turn);
            g.brush->SetColor(Hex(0xFFFFFF, 0.75f));
            disc({at.x - 0.6f * g.u, at.y - 0.6f * g.u}, 1.5f, g.brush.Get());
            g.brush->SetColor(Hex(0x6F8B93, 0.75f));
            disc(at, 0.85f, g.brush.Get());
        }
    }

    // Comme sous Windows 7, les aiguilles avancent par à-coups : celle des heures, d'un
    // repère de minute toutes les douze minutes.
    const auto seconds = static_cast<float>(time.second);
    const auto minutes = static_cast<float>(time.minute);
    const auto hours =
        static_cast<float>(time.hour % 12 * 5 + time.minute / 12) / 5.0f;
    const auto hand = [&](float turn, float length, float width, std::uint32_t root,
                          std::uint32_t tip, float tail) {
        const D2D1_POINT_2F from = polar(-tail, turn);
        const D2D1_POINT_2F to = polar(length, turn);
        const D2D1_GRADIENT_STOP stops[] = {{0.0f, Hex(root)}, {1.0f, Hex(tip)}};
        if (const auto brush = g.Linear(p(0.0f, 0.0f), to, stops)) {
            g.context->DrawLine(from, to, brush.Get(), width * g.u);
        }
    };
    hand(hours / 12.0f, 34.0f, 1.9f, 0x23464F, 0x5F747B, 0.0f);
    hand(minutes / 60.0f, 47.0f, 1.8f, 0x3E5B64, 0x5D737A, 0.0f);
    hand(seconds / 60.0f, 46.5f, 0.9f, 0x4F6B74, 0x5F7980, 19.0f);
    const D2D1_GRADIENT_STOP hub[] = {{0.0f, Hex(0x2F6675)}, {0.6f, Hex(0x1E5362)},
                                      {1.0f, Hex(0x173F4B)}};
    if (const auto brush =
            RadialGradient(g.context, p(-0.5f, -0.5f), 3.2f * g.u, 3.2f * g.u, hub)) {
        disc(p(0.0f, 0.0f), 2.8f, brush.Get());
    }
}

}  // namespace

void PaintCalendarPanel(ID2D1DeviceContext* context, const CalendarVisual& visual,
                        PanelText& text) noexcept {
    PaintAeroPanel(context, visual.style, kCalendarPanelDip);
    const int dpi = visual.style.dpi;
    const PanelCanvas g(context, dpi, LineWidth(dpi));
    if (!g.ready()) {
        return;
    }
    const auto pointed = [&](CalendarPart part) { return visual.hover.part == part; };
    text.Draw(context, visual.date, g.R(20.0f, 22.0f, 325.0f, 38.0f), dpi, kBlue,
              PanelAlign::Center, pointed(CalendarPart::Date));

    // Titre : l'ancien s'efface pendant que le nouveau apparaît.
    const auto title = [&](const std::wstring& label, float opacity, bool hover) {
        D2D1_COLOR_F color = hover ? kBlue : kBlack;
        color.a = opacity;
        text.Draw(context, label, g.R(32.0f, 59.0f, 172.0f, 75.0f), dpi, color,
                  PanelAlign::Center);
    };
    const bool moving = visual.motion != CalendarMotion::None && visual.progress < 1.0f;
    if (moving) {
        title(visual.previous.title, 1.0f - visual.progress, false);
    }
    title(visual.page.title, moving ? visual.progress : 1.0f, pointed(CalendarPart::Title));
    PaintArrow(g, false, visual.canGoBack, pointed(CalendarPart::Back));
    PaintArrow(g, true, visual.canGoForward, pointed(CalendarPart::Forward));
    PaintGrids(g, visual, text);
    PaintClock(g, visual.clock);
    text.Draw(context, visual.time, g.R(200.0f, 185.0f, 313.0f, 201.0f), dpi, kBlack,
              PanelAlign::Center);
    text.Draw(context, visual.settings, g.R(10.0f, 226.0f, 335.0f, 242.0f), dpi, kBlue,
              PanelAlign::Center, pointed(CalendarPart::Settings));
}

}  // namespace seventaskbar
