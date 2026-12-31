#include "platform/input.h"
#include "core/clock.h"
#include <SDL.h>

const InputFrame& Input::poll() {
    f_.prev = f_.s;
    pad_.poll();
    f_.s = pad_.state();
    f_.actionTimes = pad_.takeActionTimes();
    f_.padConnected = pad_.connected();
    f_.padLost = wasConnected_ && !f_.padConnected;
    wasConnected_ = f_.padConnected;

    if (keyboard_) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_QUIT) f_.quit = true;
            if (e.type == SDL_KEYDOWN && !e.key.repeat) f_.actionTimes.push_back(nowNs());
        }
        const Uint8* k = SDL_GetKeyboardState(nullptr);
        auto map = [&](SDL_Scancode sc, Btn b) { if (k[sc]) f_.s.down[size_t(b)] = true; };
        map(SDL_SCANCODE_J, Btn::A);  map(SDL_SCANCODE_RETURN, Btn::A); map(SDL_SCANCODE_SPACE, Btn::A);
        map(SDL_SCANCODE_K, Btn::B);  map(SDL_SCANCODE_U, Btn::X);      map(SDL_SCANCODE_I, Btn::Y);
        map(SDL_SCANCODE_ESCAPE, Btn::Back); map(SDL_SCANCODE_P, Btn::Start);
        map(SDL_SCANCODE_UP, Btn::Up);     map(SDL_SCANCODE_W, Btn::Up);    map(SDL_SCANCODE_DOWN, Btn::Down);   map(SDL_SCANCODE_S, Btn::Down);
        map(SDL_SCANCODE_LEFT, Btn::Left); map(SDL_SCANCODE_A, Btn::Left);  map(SDL_SCANCODE_RIGHT, Btn::Right); map(SDL_SCANCODE_D, Btn::Right);
    }

    const int x = f_.held(Btn::Right) || f_.s.lx > .5f ? 1 : f_.held(Btn::Left) || f_.s.lx < -.5f ? -1 : 0;
    const int y = f_.held(Btn::Down) || f_.s.ly > .5f ? 1 : f_.held(Btn::Up) || f_.s.ly < -.5f ? -1 : 0;
    f_.menuX = f_.menuY = 0;
    const uint64_t t = nowNs();
    if (x != lastX_ || y != lastY_ || ((x || y) && t >= repeatAt_)) {
        repeatAt_ = t + (x != lastX_ || y != lastY_ ? 450000000ull : 160000000ull);
        f_.menuX = x; f_.menuY = y;
    }
    lastX_ = x; lastY_ = y;
    return f_;
}
