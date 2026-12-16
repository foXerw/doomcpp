#include "doctest.h"
#include "render/r_plane.h"
#include "render/r_data.h"   // Flat
#include <cmath>
#include <limits>
#include <vector>

TEST_CASE("R_FindPlane merges coplanar, creates distinct") {
    int w = 16;
    std::vector<Visplane> vps;
    Flat fA{};   // default-constructed; merge key is the Flat* address, not the name
    Flat fB{};
    int a = R_FindPlane(vps, 0.0f, &fA, 160, false, w);
    int a2 = R_FindPlane(vps, 0.0f, &fA, 160, false, w);  // same key -> merge
    CHECK(a == a2);
    CHECK(vps.size() == 1);

    int b = R_FindPlane(vps, 8.0f, &fA, 160, false, w);   // different height
    CHECK(b != a);
    CHECK(vps.size() == 2);

    int c = R_FindPlane(vps, 0.0f, &fB, 160, false, w);   // different flat
    CHECK(c != a);
    CHECK(vps.size() == 3);

    int s1 = R_FindPlane(vps, 0.0f, &fA, 160, true, w);   // sky: merges all sky
    int s2 = R_FindPlane(vps, 99.0f, &fB, 200, true, w);
    CHECK(s1 == s2);
}

TEST_CASE("R_FindPlane new plane is empty (minx>maxx, columns unclaimed)") {
    std::vector<Visplane> vps;
    Flat f{};
    int i = R_FindPlane(vps, 0.0f, &f, 160, false, 8);
    CHECK(vps[i].minx == 8);      // SCREENWIDTH sentinel (empty)
    CHECK(vps[i].maxx == -1);
    REQUIRE((int)vps[i].top.size() == 8);
    for (int x = 0; x < 8; ++x) {
        CHECK(vps[i].top[x] == kOpenTop);    // unclaimed
        CHECK(vps[i].bottom[x] == kOpenBot);
    }
}

TEST_CASE("R_CheckPlane extends range on disjoint columns, splits on collision") {
    int w = 32;
    std::vector<Visplane> vps;
    Flat f{};
    int p = R_FindPlane(vps, 0.0f, &f, 160, false, w);
    // claim column 5 with a band
    vps[p].minx = 5; vps[p].maxx = 5; vps[p].top[5] = 10; vps[p].bottom[5] = 20;
    // disjoint range [10..12] -> same plane, range unions
    int q = R_CheckPlane(vps, p, 10, 12);
    CHECK(q == p);
    CHECK(vps[p].minx == 5);
    CHECK(vps[p].maxx == 12);
    // overlapping-but-unclaimed columns [4..6]: col 5 claimed -> collision -> new plane
    int r = R_CheckPlane(vps, p, 4, 6);
    CHECK(r != p);
    CHECK(vps[r].minx == 4);
    CHECK(vps[r].maxx == 6);
    CHECK(vps.size() == 2);
}

// --- Task 4: plane projection (yslope/distscale + R_DrawSpan) ---
// NOTE: one index typo fixed vs. the brief — the symmetric-pair check used
// yslope[100] with the comment "y=150"; index [100] is the horizon row
// (h/2 = 200/2 = 100 -> INFINITY), which the horizon check below also
// asserts. Changed to yslope[150] to match the comment and keep the suite
// internally consistent.

TEST_CASE("R_SetupPlaneTables fills yslope/distscale per formula") {
    PlaneCtx c; c.w = 320; c.h = 200; c.focal = 160.0f;
    R_SetupPlaneTables(c);
    REQUIRE((int)c.yslope.size() == 200);
    REQUIRE((int)c.distscale.size() == 320);
    // distscale[center] == 0
    CHECK(c.distscale[160] == doctest::Approx(0.0f));
    // yslope[y] = focal / |y - h/2|
    CHECK(c.yslope[150] == doctest::Approx(160.0f / 50.0f));   // y=150 -> |150-100|=50
    CHECK(c.yslope[50]  == doctest::Approx(160.0f / 50.0f));   // y=50  -> |50-100|=50
    // horizon row (y==100): FINITE and far (not INFINITY). P3d: was INFINITY, which forced
    // R_DrawSpan to skip the horizon row -> a permanent 1px black seam (whole row black in
    // outdoor views). Now finite so the row is drawn (dark/far) like vanilla.
    CHECK(!std::isinf(c.yslope[100]));
    CHECK(c.yslope[100] > 1e3f);
    CHECK(c.yslope[100] > c.focal);   // farther than the closest real row (|dy|=1 -> focal)
}

