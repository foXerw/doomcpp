#include "r_raster.h"
#include "r_plane.h"
#include "r_data.h"   // Flat, Patch
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <tuple>
#include <vector>

float R_DistanceShade(float depth) {
    float s = 1.15f - depth * 0.0006f;
    if (s < 0.12f) s = 0.12f;     // kDistFloor
    return s;
}

// Reuse only the column storage. Both callers initialize all plane metadata.
static Visplane acquirePlane(std::vector<Visplane>* spare, size_t width) {
    Visplane plane;
    if (spare && !spare->empty()) {
        plane.top.swap(spare->back().top);
        plane.bottom.swap(spare->back().bottom);
        spare->pop_back();
    }
    plane.top.assign(width, kOpenTop);
    plane.bottom.assign(width, kOpenBot);
    return plane;
}

int R_FindPlane(std::vector<Visplane>& vps, float height, const Flat* flat,
                int light, bool sky, int w, std::vector<Visplane>* spare) {
    if (sky) { height = 0; light = 0; }   // all sky merges into one plane
    for (size_t i = 0; i < vps.size(); ++i) {
        const Visplane& p = vps[i];
        // Sky planes share DOOM's skyflatnum semantics: merge on height+light+sky
        // alone (flat pointer is irrelevant for sky — all sky is one plane).
        if (p.height == height && p.lightlevel == light && p.sky == sky
            && (sky || p.flat == flat))
            return static_cast<int>(i);
    }
    Visplane p = acquirePlane(spare, w);
    p.height = height; p.flat = flat; p.lightlevel = light; p.sky = sky;
    p.minx = w; p.maxx = -1;            // empty (minx > maxx)
    vps.push_back(std::move(p));
    return static_cast<int>(vps.size() - 1);
}

int R_CheckPlane(std::vector<Visplane>& vps, int idx, int start, int stop,
                 std::vector<Visplane>* spare) {
    Visplane& pl = vps[idx];
    int intrl, intrh, unionl, unionh;
    if (start < pl.minx) { intrl = pl.minx; unionl = start; }
    else                 { unionl = pl.minx; intrl = start; }
    if (stop > pl.maxx)  { intrh = pl.maxx; unionh = stop; }
    else                 { unionh = pl.maxx; intrh = stop; }
    int x = intrl;
    for (; x <= intrh; ++x)
        if (pl.top[x] != kOpenTop) break;   // claimed -> collision
    if (x > intrh) {
        pl.minx = unionl; pl.maxx = unionh; // no collision: extend
        return idx;
    }
    // collision: create a new plane (copy identity), claim [start,stop]
    Visplane np = acquirePlane(spare, pl.top.size());
    np.height = pl.height; np.flat = pl.flat; np.lightlevel = pl.lightlevel; np.sky = pl.sky;
    np.minx = start; np.maxx = stop;
    vps.push_back(std::move(np));
    return static_cast<int>(vps.size() - 1);
}

