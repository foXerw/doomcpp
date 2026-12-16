#include "r_data.h"
#include "core/i_system.h"
#include "wad/wadfile.h"
#include <cctype>
#include <cstdio>
#include <cstring>
#include <utility>

namespace {
std::int16_t rd_i16(const byte* p) {
    return static_cast<std::int16_t>(
        static_cast<uint16_t>(p[0]) | (static_cast<uint16_t>(p[1]) << 8));
}
std::int32_t rd_i32(const byte* p) {
    return static_cast<std::int32_t>(
        static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) |
        (static_cast<uint32_t>(p[2]) << 16) | (static_cast<uint32_t>(p[3]) << 24));
}
std::string upper(std::string s) {
    for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}
}

std::array<uint32_t, 256> loadPalette(const WadFile& wad) {
    std::array<uint32_t, 256> pal{};
    auto raw = const_cast<WadFile&>(wad).readLumpByName("PLAYPAL");
    for (int i = 0; i < 256; ++i) {
        if (static_cast<size_t>(i * 3 + 2) < raw.size())
            pal[i] = (static_cast<uint32_t>(raw[i * 3]) << 24) |
                     (static_cast<uint32_t>(raw[i * 3 + 1]) << 16) |
                     (static_cast<uint32_t>(raw[i * 3 + 2]) << 8) | 0xFFu;
    }
    return pal;
}

std::vector<std::string> parsePnames(const byte* d, size_t n) {
    if (n < 4) I_Error("parsePnames: too small");
    int count = rd_i32(d);
    if (count < 0) I_Error("parsePnames: negative count");
    std::vector<std::string> out;
    out.reserve(count);
    for (int i = 0; i < count; ++i) {
        const byte* p = d + 4 + i * 8;
        if (p + 8 > d + n) I_Error("parsePnames: truncated");
        char name[9];
        std::memcpy(name, p, 8);
        name[8] = '\0';
        for (int k = 7; k >= 0 && name[k] == ' '; --k) name[k] = '\0';
        out.emplace_back(name);
    }
    return out;
}

Patch decodePatch(const byte* data, size_t n, const uint32_t* palette) {
    Patch patch;
    if (n < 8) return patch;
    int width  = rd_i16(data);
    int height = rd_i16(data + 2);
    if (width < 0 || height < 0) I_Error("decodePatch: negative dimensions");
    patch.width = width;
    patch.height = height;
    patch.leftoffset = rd_i16(data + 4);
    patch.topoffset  = rd_i16(data + 6);
    patch.rgba.assign(static_cast<size_t>(width) * static_cast<size_t>(height), 0u);  // transparent
    for (int col = 0; col < width; ++col) {
        const byte* base = data + 8;
        if (base + 4 * col + 4 > data + n) break;
        int ofs = rd_i32(base + 4 * col);
        if (ofs <= 0 || ofs >= static_cast<int>(n)) continue;
        const byte* p = data + ofs;
        while (p < data + n) {
            byte topdelta = *p++;
            if (topdelta == 0xFF) break;
            if (p + 1 > data + n) break;
            byte length = *p++;
            if (p < data + n) ++p;            // unused pad
            for (byte i = 0; i < length; ++i) {
                if (p >= data + n) break;
                byte pix = *p++;
                int row = topdelta + i;
                if (row >= 0 && row < height)
                    patch.rgba[static_cast<size_t>(row) * width + col] = palette[pix] | 0xFFu;
            }
            if (p < data + n) ++p;            // unused pad
        }
    }
    return patch;
}