TEST_CASE("R_DistanceShade is monotonic decreasing with a floor") {
    // NOTE: brief's `<= 1.0f` is incompatible with the frozen Task 3 body
    // (1.15f - depth*0.0006f, no upper clamp) -> R_DistanceShade(0) == 1.15.
    // The 1.0 cap lives in R_DrawSpan, not here. Pinning the real peak.
    CHECK(R_DistanceShade(0.0f) == doctest::Approx(1.15f));
    CHECK(R_DistanceShade(100.0f) >= R_DistanceShade(500.0f));
    CHECK(R_DistanceShade(10000.0f) == doctest::Approx(0.12f));  // clamped to floor
}

TEST_CASE("R_DrawSpan writes shaded flat texels and sky writes constant") {
    PlaneCtx c; c.w = 8; c.h = 8; c.focal = 4.0f; c.eyeZ = 41.0f;
    c.px = 0; c.py = 0; c.sin = 0; c.cos = 1.0f;   // looking +Y
    std::vector<uint32_t> fb(8*8, 0); c.fb = fb.data();
    R_SetupPlaneTables(c);
    Flat f{}; f.width = 64; f.height = 64;
    f.rgba.assign(64*64, (0xFFu<<24)|(0xFFu<<16)|(0xFFu<<8)|0xFFu); // white
    // light=128 forces total shade < 1.0 (0.50) regardless of distance clamp,
    // so white must be shaded down.
    R_DrawSpan(c, 6, 0, 7, &f, /*planeheight=*/41.0f, /*light=*/128, /*sky=*/false);
    for (int x = 0; x < 8; ++x) {
        uint32_t px = fb[6*8 + x];
        CHECK((px >> 24 & 0xFF) < 0xFF);   // shaded down from full white
        CHECK((px & 0xFF) == 0xFF);        // alpha opaque
    }
    // sky span: constant kSkyColor
    R_DrawSpan(c, 1, 0, 7, nullptr, 0.0f, 0, /*sky=*/true);
    for (int x = 0; x < 8; ++x)
        CHECK(fb[1*8 + x] == kSkyColor);
}

TEST_CASE("R_DrawSpan draws the horizon row (y==h/2) instead of leaving a black seam") {
    PlaneCtx c; c.w = 8; c.h = 8; c.focal = 4.0f; c.eyeZ = 0.0f;
    c.px = 0; c.py = 0; c.sin = 0; c.cos = 1.0f;   // looking +Y
    std::vector<uint32_t> fb(8*8, 0); c.fb = fb.data();
    R_SetupPlaneTables(c);
    Flat f{}; f.width = 64; f.height = 64;
    f.rgba.assign(64*64, (0x80u<<24)|(0x80u<<16)|(0x80u<<8)|0xFFu);   // grey, opaque
    int hy = c.h / 2;                                  // the horizon row
    R_DrawSpan(c, hy, 0, 7, &f, /*planeheight=*/41.0f, /*light=*/255, /*sky=*/false);
    for (int x = 0; x < 8; ++x) {
        CHECK(fb[hy*8 + x] != 0u);                    // drawn, NOT left at clear-color black
        CHECK((fb[hy*8 + x] & 0xFFu) == 0xFFu);        // opaque
    }
}

