#include "render/panel_text.h"

using Microsoft::WRL::ComPtr;

namespace seventaskbar {
namespace {

bool ClearTypeEnabled() noexcept {
    BOOL smoothing = FALSE;
    UINT type = 0;
    return SystemParametersInfoW(SPI_GETFONTSMOOTHING, 0, &smoothing, 0) && smoothing &&
           SystemParametersInfoW(SPI_GETFONTSMOOTHINGTYPE, 0, &type, 0) &&
           type == FE_FONTSMOOTHINGCLEARTYPE;
}

}  // namespace

bool PanelText::Prepare(int dpi) noexcept {
    if (format_ && dpi_ == dpi) {
        return true;
    }
    if (!factory_ &&
        FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                   reinterpret_cast<IUnknown**>(factory_.GetAddressOf())))) {
        return false;
    }
    format_.Reset();
    if (FAILED(factory_->CreateTextFormat(
            L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
            DWRITE_FONT_STRETCH_NORMAL, 12.0f * static_cast<float>(dpi) / 96.0f, L"",
            &format_))) {
        return false;
    }
    format_->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
    dpi_ = dpi;
    return true;
}

void PanelText::Draw(ID2D1DeviceContext* context, const std::wstring& text,
                     const D2D1_RECT_F& box, int dpi, const D2D1_COLOR_F& color,
                     PanelAlign align, bool underline) noexcept {
    ComPtr<ID2D1SolidColorBrush> brush;
    ComPtr<IDWriteTextLayout> layout;
    const auto length = static_cast<UINT32>(text.size());
    if (length == 0 || !Prepare(dpi) || FAILED(context->CreateSolidColorBrush(color, &brush)) ||
        FAILED(factory_->CreateGdiCompatibleTextLayout(
            text.c_str(), length, format_.Get(), box.right - box.left, box.bottom - box.top,
            1.0f, nullptr, FALSE, &layout))) {
        return;
    }
    layout->SetTextAlignment(align == PanelAlign::Center  ? DWRITE_TEXT_ALIGNMENT_CENTER
                             : align == PanelAlign::Right ? DWRITE_TEXT_ALIGNMENT_TRAILING
                                                          : DWRITE_TEXT_ALIGNMENT_LEADING);
    layout->SetUnderline(underline, {0, length});
    const D2D1_TEXT_ANTIALIAS_MODE previous = context->GetTextAntialiasMode();
    context->SetTextAntialiasMode(!layered_ && ClearTypeEnabled()
                                      ? D2D1_TEXT_ANTIALIAS_MODE_CLEARTYPE
                                      : D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
    context->DrawTextLayout({box.left, box.top}, layout.Get(), brush.Get());
    context->SetTextAntialiasMode(previous);
}

}  // namespace seventaskbar