std::vector<TextureDef> parseTextureDefs(const byte* d, size_t n) {
    if (n < 4) I_Error("parseTextureDefs: too small");
    int num = rd_i32(d);
    if (num < 0) I_Error("parseTextureDefs: negative numtextures");
    if (static_cast<size_t>(num) > (n - 4) / 4) I_Error("parseTextureDefs: truncated offsets");
    std::vector<TextureDef> out;
    out.reserve(num);
    for (int i = 0; i < num; ++i) {
        int ofs = rd_i32(d + 4 + size_t(i) * 4);
        if (ofs < 0 || size_t(ofs) > n || n - size_t(ofs) < 22)
            I_Error("parseTextureDefs: truncated maptexture");
        const byte* p = d + ofs;
        // maptexture_t: name(8)@0, masked(4)@8[ignore], width(2)@12, height(2)@14,
        // columndirectory(4)@16[ignore], patchcount(2)@20, mappatches@22.
        TextureDef def;
        std::memcpy(def.name, p, 8); def.name[8] = '\0';
        for (int k = 7; k >= 0 && def.name[k] == ' '; --k) def.name[k] = '\0';
        def.width  = rd_i16(p + 12);
        def.height = rd_i16(p + 14);
        int patchcount = rd_i16(p + 20);
        // Each placement also stores two unused 16-bit fields (stepdir and colormap).
        constexpr size_t stride = 10;
        if (patchcount < 0 || size_t(patchcount) > (n - size_t(ofs) - 22) / stride)
            I_Error("parseTextureDefs: truncated mappatch");
        const byte* pp = p + 22;
        for (int j = 0; j < patchcount; ++j) {
            Mappatch mp;
            mp.originx = rd_i16(pp);
            mp.originy = rd_i16(pp + 2);
            mp.patch   = rd_i16(pp + 4);
            def.patches.push_back(mp);
            pp += stride;
        }
        out.push_back(std::move(def));
    }
    return out;
}

Texture compositeTexture(const TextureDef& def, const std::vector<Patch>& patches) {
    Texture t;
    std::memcpy(t.name, def.name, 9);
    t.width = def.width;
    t.height = def.height;
    if (def.width <= 0 || def.height <= 0) return t;
    t.rgba.assign(static_cast<size_t>(def.width) * static_cast<size_t>(def.height), 0u);
    for (const Mappatch& mp : def.patches) {
        if (mp.patch < 0 || mp.patch >= static_cast<int>(patches.size())) continue;
        const Patch& pat = patches[mp.patch];
        for (int y = 0; y < pat.height; ++y) {
            for (int x = 0; x < pat.width; ++x) {
                int tx = mp.originx + x;
                int ty = mp.originy + y;
                if (tx < 0 || tx >= def.width || ty < 0 || ty >= def.height) continue;
                uint32_t src = pat.rgba[static_cast<size_t>(y) * pat.width + x];
                if (!(src & 0xFFu)) continue;                 // transparent -> skip
                t.rgba[static_cast<size_t>(ty) * def.width + tx] = src;
            }
        }
    }
    return t;
}

Flat decodeFlat(const byte* data, size_t n, const uint32_t* palette, const std::string& name) {
    Flat f;
    std::snprintf(f.name, sizeof(f.name), "%s", name.c_str());
    f.width = 64; f.height = 64;
    f.rgba.assign(64 * 64, 0u);
    for (size_t i = 0; i < 4096 && i < n; ++i) {
        byte idx = data[i];
        f.rgba[i] = palette[idx] | 0xFFu;
    }
    return f;
}

// DOOM animated flat groups (first frame -> ordered frames). Extend as needed.
struct AnimGroup { std::vector<std::string> frames; };
static const std::vector<AnimGroup>& animGroups() {
    static const std::vector<AnimGroup> g = {
        {{"NUKAGE1","NUKAGE2","NUKAGE3"}},
        {{"FWATER1","FWATER2","FWATER3","FWATER4"}},
        {{"BLOOD1","BLOOD2","BLOOD3"}},
        {{"LAVA1","LAVA2","LAVA3","LAVA4"}},
        {{"SWATER1","SWATER2","SWATER3","SWATER4"}},
    };
    return g;
}
std::string resolveFlatFrame(const std::string& name, uint32_t tick) {
    for (const auto& g : animGroups()) {
        for (size_t i = 0; i < g.frames.size(); ++i) {
            if (g.frames[i] == name) {
                return g.frames[(i + tick) % g.frames.size()];
            }
        }
    }
    return name;
}

TextureLookup::TextureLookup(std::vector<Texture> walls, std::vector<Flat> flats)
    : walls_(std::move(walls)), flats_(std::move(flats)) {
    for (int i = 0; i < static_cast<int>(flats_.size()); ++i)
        flatIndex_[upper(flats_[i].name)] = i;
    for (int i = 0; i < static_cast<int>(walls_.size()); ++i)
        wallIndex_[upper(walls_[i].name)] = i;
}