// --- Task 5: R_PlaneSpans (row-run span enumeration) ---
// NOTE: brief's name had a ';' ("runs; skips gaps") which is the CMake list
// separator and breaks CTest discovery (Task 4 lesson) -> replaced with ','.
TEST_CASE("R_PlaneSpans emits contiguous (y,x1,x2) runs, skips gaps/unclaimed") {
    int w = 8;
    Visplane pl; pl.minx = 0; pl.maxx = 5;
    pl.top.assign(w, kOpenTop); pl.bottom.assign(w, kOpenBot);
    // columns 0..2 cover rows 1..2; col 3 unclaimed (gap); col 4..5 cover rows 1..2
    for (int x = 0; x <= 2; ++x) { pl.top[x] = 1; pl.bottom[x] = 2; }
    for (int x = 4; x <= 5; ++x) { pl.top[x] = 1; pl.bottom[x] = 2; }
    auto spans = R_PlaneSpans(pl);
    // Expect, per row y=1 and y=2: run [0,2] and run [4,5] => 4 spans
    REQUIRE(spans.size() == 4);
    CHECK(std::get<0>(spans[0]) == 1); CHECK(std::get<1>(spans[0]) == 0); CHECK(std::get<2>(spans[0]) == 2);
    CHECK(std::get<0>(spans[1]) == 1); CHECK(std::get<1>(spans[1]) == 4); CHECK(std::get<2>(spans[1]) == 5);
    CHECK(std::get<0>(spans[2]) == 2); CHECK(std::get<1>(spans[2]) == 0); CHECK(std::get<2>(spans[2]) == 2);
    CHECK(std::get<0>(spans[3]) == 2); CHECK(std::get<1>(spans[3]) == 4); CHECK(std::get<2>(spans[3]) == 5);
}

TEST_CASE("R_PlaneSpans: empty plane (minx>maxx) yields nothing") {
    Visplane pl; pl.minx = 5; pl.maxx = -1;
    pl.top.assign(8, kOpenTop); pl.bottom.assign(8, kOpenBot);
    CHECK(R_PlaneSpans(pl).empty());
}

// ---- P8a: visplanes must also record depth, so sprites behind a floor are hidden ----

TEST_CASE("R_DrawSpan maps the sky patch by view angle, not by screen column") {
    PlaneCtx c; c.w = 8; c.h = 8; c.focal = 4.0f; c.eyeZ = 4.0f;
    c.px = c.py = 0.0f; c.sin = 0.0f; c.cos = 1.0f;   // viewAng = atan2(sin,cos) = 0
    std::vector<uint32_t> fb(64, 0u); c.fb = fb.data();
    R_SetupPlaneTables(c);
    // A 16-wide sky whose column k is the colour k, so the sampled column is readable.
    Patch sky; sky.width = 16; sky.height = 4;
    sky.rgba.assign(16 * 4, 0u);
    for (int tx = 0; tx < 16; ++tx)
        for (int ty = 0; ty < 4; ++ty)
            sky.rgba[ty * 16 + tx] = (static_cast<uint32_t>(tx) << 16) | 0xFFu;
    c.sky = &sky;
    R_DrawSpan(c, 1, 0, 7, nullptr, 4.0f, 255, true);
    const int midCol = static_cast<int>((fb[1 * 8 + 4] >> 16) & 0xFF);   // x=4 is left of centre
    const int right  = static_cast<int>((fb[1 * 8 + 7] >> 16) & 0xFF);
    CHECK(midCol != right);                       // the panorama varies across the screen
    CHECK((fb[1 * 8 + 0] & 0xFFu) == 0xFFu);      // sky is opaque, never "unpainted"
    c.viewAng = 1.57079632679f;  // rotate the camera a quarter turn
    std::fill(fb.begin(), fb.end(), 0u);
    R_DrawSpan(c, 1, 0, 7, nullptr, 4.0f, 255, true);
    CHECK(static_cast<int>((fb[1 * 8 + 4] >> 16) & 0xFF) != midCol);
    // Sky must not occlude sprites: no depth is recorded for it.
    std::vector<float> depth(64, std::numeric_limits<float>::infinity());
    c.depth = &depth;
    R_DrawSpan(c, 1, 0, 7, nullptr, 4.0f, 255, true);
    CHECK(std::isinf(depth[8]));
}

