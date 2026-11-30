#include "render/gradients.h"

#include <cstring>
#include <vector>

using Microsoft::WRL::ComPtr;

namespace seventaskbar {
namespace {

constexpr std::size_t kMaxEntries = 160;

struct Entry {
    std::vector<D2D1_GRADIENT_STOP> stops;
    ComPtr<ID2D1GradientStopCollection> collection;
};

struct Cache {
    // Retenu pour qu'une nouvelle adresse ne puisse pas passer pour l'ancienne.
    ComPtr<ID2D1Device> device;
    std::vector<Entry> entries;
};

Cache& TheCache() {
    static Cache cache;
    return cache;
}

}  // namespace

void ClearGradientCache() noexcept {
    TheCache().entries.clear();
    TheCache().device.Reset();
}

ComPtr<ID2D1GradientStopCollection> CachedStops(ID2D1DeviceContext* context,
                                                const D2D1_GRADIENT_STOP* stops,
                                                UINT32 count) noexcept {
    ComPtr<ID2D1GradientStopCollection> collection;
    try {
        Cache& cache = TheCache();
        ComPtr<ID2D1Device> device;
        context->GetDevice(&device);
        if (device != cache.device) {
            cache.entries.clear();
            cache.device = device;
        }
        const std::size_t bytes = count * sizeof(D2D1_GRADIENT_STOP);
        for (const Entry& entry : cache.entries) {
            if (entry.stops.size() == count &&
                std::memcmp(entry.stops.data(), stops, bytes) == 0) {
                return entry.collection;
            }
        }
        if (SUCCEEDED(context->CreateGradientStopCollection(stops, count, &collection))) {
            if (cache.entries.size() >= kMaxEntries) {
                cache.entries.clear();
            }
            cache.entries.push_back({{stops, stops + count}, collection});
        }
    } catch (...) {
    }
    return collection;
}

}  // namespace seventaskbar
