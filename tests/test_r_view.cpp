#include <algorithm>
#include "doctest.h"
#include "render/r_bsp.h"
#include "render/r_data.h"
#include "play/p_setup.h"
#include <cmath>

namespace {
MapData makeWall(bool split) {
    MapData m;
    m.vertices = {{-128*FRACUNIT,32*FRACUNIT},{128*FRACUNIT,32*FRACUNIT},
                  {-17*FRACUNIT,32*FRACUNIT}};
    m.sectors = {{-128,128,"","",255,0,0}};
    m.sides = {{0,0,"","","GRID",0}};
    m.lines = {{0,1,0,0,0,{0,-1}}};
    if (split) m.segs = {{0,2,0,0,0,0,-1},{2,1,0,0,111,0,-1}};
    else m.segs = {{0,1,0,0,0,0,-1}};
    m.subsectors = {{int(m.segs.size()),0},{0,0}};
    m.nodes = {{0,0,0,1,{NF_SUBSECTOR,NF_SUBSECTOR+1}}};
    return m;
}
TextureLookup grid() {
    Texture t{"GRID",16,16,{}};
    for (unsigned i=0; i<256; ++i) t.rgba.push_back((i<<24)|0x00ffffffu);
    return TextureLookup(std::vector<Texture>{t});
}
}

TEST_CASE("Splitting a wall preserves every texel through a camera sweep") {
    auto whole = makeWall(false), split = makeWall(true);
    const auto textures = grid();
    std::vector<uint32_t> a(96*64), b(a);
    constexpr uint32_t clear = 0xff00ffff;
    for (int i=-40; i<=40; ++i) {
        CAPTURE(i);
        float yaw = i*0.01f;
        R_RenderView(a.data(),96,64,whole,textures,0,0,yaw,0,0,nullptr,nullptr,clear);
        R_RenderView(b.data(),96,64,split,textures,0,0,yaw,0,0,nullptr,nullptr,clear);
        REQUIRE(std::count(a.begin(),a.end(),clear) == 0);
        REQUIRE(std::count(b.begin(),b.end(),clear) == 0);
        REQUIRE(a == b);
    }
}

TEST_CASE("A moving opening clips a single masked strip over a distant wall") {
    auto m = makeWall(false);
    m.vertices.push_back({-128*FRACUNIT,64*FRACUNIT});
    m.vertices.push_back({128*FRACUNIT,64*FRACUNIT});
    m.sectors.push_back({-32,32,"","",255,0,0});
    m.sides[0] = {0,0,"","","STRIP",0};
    m.sides.push_back({0,0,"","","BACK",0});
    m.lines.push_back({3,4,0,0,0,{1,-1}});
    m.segs[0].backsector = 1;
    m.segs.push_back({3,4,1,0,0,0,-1});
    m.subsectors = {{1,1},{1,0}};
    constexpr uint32_t red=0xff0000ff, blue=0x0000ffff;
    const TextureLookup textures(std::vector<Texture>{
        {"STRIP",1,3,{red,0,red}}, {"BACK",1,1,{blue}}});
    std::vector<uint32_t> pixels(64*64);
    for (bool bottom : {false,true}) {
        m.lines[0].flags = bottom ? ML_DONTPEGBOTTOM : 0;
        for (int gap : {20,8,3,8,20}) {
            CAPTURE(gap);
            CAPTURE(bottom);
            m.sectors[1].ceilingheight = gap;
            m.sectors[1].floorheight = -gap;
            R_RenderView(pixels.data(),64,64,m,textures,0,0,0,0,0,nullptr,nullptr,0xff00ffffu);
            const int start = bottom ? 32+gap-3 : 32-gap;
            for (int y=32-gap; y<32+gap; ++y) {
                const bool painted = y==start || y==start+2;
                REQUIRE(pixels[y*64+32] == (painted ? red : blue));
            }
        }
    }
}

TEST_CASE("A single convex room needs no partition nodes") {
    auto m = makeWall(false);
    m.nodes.clear();
    m.subsectors.resize(1);
    std::vector<uint32_t> pixels(64*64);
    R_RenderView(pixels.data(),64,64,m,grid(),0,0,0,0,0);
    CHECK(pixels[32*64+32] == 0x00ffffffu);
    CHECK(std::count(pixels.begin(),pixels.end(),0u) == 0);
}

TEST_CASE("Reused view buffers follow viewport, lighting and texture changes") {
    auto m = makeWall(true);
    const auto textures = grid();
    constexpr uint32_t clear = 0xff00ffff;
    const TextureLookup solid(std::vector<Texture>{{"GRID",1,1,{0xff0000ff}}});
    for (auto [w,h] : {std::pair{320,168}, {640,336}, {321,169}, {97,97}, {320,168}}) {
        CAPTURE(w);
        CAPTURE(h);
        std::vector<uint32_t> pixels(w*h+2, 0x12345678u);
        auto draw = [&](const TextureLookup& t) {
            R_RenderView(pixels.data()+1,w,h,m,t,0,0,0,0,0,nullptr,nullptr,clear);
            REQUIRE(pixels.front() == 0x12345678u);
            REQUIRE(pixels.back() == 0x12345678u);
            REQUIRE(std::count(pixels.begin(),pixels.end(),clear) == 0);
        };
        draw(textures);
        const auto reference = pixels;
        draw(solid);
        CHECK(std::count(pixels.begin(),pixels.end(),0xff0000ffu) == w*h);
        m.sectors[0].lightlevel = 0;
        draw(solid);
        CHECK(std::count(pixels.begin(),pixels.end(),0x000000ffu) == w*h);
        m.sectors[0].lightlevel = 255;
        draw(textures);
        CHECK(pixels == reference);
    }
}

TEST_CASE("Coplanar lighting boundaries survive reuse of a distant bright plane") {
    MapData m;
    constexpr int u = FRACUNIT;
    m.vertices = {{-64*u,64*u},{0,64*u},{64*u,64*u},{0,32*u},{32*u,32*u}};
    m.sectors = {{-8,8,"WHITE","WHITE",64,0,0},{-8,8,"WHITE","WHITE",255,0,0}};
    m.sides = {{0,0,"","","GRID",1},{0,0,"","","",0},{0,0,"","","",1}};
    m.lines = {{0,1,0,0,0,{0,-1}},{3,4,0,0,0,{1,2}},{1,2,0,0,0,{0,-1}}};
    // The left wall reserves the bright plane before the right portal marks the shade.
    m.segs = {{0,1,0,0,0,1,-1},{3,4,1,0,0,0,1},{1,2,2,0,0,1,-1}};
    m.subsectors = {{3,0}};
    const TextureLookup textures(std::vector<Texture>{{"GRID",1,1,{0xffffffffu}}},
                                 {{"WHITE",64,64,std::vector<uint32_t>(4096,0xffffffffu)}});
    std::vector<uint32_t> pixels(64*64);
    for (int order=0; order<2; ++order) {
        R_RenderView(pixels.data(),64,64,m,textures,0,0,0,0,0);
        auto red = [&](int x, int y) { return pixels[y*64+x] >> 24; };
        for (int y : {20,44}) {
            CHECK(red(16,y) > 200);
            CHECK(red(48,y) > 0);
            CHECK(red(48,y) < 100);
        }
        for (int y : {26,38}) CHECK(red(48,y) > 200);
        std::swap(m.segs[0],m.segs[1]);
    }
}
