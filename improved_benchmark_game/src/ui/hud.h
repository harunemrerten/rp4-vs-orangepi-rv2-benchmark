#pragma once
#include "game/game.h"
#include "metrics/sys_sampler.h"

struct HudInfo {
    std::string title;                                           // "Oyuncu 3" ya da "CPU TESTİ"
    double elapsed = 0, total = 90;
    int stage = 0;
    bool showPerf = false;                                       // yalnizca normal testte: oyuncular FPS gorup yonlenmesin
    double fps = 0, workMs = 0;
    SysSample sys;
};
void drawHud(Canvas& c, const Assets& a, const Game& g, const HudInfo& h);
void drawButtonBadge(Canvas& c, const Assets& a, int cx, int cy, const char* letter);   // F310 renkleriyle A/B/X/Y
void drawPanel(Canvas& c, const Assets& a, int x, int y, int w, int h, bool dark = false);
void drawDialog(Canvas& c, const Assets& a, const std::string& title, const std::vector<std::string>& lines,
                const std::vector<std::pair<const char*, std::string>>& buttons);