TEST_CASE("R_DrawSpan records the plane's forward depth (with a half-unit sprite tolerance)") {
    PlaneCtx c; c.w = 8; c.h = 8; c.focal = 4.0f; c.eyeZ = 4.0f;
    c.px = c.py = 0.0f; c.sin = 0.0f; c.cos = 1.0f;
    std::vector<uint32_t> fb(64, 0u); c.fb = fb.data();
    std::vector<float> depth(64, std::numeric_limits<float>::infinity());
    c.depth = &depth;
    auto spriteDepth = depth;
    c.spriteDepth = &spriteDepth;
    R_SetupPlaneTables(c);
    Flat f; f.width = f.height = 64; f.rgba.assign(64 * 64, 0x112233FFu);
    // Row 6 is 2 px under the horizon: dist = planeheight * yslope[6] = 4 * (4/2) = 8.
    R_DrawSpan(c, 6, 0, 7, &f, 4.0f, 255, false);
    CHECK(fb[6 * 8 + 3] != 0u);                                  // painted
    CHECK(depth[6 * 8 + 3] == doctest::Approx(8.f));
    CHECK(spriteDepth[6 * 8 + 3] == doctest::Approx(8.5f));
    CHECK(std::isinf(depth[0]));                                 // rows it did not paint stay far
}

TEST_CASE("R_DrawSpan: sky never occludes anything") {
    PlaneCtx c; c.w = 8; c.h = 8; c.focal = 4.0f; c.eyeZ = 4.0f;
    c.px = c.py = 0.0f; c.sin = 0.0f; c.cos = 1.0f;
    std::vector<uint32_t> fb(64, 0u); c.fb = fb.data();
    std::vector<float> depth(64, std::numeric_limits<float>::infinity());
    c.depth = &depth;
    R_SetupPlaneTables(c);
    R_DrawSpan(c, 6, 0, 7, nullptr, 4.0f, 255, true);            // sky row
    CHECK(fb[6 * 8 + 3] == kSkyColor);                           // drawn...
    CHECK(std::isinf(depth[6 * 8 + 3]));                         // ...but infinitely far
}

TEST_CASE("Near surfaces survive later floor and sky passes") {
    PlaneCtx c{};
    c.w = c.h = 8;
    c.focal = 4;
    c.cos = 1;
    R_SetupPlaneTables(c);
    constexpr uint32_t red = 0xff0000ff;
    std::vector<uint32_t> pixels(64, red);
    std::vector<float> depth(64, 2.f);
    c.fb = pixels.data();
    c.depth = &depth;
    Flat flat{};
    flat.rgba.assign(4096, 0x0000ffff);
    const int i = 6 * 8 + 3;
    depth[i+1] = std::numeric_limits<float>::infinity();
    R_DrawSpan(c, 6, 3, 4, &flat, 4, 255, false);
    CHECK(pixels[i] == red);
    CHECK(depth[i] == 2.f);
    CHECK(pixels[i+1] == 0x0000ffff);
    R_DrawSpan(c, 6, 3, 4, nullptr, 0, 255, true);
    CHECK(pixels[i] == red);
    CHECK(pixels[i+1] == 0x0000ffff);
    Patch sky{};
    sky.width = sky.height = 1;
    sky.rgba = {0x00ff00ff};
    c.sky = &sky;
    R_DrawSpan(c, 6, 3, 4, nullptr, 0, 255, true);
    CHECK(pixels[i] == red);
    CHECK(pixels[i+1] == 0x0000ffff);
}

TEST_CASE("Floor texels remain fixed when occlusion splits a rotating span") {
    PlaneCtx c{};
    c.w = 320; c.h = 168; c.focal = 160;
    c.px = 12000.25f; c.py = -9000.75f;
    R_SetupPlaneTables(c);
    Flat flat{};
    for (unsigned i = 0; i < 4096; ++i)
        flat.rgba.push_back(((i % 64) << 26) | ((i / 64) << 18) | 255u);
    std::vector<uint32_t> whole(c.w*c.h), split(whole);
    for (int angle = 0; angle < 360; angle += 5) {
        CAPTURE(angle);
        c.sin = std::sin(angle * 0.01745329252f);
        c.cos = std::cos(angle * 0.01745329252f);
        c.fb = whole.data();
        R_DrawSpan(c, 127, 0, 319, &flat, 41, 255, false);
        c.fb = split.data();
        for (int x = 0; x < 320; x += 16)
            R_DrawSpan(c, 127, x, x+15, &flat, 41, 255, false);
        REQUIRE(whole == split);
    }
}

