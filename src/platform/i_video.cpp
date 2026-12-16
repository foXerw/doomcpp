#define SDL_MAIN_HANDLED
#include <SDL2/SDL.h>
#include "i_video.h"
#include "frame.h"
#include "core/i_system.h"
#include <algorithm>
#include <string>

namespace {
SDL_Window*   g_window   = nullptr;
SDL_Renderer* g_renderer = nullptr;
SDL_Texture*  g_texture  = nullptr;
int g_w = 0;
int g_h = 0;

constexpr Uint32 PIXEL_FORMAT = SDL_PIXELFORMAT_RGBA8888;
}

namespace i_video {

bool init(int width, int height, const std::string& title) {
    g_w = width;
    g_h = height;

    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        I_Printf(std::string("SDL_Init failed: ") + SDL_GetError());
        return false;
    }
    g_window = SDL_CreateWindow(title.c_str(),
        SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
        width * 2, height * 2, SDL_WINDOW_SHOWN | SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI);
    if (!g_window) {
        I_Printf(std::string("SDL_CreateWindow failed: ") + SDL_GetError());
        return false;
    }
    g_renderer = SDL_CreateRenderer(g_window, -1,
        SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!g_renderer) {
        // Fall back to software rendering (headless / no GPU / locked desktop).
        I_Printf(std::string("no accelerated renderer, trying software: ") + SDL_GetError());
        g_renderer = SDL_CreateRenderer(g_window, -1, SDL_RENDERER_SOFTWARE);
    }
    if (!g_renderer) {
        I_Printf(std::string("SDL_CreateRenderer failed: ") + SDL_GetError());
        return false;
    }
    SDL_SetWindowMinimumSize(g_window, width, height);
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "nearest");
    SDL_SetRenderDrawColor(g_renderer, 0, 0, 0, 255);
    g_texture = SDL_CreateTexture(g_renderer, PIXEL_FORMAT,
        SDL_TEXTUREACCESS_STREAMING, width, height);
    if (!g_texture) {
        I_Printf(std::string("SDL_CreateTexture failed: ") + SDL_GetError());
        return false;
    }
    return true;
}

void present(const std::uint32_t* pixels) {
    // SDL handles driver-specific texture pitch. Fit the whole framebuffer,
    // including the HUD, in physical output pixels on high-DPI displays.
    if (SDL_UpdateTexture(g_texture, nullptr, pixels, g_w * sizeof(*pixels)) != 0) {
        I_Printf(std::string("SDL_UpdateTexture failed: ") + SDL_GetError());
        return;
    }
    int w, h;
    if (SDL_GetRendererOutputSize(g_renderer, &w, &h) || w <= 0 || h <= 0) return;
    const auto box = frame::fit(g_w, g_h, w, h);
    const SDL_Rect dst{box.x, box.y, box.w, box.h};
    SDL_RenderClear(g_renderer);
    SDL_RenderCopy(g_renderer, g_texture, nullptr, &dst);
    SDL_RenderPresent(g_renderer);
}

bool pollEvents() {
    SDL_Event ev;
    while (SDL_PollEvent(&ev)) {
        if (ev.type == SDL_QUIT) return false;
        if (ev.type == SDL_KEYDOWN && ev.key.keysym.sym == SDLK_ESCAPE) return false;
    }
    return true;
}