void R_SetupPlaneTables(PlaneCtx& c) {
    c.yslope.assign(c.h, 0.0f);
    c.distscale.assign(c.w, 0.0f);
    for (int y = 0; y < c.h; ++y) {
        float dy = static_cast<float>(y) - c.h / 2.0f;
        // Horizon row (dy==0): FINITE and far, not INFINITY. Vanilla returns MAXINT here;
        // a large finite value shade-clamps to the same dark/far texels WITHOUT forcing
        // R_DrawSpan to skip the row (which left a permanent 1px black seam). P3d fix.
        c.yslope[y] = (std::fabs(dy) < 1e-6f) ? (c.focal * 64.0f) : (c.focal / std::fabs(dy));
    }
    for (int x = 0; x < c.w; ++x)
        c.distscale[x] = (x - c.w / 2.0f) / c.focal;
}
std::vector<std::tuple<int,int,int>> R_PlaneSpans(const Visplane& pl) {
    std::vector<std::tuple<int,int,int>> out;
    if (pl.minx > pl.maxx) return out;
    int ymax = -1;
    for (int x = pl.minx; x <= pl.maxx; ++x)
        if (pl.top[x] <= pl.bottom[x]) ymax = std::max(ymax, pl.bottom[x]);
    for (int y = 0; y <= ymax; ++y) {
        int x = pl.minx;
        while (x <= pl.maxx) {
            bool covered = (pl.top[x] <= y) && (y <= pl.bottom[x]); // unclaimed col: kOpenTop<=y false
            if (covered) {
                int x1 = x;
                while (x + 1 <= pl.maxx && pl.top[x+1] <= y && y <= pl.bottom[x+1]) ++x;
                out.emplace_back(y, x1, x);
                ++x;
            } else {
                ++x;
            }
        }
    }
    return out;
}
void R_DrawSpan(PlaneCtx& c, int y, int x1, int x2, const Flat* flat,
                float planeheight, int light, bool sky) {
    if (y < 0 || y >= c.h) return;
    if (sky) {
        // Vanilla pans the sky texture horizontally: the column a pixel looks through is
        // the camera yaw plus the pixel's own off-axis angle, wrapped into the 256-wide
        // sky, and the row is taken straight from the screen. Without the patch (an IWAD
        // without SKY1) keep the old flat colour.
        if (!c.sky || c.sky->width <= 0 || c.sky->rgba.empty()) {
            for (int x = x1; x <= x2; ++x)
                if (x >= 0 && x < c.w) raster::writeSky(c.fb, c.depth, (size_t)y * c.w + x, kSkyColor);
            return;
        }
        constexpr float kTwoPi = 6.2831853071795864769f;
        const int sw = c.sky->width, sh = c.sky->height;
        for (int x = x1; x <= x2; ++x) {
            if (x < 0 || x >= c.w) continue;
            const float sx = (static_cast<float>(x) - c.w / 2.0f) / c.focal;
            float a = c.viewAng + std::atan(sx);
            a = std::fmod(a, kTwoPi);
            if (a < 0.0f) a += kTwoPi;
            int tx = (static_cast<int>(a / kTwoPi * sw) + c.skyScroll) % sw;
            // Rows map to the sky by how far above the horizon they are, so the whole
            // texture is used instead of repeating its last row down to the floor line.
            const int above = std::max(c.h / 2 - y, 0);
            int ty = static_cast<int>(static_cast<float>(above) * sh /
                                      std::max(c.h / 2, 1));
            if (ty >= sh) ty = sh - 1;
            raster::writeSky(c.fb, c.depth, (size_t)y * c.w + x,
                             c.sky->rgba[(size_t)ty * sw + tx] | 0xFFu);
        }
        return;
    }
    if (!flat || flat->rgba.empty() || flat->width <= 0) return;
    float dist = planeheight * c.yslope[y];
    if (!std::isfinite(dist) || dist <= 0.0f) return;
    float shade = R_DistanceShade(dist) * (light / 255.0f);
    if (shade > 1.0f) shade = 1.0f;
    // A column must sample the same texel regardless of where a visible span starts.
    const double forwardX = c.px + double(dist) * c.sin;
    const double forwardY = c.py + double(dist) * c.cos;
    for (int x = x1; x <= x2; ++x) {
        if (x >= 0 && x < c.w) {
            const double right = double(c.distscale[x]) * dist;
            const double wx = forwardX + right * c.cos;
            const double wy = forwardY - right * c.sin;
            int tx = static_cast<int>(std::floor(wx)) & 63;
            int ty = static_cast<int>(std::floor(wy)) & 63;
            uint32_t t = flat->rgba[(size_t)ty * flat->width + tx];
            uint8_t rr = static_cast<uint8_t>((t >> 24 & 0xFF) * shade);
            uint8_t gg = static_cast<uint8_t>((t >> 16 & 0xFF) * shade);
            uint8_t bb = static_cast<uint8_t>((t >> 8  & 0xFF) * shade);
            const uint32_t color =
                (static_cast<uint32_t>(rr) << 24) | (static_cast<uint32_t>(gg) << 16) |
                (static_cast<uint32_t>(bb) << 8) | 0xFFu;
            const size_t i = size_t(y) * c.w + x;
            raster::writeOpaque(c.fb, c.depth, i, dist, color);
            // Allow feet to touch a floor without changing wall vs. plane visibility.
            if (c.spriteDepth)
                (*c.spriteDepth)[i] = std::min((*c.spriteDepth)[i], dist + 0.5f);
        }
    }
}
void R_DrawPlanes(PlaneCtx& c, std::vector<Visplane>& vps) {
    // Track one open run per row. Only rows entering or leaving the column
    // interval need work. A final empty column flushes the right edge.
    std::vector<int> start(c.h);
    for (const Visplane& pl : vps) {
        if (pl.minx > pl.maxx) continue;
        const float height = std::fabs(pl.height - c.eyeZ);
        int oldTop = 0, oldEnd = 0;
        for (int x = pl.minx; x <= pl.maxx + 1; ++x) {
            int top = 0, end = 0;
            if (x <= pl.maxx && pl.top[x] <= pl.bottom[x]) {
                top = std::clamp(pl.top[x], 0, c.h);
                end = std::clamp(pl.bottom[x], -1, c.h - 1) + 1;
            }
            if (top == oldTop && end == oldEnd) continue;
            auto close = [&](int first, int last) {
                for (int y = first; y < last; ++y)
                    R_DrawSpan(c, y, start[y], x - 1, pl.flat, height, pl.lightlevel, pl.sky);
            };
            close(oldTop, std::min(oldEnd, top));
            close(std::max(oldTop, end), oldEnd);
            for (int y = top; y < std::min(end, oldTop); ++y) start[y] = x;
            for (int y = std::max(top, oldEnd); y < end; ++y) start[y] = x;
            oldTop = top;
            oldEnd = end;
        }
    }
}
