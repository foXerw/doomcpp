#include "doctest.h"
#include "platform/frame.h"

TEST_CASE("Simulation advances at 35 Hz independent of display rate") {
    for (unsigned hz : {30u, 60u, 75u, 120u, 144u, 240u}) {
        CAPTURE(hz);
        frame::Clock clock;
        int steps = 0;
        for (unsigned i = 1; i <= 60*hz; ++i)
            steps += clock.advance(i*1000/hz);
        CHECK(steps == 2100);
        CHECK(clock.fraction() == 0.f);
    }
}

TEST_CASE("Frame clock wraps, caps stalls and resets on transitions") {
    frame::Clock clock;
    clock.reset(UINT32_MAX-19);
    CHECK(clock.advance(10) == 1);
    CHECK(clock.fraction() == doctest::Approx(0.05f));
    CHECK(clock.advance(9000) == 4);
    CHECK(clock.advance(9000) == 0);
    clock.reset(12000);
    CHECK(clock.advance(12028) == 0);
    CHECK(clock.advance(12029) == 1);
}

TEST_CASE("Camera follows the shortest arc in either direction and snaps on jumps") {
    frame::View a{1,2,3,0u-ANG45}, b{3,6,9,ANG45};
    const auto mid = frame::interpolate(a,b,0.5f);
    CHECK(mid.x == 2);
    CHECK(mid.y == 4);
    CHECK(mid.z == 6);
    CHECK(mid.yaw == 0);
    CHECK(frame::interpolate(b,a,0.5f).yaw == 0);
    b.x = 500;
    CHECK(frame::interpolate(a,b,0.1f).x == b.x);
    CHECK(frame::interpolate(a,b,0.1f).yaw == b.yaw);
}

TEST_CASE("Mouse delta is consumed once, independent of event grouping") {
    int left = -120, right = 120, first = 50, second = 70;
    const auto turn = frame::consumeTurn(right);
    CHECK(turn + frame::consumeTurn(left) == 0u);
    CHECK(turn == frame::consumeTurn(first) + frame::consumeTurn(second));
    CHECK(frame::consumeTurn(right) == 0u);
}

TEST_CASE("Viewport fits and centers the complete 320 by 200 framebuffer") {
    const auto wide = frame::fit(320,200,960,540);
    CHECK(wide.x == 48);
    CHECK(wide.y == 0);
    CHECK(wide.w == 864);
    CHECK(wide.h == 540);
    const auto tall = frame::fit(320,200,500,600);
    CHECK(tall.x == 0);
    CHECK(tall.y == 143);
    CHECK(tall.w == 500);
    CHECK(tall.h == 313);
}
