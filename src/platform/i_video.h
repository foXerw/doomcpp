#pragma once
#include <cstdint>
#include <string>

// Movement/turn input state, SDL-free for the header.
struct Input {
    bool captureFrame = false;
    bool focused = true, focusChanged = false;
    int mouseX = 0;
    bool forward=false, back=false;
    bool turnLeft=false, turnRight=false;
    bool strafeLeft=false, strafeRight=false;
    bool spawn=false;       // P5a: edge-triggered (set on G KEYDOWN w/ repeat==0)
    bool fire=false;        // P5b: held Ctrl fires the ready weapon
    bool use=false;         // P6a: edge-triggered Space opens doors/uses switches
    int  weaponSwitch=-1;   // P5b: edge-triggered weapon slot (1..8 -> weapontype or -1)
    bool enter=false;       // P7: edge-triggered Enter (intermission/death continue)
    bool save=false;        // P7: edge-triggered F5 quick save
    bool load=false;        // P7: edge-triggered F9 quick load
    bool run=false;         // P7: Shift = run (vanilla forwardmove 50 vs 25)
};

namespace i_video {

// Initialize an SDL2 window + renderer + streaming texture of the given
// logical (framebuffer) resolution. Returns false (and logs) on failure.
bool init(int width, int height, const std::string& title);

// Copy a width*height RGBA8888 pixel buffer to the screen, scaled to the window.
void present(const std::uint32_t* pixels);

// Drain the event queue for one frame. Returns false on window-close or ESC.
bool pollEvents();

// Same, plus fills movement/turn state from held keys (WASD + arrows).
bool pollEvents(Input& input);

// Tear down SDL video resources.
void shutdown();

} // namespace i_video
