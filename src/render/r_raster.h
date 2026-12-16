#pragma once
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace raster {
inline void writeOpaque(uint32_t* pixels, std::vector<float>* depths,
                        std::size_t i, float distance, uint32_t color) {
    if (depths) {
        if (distance >= (*depths)[i]) return;
        (*depths)[i] = distance;
    }
    pixels[i] = color;
}

inline void writeSky(uint32_t* pixels, const std::vector<float>* depths,
                     std::size_t i, uint32_t color) {
    if (!depths || std::isinf((*depths)[i])) pixels[i] = color;
}

// Integer pixel centres. Both neighbours compute the same exclusive boundary.
inline int columnBoundary(float projected) {
    return static_cast<int>(std::ceil(projected));
}

enum class VerticalMode { Repeat, Single };
inline int textureRow(float v, int height, VerticalMode mode) {
    if (height <= 0) return -1;
    int row = static_cast<int>(std::floor(v));
    if (mode == VerticalMode::Single)
        return row < 0 || row >= height ? -1 : row;
    row %= height;
    return row < 0 ? row + height : row;
}

struct Opening {
    int top, bottom;
    bool visible() const { return top > bottom; }
    int anchor(bool fromBottom, int height) const {
        return fromBottom ? bottom + height : top;
    }
};
} // namespace raster