bool pollEvents(Input& input) {
    input.focusChanged = false;
    SDL_Event ev;
    while (SDL_PollEvent(&ev)) {
        if (ev.type == SDL_QUIT) return false;
        if (ev.type == SDL_KEYDOWN && ev.key.keysym.sym == SDLK_ESCAPE) return false;
        if (ev.type == SDL_WINDOWEVENT) {
            if (ev.window.event == SDL_WINDOWEVENT_FOCUS_LOST) {
                SDL_SetRelativeMouseMode(SDL_FALSE);
                input = Input{};
                input.focused = false;
                input.focusChanged = true;
            } else if (ev.window.event == SDL_WINDOWEVENT_FOCUS_GAINED) {
                input.focused = true;
                input.focusChanged = true;
            }
        }
        if (!input.focused) continue;
        if (ev.type == SDL_KEYDOWN && !ev.key.repeat) {
            if (ev.key.keysym.scancode == SDL_SCANCODE_F12) input.captureFrame = true;
            if (ev.key.keysym.scancode == SDL_SCANCODE_F11) {
                const bool full = SDL_GetWindowFlags(g_window) & SDL_WINDOW_FULLSCREEN;
                if (SDL_SetWindowFullscreen(g_window, full ? 0 : SDL_WINDOW_FULLSCREEN_DESKTOP))
                    I_Printf(SDL_GetError());
            }
            if (ev.key.keysym.scancode == SDL_SCANCODE_F2) {
                input.mouseX = 0;
                if (SDL_SetRelativeMouseMode(SDL_GetRelativeMouseMode() ? SDL_FALSE : SDL_TRUE))
                    I_Printf(SDL_GetError());
            }
        }
        if (ev.type == SDL_MOUSEMOTION && SDL_GetRelativeMouseMode()) {
            input.mouseX = static_cast<int>(std::clamp<int64_t>(
                int64_t(input.mouseX) + ev.motion.xrel, -32768, 32768));
        }
        // P5a toss key: G, edge-triggered (repeat==0 so holding doesn't flood).
        if (ev.type == SDL_KEYDOWN && ev.key.keysym.scancode == SDL_SCANCODE_G &&
            ev.key.repeat == 0)
            input.spawn = true;
        // P6a use key (doors/switches): Space, edge-triggered.
        if (ev.type == SDL_KEYDOWN && ev.key.keysym.scancode == SDL_SCANCODE_SPACE &&
            ev.key.repeat == 0)
            input.use = true;
        // P7 campaign: Enter continues, F5/F9 quick save/load.
        if (ev.type == SDL_KEYDOWN && ev.key.keysym.scancode == SDL_SCANCODE_RETURN &&
            ev.key.repeat == 0)
            input.enter = true;
        if (ev.type == SDL_KEYDOWN && ev.key.keysym.scancode == SDL_SCANCODE_F5 &&
            ev.key.repeat == 0)
            input.save = true;
        if (ev.type == SDL_KEYDOWN && ev.key.keysym.scancode == SDL_SCANCODE_F9 &&
            ev.key.repeat == 0)
            input.load = true;
        // P5b weapon slots: 1-8 -> fist/chainsaw/pistol/shotgun/chaingun/rocket/plasma/bfg.
        if (ev.type == SDL_KEYDOWN && ev.key.repeat == 0 &&
            ev.key.keysym.scancode >= SDL_SCANCODE_1 && ev.key.keysym.scancode <= SDL_SCANCODE_8) {
            // Slot 0..7 matches weapontype_t order (fist/chainsaw/pistol/shotgun/
            // chaingun/rocket/plasma/bfg); main passes it straight to P_PlayerThink.
            input.weaponSwitch = ev.key.keysym.scancode - SDL_SCANCODE_1;
        }
    }
    if (!input.focused) return true;
    const Uint8* kb = SDL_GetKeyboardState(nullptr);
    input.forward     = kb[SDL_SCANCODE_W] || kb[SDL_SCANCODE_UP];
    input.back        = kb[SDL_SCANCODE_S] || kb[SDL_SCANCODE_DOWN];
    input.turnLeft    = kb[SDL_SCANCODE_LEFT];
    input.turnRight   = kb[SDL_SCANCODE_RIGHT];
    input.strafeLeft  = kb[SDL_SCANCODE_A];
    input.strafeRight = kb[SDL_SCANCODE_D];
    input.fire        = kb[SDL_SCANCODE_LCTRL] || kb[SDL_SCANCODE_RCTRL];
    input.run         = kb[SDL_SCANCODE_LSHIFT] || kb[SDL_SCANCODE_RSHIFT];
    return true;
}

void shutdown() {
    if (g_texture)  SDL_DestroyTexture(g_texture);
    if (g_renderer) SDL_DestroyRenderer(g_renderer);
    if (g_window)   SDL_DestroyWindow(g_window);
    g_texture  = nullptr;
    g_renderer = nullptr;
    g_window   = nullptr;
    SDL_Quit();
}

} // namespace i_video
