// PC'de deneme icin SDL penceresi ve ekransiz surum. Kartlarda KULLANILMAZ.
#include "core/clock.h"
#include "platform/display.h"
#include <SDL.h>
#include <stdexcept>

namespace {
class SdlDisplay final : public Display {
public:
    explicit SdlDisplay(bool vsync) {
        if (SDL_InitSubSystem(SDL_INIT_VIDEO) < 0) throw std::runtime_error(std::string("SDL video: ") + SDL_GetError());
        win_ = SDL_CreateWindow("Testbench (PC deneme)", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, SCREEN_W, SCREEN_H, SDL_WINDOW_RESIZABLE);
        ren_ = win_ ? SDL_CreateRenderer(win_, -1, vsync ? SDL_RENDERER_PRESENTVSYNC : 0) : nullptr;
        tex_ = ren_ ? SDL_CreateTexture(ren_, SDL_PIXELFORMAT_XRGB8888, SDL_TEXTUREACCESS_STREAMING, SCREEN_W, SCREEN_H) : nullptr;
        if (!tex_) throw std::runtime_error(std::string("SDL pencere: ") + SDL_GetError());
        SDL_RenderSetLogicalSize(ren_, SCREEN_W, SCREEN_H);
        SDL_ShowCursor(SDL_DISABLE);
        SDL_DisplayMode m;
        if (SDL_GetCurrentDisplayMode(SDL_GetWindowDisplayIndex(win_), &m) == 0 && m.refresh_rate > 0) hz_ = m.refresh_rate;
    }
    ~SdlDisplay() override {
        SDL_DestroyTexture(tex_); SDL_DestroyRenderer(ren_); SDL_DestroyWindow(win_);
        SDL_QuitSubSystem(SDL_INIT_VIDEO);
    }
    uint64_t present(const Canvas& c, uint64_t id) override {
        SDL_UpdateTexture(tex_, nullptr, c.image().px.data(), SCREEN_W * 4);
        SDL_RenderClear(ren_);
        SDL_RenderCopy(ren_, tex_, nullptr, nullptr);
        const uint64_t t = nowNs();
        SDL_RenderPresent(ren_);
        const uint64_t e = nowNs();
        flips_.push_back({id, e});
        return e - t;
    }
    double refreshHz() const override { return hz_; }
    std::string describe() const override { return "SDL penceresi 1024x600"; }
    const char* backend() const override { return "SDL penceresi (PC deneme)"; }
private:
    SDL_Window* win_ = nullptr;
    SDL_Renderer* ren_ = nullptr;
    SDL_Texture* tex_ = nullptr;
    double hz_ = 60;
};

class NullDisplay final : public Display {
public:
    uint64_t present(const Canvas&, uint64_t id) override {      // 60 Hz'lik sanal ekran
        const uint64_t period = 16666667, t = nowNs();
        if (t < next_) sleepNs(next_ - t);
        const uint64_t e = nowNs();
        next_ = (e > next_ + period ? e : next_) + period;
        flips_.push_back({id, e});
        return e - t;
    }
    std::string describe() const override { return "ekransiz (sanal 60 Hz)"; }
    const char* backend() const override { return "ekransiz"; }
private:
    uint64_t next_ = 0;
};
}  // namespace

std::unique_ptr<Display> makeSdlDisplay(bool vsync) { return std::make_unique<SdlDisplay>(vsync); }
std::unique_ptr<Display> makeNullDisplay() { return std::make_unique<NullDisplay>(); }
