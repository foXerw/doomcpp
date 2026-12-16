#pragma once
#include "core/doomtype.h"
#include <algorithm>
#include <cmath>

namespace frame {
// Accumulate thousandths of a tick. Rounding 1000/35 to 28 ms speeds up play.
struct Clock {
    uint32_t previous = 0;
    uint32_t phase = 0;

    void reset(uint32_t now) { previous = now; phase = 0; }
    int advance(uint32_t now) {
        const uint32_t elapsed = now - previous; // unsigned SDL timer rollover
        previous = now;
        phase += std::min(elapsed, 250u) * 35u;
        const int steps = std::min(4u, phase / 1000u);
        phase %= 1000u; // drop excess backlog after long stalls
        return steps;
    }
    float fraction() const { return phase / 1000.f; }
};

struct Viewport { int x, y, w, h; };

inline Viewport fit(int width, int height, int outputW, int outputH) {
    const double scale = std::min(double(outputW) / width, double(outputH) / height);
    const int w = int(width * scale + 0.5), h = int(height * scale + 0.5);
    return {(outputW - w) / 2, (outputH - h) / 2, w, h};
}

struct View {
    float x, y, z;
    angle_t yaw;
};

inline View interpolate(View a, View b, float t) {
    const float dx = b.x - a.x, dy = b.y - a.y, dz = b.z - a.z;
    // Do not sweep through intervening geometry on large position jumps.
    if (dx*dx + dy*dy > 32.f*32.f || std::abs(dz) > 32.f) return b;
    const angle_t delta = b.yaw - a.yaw;
    const int64_t turn = delta <= ANG180 ? int64_t(delta) : int64_t(delta) - (1LL << 32);
    return {a.x + dx*t, a.y + dy*t, a.z + dz*t,
            a.yaw + static_cast<angle_t>(std::llround(turn * double(t)))};
}

// Positive screen X turns clockwise. Convert the accumulated motion once per tick.
inline angle_t consumeTurn(int& pixels) {
    const int dx = pixels;
    pixels = 0;
    return 0u - static_cast<angle_t>(dx) * (ANG90 / 600u);
}
}
