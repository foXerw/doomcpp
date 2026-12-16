#include "doctest.h"
#include "render/r_raster.h"
#include <limits>

TEST_CASE("A masked strip appears once and the distant surface fills its holes") {
    using namespace raster;
    uint32_t pixels[8]{};
    std::vector<float> depth(8, std::numeric_limits<float>::infinity());
    const uint32_t strip[] = {0xff0000ff, 0};
    for (int i = 0; i < 8; ++i) {
        const int row = textureRow(i - 2.f, 2, VerticalMode::Single);
        if (row >= 0 && strip[row]) writeOpaque(pixels, &depth, i, 10, strip[row]);
        writeOpaque(pixels, &depth, i, 20, 0x0000ffff);
        CHECK(pixels[i] == (i == 2 ? strip[0] : 0x0000ffff));
        CHECK(depth[i] == (i == 2 ? 10.f : 20.f));
    }
    CHECK(textureRow(-0.1f, 3, VerticalMode::Repeat) == 2);
    CHECK(textureRow(3.f, 3, VerticalMode::Repeat) == 0);
    CHECK(textureRow(-0.1f, 3, VerticalMode::Single) == -1);
}

TEST_CASE("Opening anchors and closed ranges") {
    const raster::Opening window{96,32};
    CHECK(window.visible());
    CHECK(window.anchor(false,16) == 96);
    CHECK(window.anchor(true,16) == 48);
    const raster::Opening closed{32,32};
    CHECK_FALSE(closed.visible());
}

TEST_CASE("Adjacent projected intervals share a single boundary") {
    CHECK(raster::columnBoundary(2.1f) == 3);
    CHECK(raster::columnBoundary(3.f) == 3);
    CHECK(raster::columnBoundary(-0.1f) == 0);
}