TextureLookup::TextureLookup(const WadFile& wad) {
    palette_ = loadPalette(wad);

    // PNAMES
    auto pn = const_cast<WadFile&>(wad).readLumpByName("PNAMES");
    std::vector<std::string> pnames = pn.empty() ? std::vector<std::string>{} : parsePnames(pn.data(), pn.size());

    // decode every patch referenced by TEXTURE1 (+TEXTURE2), one decode each
    std::vector<Patch> patches(pnames.size());
    auto ensurePatch = [&](int idx) {
        if (idx < 0 || idx >= static_cast<int>(patches.size())) return;
        if (patches[idx].width != 0 || patches[idx].height != 0) return;   // decoded
        int lump = const_cast<WadFile&>(wad).checkNumForName(pnames[idx]);
        if (lump < 0) { patches[idx] = Patch{0, 0, 0, 0, {}}; return; }
        auto raw = const_cast<WadFile&>(wad).readLump(lump);
        patches[idx] = raw.empty() ? Patch{0, 0, 0, 0, {}} : decodePatch(raw.data(), raw.size(), palette_.data());
    };

    auto loadLumpDefs = [&](const char* lumpName) {
        int lump = const_cast<WadFile&>(wad).checkNumForName(lumpName);
        if (lump < 0) return std::vector<TextureDef>{};
        auto raw = const_cast<WadFile&>(wad).readLump(lump);
        return raw.empty() ? std::vector<TextureDef>{} : parseTextureDefs(raw.data(), raw.size());
    };

    for (TextureDef def : loadLumpDefs("TEXTURE1")) {
        for (const Mappatch& mp : def.patches) ensurePatch(mp.patch);
        walls_.push_back(compositeTexture(def, patches));
    }
    for (TextureDef def : loadLumpDefs("TEXTURE2")) {
        for (const Mappatch& mp : def.patches) ensurePatch(mp.patch);
        walls_.push_back(compositeTexture(def, patches));
    }
    for (int i = 0; i < static_cast<int>(walls_.size()); ++i) wallIndex_[upper(walls_[i].name)] = i;

    // Flats: lumps between F_START and F_END, size==4096, name != "F_SKY1".
    bool inFlats = false;
    for (int i = 0; i < const_cast<WadFile&>(wad).numLumps(); ++i) {
        std::string nm = const_cast<WadFile&>(wad).lumpName(i);
        if (nm == "F_START") { inFlats = true; continue; }
        if (nm == "F_END")   { inFlats = false; continue; }
        if (!inFlats) continue;
        if (const_cast<WadFile&>(wad).lumpSize(i) != 4096) continue;
        if (nm == "F_SKY1") continue;   // sky marker, not a flat
        auto raw = const_cast<WadFile&>(wad).readLump(i);
        if (raw.empty()) continue;
        flats_.push_back(decodeFlat(raw.data(), raw.size(), palette_.data(), nm));
    }
    for (int i = 0; i < static_cast<int>(flats_.size()); ++i)
        flatIndex_[upper(flats_[i].name)] = i;

    // Sky backdrop: vanilla decodes the SKY1 lump as a texture and pans it horizontally.
    {
        int lump = const_cast<WadFile&>(wad).checkNumForName("SKY1");
        if (lump >= 0) {
            auto raw = const_cast<WadFile&>(wad).readLump(lump);
            if (!raw.empty()) {
                Patch p = decodePatch(raw.data(), raw.size(), palette_.data());
                if (p.width > 0 && p.height > 0) { sky_ = std::move(p); skyLoaded_ = true; }
            }
        }
    }
}

const Texture* TextureLookup::wall(const std::string& name) const {
    auto it = wallIndex_.find(upper(name));
    return it == wallIndex_.end() ? nullptr : &walls_[it->second];
}

const Flat* TextureLookup::flat(const std::string& name) const {
    auto it = flatIndex_.find(upper(name));
    return it == flatIndex_.end() ? nullptr : &flats_[it->second];
}

bool TextureLookup::isSky(const std::string& name) {
    return upper(name) == "F_SKY1";
}

const Flat* TextureLookup::flatForFrame(const std::string& name, uint32_t tick) const {
    return flat(resolveFlatFrame(name, tick));
}
