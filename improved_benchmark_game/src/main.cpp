// Testbench: RPi4 (ARM) ile Orange Pi RV2 (RISC-V) karsilastirma oyunu.
#include "app.h"
#include <SDL.h>
#include <SDL_image.h>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <unistd.h>

static volatile int gStop = 0;

static const char* const kHelp =
    "Kullanim: testbench [secenekler]\n"
    "  --ekran kms|sdl|yok   cikis (varsayilan: masaustu varsa sdl, yoksa kms)\n"
    "  --ayar DOSYA          ayar dosyasi (varsayilan: config/testbench.cfg)\n"
    "  --sure SN             test suresini gecersiz kil\n"
    "  --bot                 testleri insansiz oynat ve cik\n"
    "  --mod normal|oyuncu   --bot icin: kayitsiz ya da kayitli\n"
    "  --test cpu|ram|grafik --bot icin: tek test (varsayilan: ucu de)\n"
    "  --goruntu KLASOR N    her N karede bir ekran goruntusu kaydet\n"
    "PC tuslari: WASD/oklar yuru, J/Enter=A, K=B, U=X, I=Y, P=Start, Esc=Back\n";

int main(int argc, char** argv) {
    Config cfg;
    Options opt;
    std::string out, cfgPath = "config/testbench.cfg";
    int seconds = 0;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto next = [&]() -> std::string {
            if (++i >= argc) { fprintf(stderr, "%s icin deger gerekli\n", a.c_str()); exit(2); }
            return argv[i];
        };
        if (a == "--ekran") out = next();
        else if (a == "--ayar") cfgPath = next();
        else if (a == "--sure") seconds = atoi(next().c_str());
        else if (a == "--bot") opt.bot = true;
        else if (a == "--mod") opt.playerMode = next() == "oyuncu";
        else if (a == "--test") { const std::string t = next(); opt.tests = {t == "cpu" ? TestKind::Cpu : t == "ram" ? TestKind::Ram : TestKind::Graphics}; }
        else if (a == "--goruntu") { opt.shotDir = next(); opt.shotEvery = atoi(next().c_str()); }
        else { fputs(kHelp, stderr); return a == "--help" ? 0 : 2; }
    }
    cfg.load(cfgPath);
    if (seconds >= 6) cfg.testSeconds = seconds;
    if (out.empty()) out = getenv("DISPLAY") || getenv("WAYLAND_DISPLAY") ? "sdl" : "kms";

    struct sigaction sa{};
    sa.sa_handler = [](int) { gStop = 1; };
    sigaction(SIGINT, &sa, nullptr);
    sigaction(SIGTERM, &sa, nullptr);
    signal(SIGPIPE, SIG_IGN);

    int rc = 1;
    try {
        SDL_SetHint(SDL_HINT_NO_SIGNAL_HANDLERS, "1");
        if (SDL_Init(0) < 0) throw std::runtime_error(SDL_GetError());
        std::unique_ptr<Display> disp = out == "kms" ? makeKmsDisplay() : out == "sdl" ? makeSdlDisplay(true) : makeNullDisplay();
        Assets assets;
        assets.load("assets");
        Audio audio;
        audio.start("assets", cfg.audioDevice == "auto" && out == "sdl" ? "default" : cfg.audioDevice, cfg.musicVolume, cfg.sfxVolume);
        Input input(out == "sdl");
        App app(cfg, opt, *disp, input, audio, assets, out == "kms");
        rc = app.run(gStop);
    } catch (const std::exception& e) {
        logMsg("HATA: %s", e.what());
    }
    IMG_Quit();
    SDL_Quit();
    return rc;
}