TEST_CASE("A floor closer than a wall by a quarter unit wins the world depth test") {
    PlaneCtx c{};
    c.w = c.h = 8;
    c.focal = 4;
    c.cos = 1;
    R_SetupPlaneTables(c);
    Flat floor{};
    floor.rgba.assign(4096, 0x0000ffff);
    std::vector<uint32_t> pixels(64, 0xff0000ff);
    std::vector<float> depth(64, 8.25f);
    c.fb = pixels.data();
    c.depth = &depth;
    R_DrawSpan(c, 6, 0, 7, &floor, 4, 255, false);
    CHECK(pixels[48] == 0x0000ffff);
    CHECK(depth[48] == doctest::Approx(8.f));
}

TEST_CASE("Streaming plane spans match the row scan for every pair of column intervals") {
    PlaneCtx c{};
    c.w = 6;
    c.h = 5;
    c.focal = 3;
    c.eyeZ = 4;
    c.cos = 1;
    R_SetupPlaneTables(c);
    Flat flat{};
    for (uint32_t i = 0; i < 4096; ++i) flat.rgba.push_back((i << 16) | 255u);
    std::vector<Visplane> planes(1);
    auto& pl = planes.front();
    pl.flat = &flat;
    pl.lightlevel = 255;
    pl.minx = 1;
    pl.maxx = 5;
    pl.top.assign(c.w, kOpenTop);
    pl.bottom.assign(c.w, kOpenBot);
    std::vector<std::pair<int,int>> bands{{kOpenTop,kOpenBot}};
    for (int top = 0; top < c.h; ++top)
        for (int bot = top; bot < c.h; ++bot) bands.emplace_back(top, bot);
    for (auto a : bands) for (auto b : bands) {
        // A repeated column, a transition, a gap and a run reaching the right edge.
        for (int x : {1,2,5}) std::tie(pl.top[x], pl.bottom[x]) = a;
        std::tie(pl.top[3], pl.bottom[3]) = b;
        std::vector<uint32_t> actual(c.w*c.h), expected(actual);
        std::vector<float> depth(actual.size(), std::numeric_limits<float>::infinity());
        auto refDepth = depth;
        c.fb = expected.data();
        c.depth = &refDepth;
        for (auto [y,x1,x2] : R_PlaneSpans(pl))
            R_DrawSpan(c, y, x1, x2, pl.flat, c.eyeZ, pl.lightlevel, false);
        c.fb = actual.data();
        c.depth = &depth;
        R_DrawPlanes(c, planes);
        REQUIRE(actual == expected);
        REQUIRE(depth == refDepth);
    }
}

TEST_CASE("Recycled plane columns forget previous sky, material and coverage") {
    std::vector<Visplane> active, spare(2);
    for (auto& p : spare) {
        p.sky = true;
        p.top.assign(12, 0);
        p.bottom.assign(12, 31);
    }
    Flat flat{};
    const int base = R_FindPlane(active, 8, &flat, 160, false, 8, &spare);
    REQUIRE(R_CheckPlane(active, base, 0, 7, &spare) == base);
    active[base].top[4] = 1;
    const int split = R_CheckPlane(active, base, 4, 6, &spare);
    REQUIRE(split != base);
    CHECK(spare.empty());
    CHECK_FALSE(active[split].sky);
    CHECK(active[split].flat == &flat);
    CHECK(active[split].lightlevel == 160);
    CHECK(active[split].top == std::vector<int>(8, kOpenTop));
    CHECK(active[split].bottom == std::vector<int>(8, kOpenBot));
}

TEST_CASE("Sky rows run from clouds down to the horizon") {
    Patch sky{1,4,0,0,{0x110000ff,0x220000ff,0x330000ff,0x440000ff}};
    PlaneCtx c{};
    c.w = c.h = 8;
    c.focal = 4;
    c.sky = &sky;
    std::vector<uint32_t> pixels(64);
    c.fb = pixels.data();
    for (int y = 0; y < 8; ++y)
        R_DrawSpan(c,y,0,7,nullptr,0,255,true);
    CHECK(pixels[0] == sky.rgba.front());
    CHECK(pixels[4*8] == sky.rgba.back());
    for (int y = 1; y < 8; ++y)
        CHECK(pixels[y*8] >= pixels[(y-1)*8]);
}
