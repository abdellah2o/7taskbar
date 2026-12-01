#pragma once

#include <windows.h>

#include <dwmapi.h>

#include <utility>

#include "core/geometry.h"
#include "core/thumbnail_layout.h"

namespace seventaskbar {

// Miniature vivante d'une fenêtre, composée par DWM sur une fenêtre à nous.
class DwmThumbnail {
public:
    DwmThumbnail() = default;
    DwmThumbnail(HWND destination, HWND source) noexcept {
        if (FAILED(DwmRegisterThumbnail(destination, source, &handle_))) {
            handle_ = nullptr;
        }
    }
    ~DwmThumbnail() { Reset(); }
    DwmThumbnail(DwmThumbnail&& other) noexcept
        : handle_(std::exchange(other.handle_, nullptr)) {}
    DwmThumbnail& operator=(DwmThumbnail&& other) noexcept {
        if (this != &other) {
            Reset();
            handle_ = std::exchange(other.handle_, nullptr);
        }
        return *this;
    }

    explicit operator bool() const noexcept { return handle_ != nullptr; }

    Size SourceSize() const noexcept {
        SIZE size{};
        if (!handle_ || FAILED(DwmQueryThumbnailSourceSize(handle_, &size))) {
            return {};
        }
        return {size.cx, size.cy};
    }

    // `source` : partie de la fenêtre source à montrer (coordonnées de la
    // fenêtre source) ; sans elle, toute la fenêtre, étirée sur `destination`.
    void Show(const Rect& destination, float opacity,
              const Rect* source = nullptr) const noexcept {
        if (!handle_) {
            return;
        }
        DWM_THUMBNAIL_PROPERTIES properties{};
        properties.dwFlags = DWM_TNP_RECTDESTINATION | DWM_TNP_VISIBLE | DWM_TNP_OPACITY;
        properties.rcDestination = {destination.left, destination.top, destination.right,
                                    destination.bottom};
        if (source) {
            properties.dwFlags |= DWM_TNP_RECTSOURCE;
            properties.rcSource = {source->left, source->top, source->right, source->bottom};
        }
        properties.fVisible = TRUE;
        properties.opacity = static_cast<BYTE>(opacity * 255.0f);
        DwmUpdateThumbnailProperties(handle_, &properties);
    }

    void Reset() noexcept {
        if (handle_) {
            DwmUnregisterThumbnail(handle_);
            handle_ = nullptr;
        }
    }

private:
    HTHUMBNAIL handle_ = nullptr;
};

}  // namespace seventaskbar
