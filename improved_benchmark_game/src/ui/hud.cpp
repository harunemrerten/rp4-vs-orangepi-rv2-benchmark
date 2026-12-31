#include "ui/hud.h"
#include <algorithm>
#include <cmath>
#include <cstring>

static constexpr uint32_t CREAM = rgb(255, 243, 214), INK = rgb(74, 46, 38);

void drawPanel(Canvas& c, const Assets& a, int x, int y, int w, int h, bool dark) {
    c.nineSlice(dark ? a.panelDark : a.panel, 24, x, y, w, h);
}

void drawButtonBadge(Canvas& c, const Assets& a, int cx, int cy, const char* l) {
    const uint32_t col = l[1] ? rgb(92, 84, 98) : *l == 'A' ? rgb(86, 168, 62) : *l == 'B' ? rgb(206, 62, 58) : *l == 'X' ? rgb(58, 116, 204) : *l == 'Y' ? rgb(222, 164, 34) : rgb(92, 84, 98);
    const int half = strlen(l) > 1 ? a.small.width(l) / 2 + 8 : 12;
    for (int y = -12; y <= 12; ++y) {                            // yuvarlak uclu rozet
        const int dx = int(std::sqrt(float(156 - y * y)));
        c.fill(cx - half + 12 - dx, cy + y, 2 * (half - 12 + dx), 1, y > 8 ? rgb(int(col >> 16 & 255) * 3 / 4, int(col >> 8 & 255) * 3 / 4, int(col & 255) * 3 / 4) : col);
    }
    a.small.draw(c, l, cx, cy - a.small.lineHeight() / 2, rgb(255, 255, 255), Font::Center);
}

static void skillBar(Canvas& c, const Assets& a, const Player& p) {
    static const char* key[] = {"A", "X", "B", "Y"};
    const int x0 = 512 - 2 * 66 + 5, y = 524;
    for (int i = 0; i < 4; ++i) {
        const int x = x0 + i * 66;
        c.fill(x, y, 56, 56, rgba(48, 30, 40, 200));
        c.frame(x, y, 56, 56, 3, rgb(176, 124, 86));
        c.blend(a.fx[size_t(FxIcon + i)], x + 4, y + 4);
        const float k = p.cd[i] / Player::CD[i];
        if (k > 0 && i > 0) {
            const int h = int(50 * k);
            c.fill(x + 3, y + 3 + 50 - h, 50, h, rgba(20, 14, 26, 190));
            if (p.cd[i] > .5f) a.medium.draw(c, std::to_string(int(std::ceil(p.cd[i]))), x + 28, y + 14, CREAM, Font::Center);
        }
        drawButtonBadge(c, a, x + 50, y + 52, key[i]);
    }
}

static void minimap(Canvas& c, const Assets& a, const Game& g) {
    const Image& m = g.world().minimap();
    const int x = c.w() - m.w - 16, y = 16, S = World::MINI;
    c.fill(x - 6, y - 6, m.w + 12, m.h + 12, rgb(74, 46, 38));
    c.fill(x - 4, y - 4, m.w + 8, m.h + 8, rgb(196, 142, 96));
    c.fill(x - 1, y - 1, m.w + 2, m.h + 2, rgb(74, 46, 38));
    c.copy(m, {0, 0, m.w, m.h}, x, y);
    c.frame(x + g.camX() * S / TILE, y + g.camY() * S / TILE, 1024 * S / TILE, 600 * S / TILE, 1, rgba(255, 255, 255, 150));
    auto dot = [&](float wx, float wy, int r, uint32_t col) {
        const int px = x + int(wx * S / TILE), py = y + int(wy * S / TILE);
        c.fill(px - r - 1, py - r - 1, 2 * r + 3, 2 * r + 3, rgb(40, 22, 30));
        c.fill(px - r, py - r, 2 * r + 1, 2 * r + 1, col);
    };
    for (const auto& k : g.pickups()) if (k.kind == SprPotion) dot(k.x, k.y, 1, rgb(120, 255, 140));
    for (const auto& e : g.enemies()) dot(e.x, e.y, 1, e.frozen > 0 ? rgb(120, 210, 255) : rgb(255, 70, 60));
    dot(g.player().x, g.player().y, 2, rgb(255, 255, 255));
    (void)a;
}

void drawHud(Canvas& c, const Assets& a, const Game& g, const HudInfo& h) {
    const Player& p = g.player();
    if (p.hurt > 0) c.frame(0, 0, c.w(), c.h(), 14, rgba(220, 40, 50, 120));
    for (int i = 0; i < Player::MAX_HP; ++i) c.blend(a.fx[i < p.hp ? FxHeart : FxHeartEmpty], 12 + i * 34, 12);
    a.medium.draw(c, "Skor " + std::to_string(g.score), 16, 48, CREAM);
    if (g.combo > 1) a.small.draw(c, "x" + std::to_string(std::min(g.combo, 5)) + " seri!", 16, 76, rgb(255, 180, 70));

    // Ust orta: baslik + uc asamali ilerleme cubugu
    const int bw = 300, bx = 512 - bw / 2, by = 40;
    a.small.draw(c, h.title, 512, 12, CREAM, Font::Center);
    c.fill(bx - 3, by - 3, bw + 6, 16, rgba(40, 22, 30, 220));
    const double k = std::min(1.0, h.elapsed / h.total);
    static const uint32_t col[] = {rgb(120, 200, 96), rgb(238, 186, 70), rgb(230, 92, 70)};
    c.fill(bx, by, int(bw * k), 10, col[h.stage]);
    for (int i = 1; i < 3; ++i) c.fill(bx + bw * i / 3 - 1, by - 3, 2, 16, rgba(255, 243, 214, 180));
    const int left = int(std::ceil(h.total - h.elapsed));
    a.small.draw(c, std::to_string(std::max(0, left)) + " sn", bx + bw + 12, by - 6, CREAM);

    minimap(c, a, g);
    skillBar(c, a, p);
    if (h.showPerf) {
        char b[96];
        c.fill(10, 484, 218, 104, rgba(30, 18, 30, 180));
        snprintf(b, sizeof b, "FPS %.0f   iş %.1f ms", h.fps, h.workMs);
        a.small.draw(c, b, 20, 490, rgb(255, 236, 120));
        snprintf(b, sizeof b, "CPU %%%.0f (oyun %%%.0f)", h.sys.cpuTotal, h.sys.cpuGame);
        a.small.draw(c, b, 20, 513, CREAM);
        snprintf(b, sizeof b, "RAM %.0f MB", h.sys.ramUsedMb);
        a.small.draw(c, b, 20, 536, CREAM);
        if (h.sys.tempC > 0) snprintf(b, sizeof b, "Sıcaklık %.0f °C", h.sys.tempC); else snprintf(b, sizeof b, "Sıcaklık okunamadı");
        a.small.draw(c, b, 20, 559, CREAM);
    }
    if (p.dead > 0) {
        c.fill(0, 250, c.w(), 90, rgba(30, 16, 30, 170));
        a.large.draw(c, "Yeniden canlanıyorsun...", 512, 268, CREAM, Font::Center);
    }
}

void drawDialog(Canvas& c, const Assets& a, const std::string& title, const std::vector<std::string>& lines, const std::vector<std::pair<const char*, std::string>>& buttons) {
    c.fill(0, 0, c.w(), c.h(), rgba(24, 14, 28, 150));
    const int w = 640, h = 170 + int(lines.size()) * 30, x = 512 - w / 2, y = 300 - h / 2;
    drawPanel(c, a, x, y, w, h);
    a.large.draw(c, title, 512, y + 26, INK, Font::Center, false);
    for (size_t i = 0; i < lines.size(); ++i) a.medium.draw(c, lines[i], 512, y + 84 + int(i) * 30, INK, Font::Center, false);
    int total = 0;
    for (const auto& b : buttons) total += 44 + a.medium.width(b.second) + 36;
    int bx = 512 - (total - 36) / 2;
    for (const auto& b : buttons) {
        const int half = strlen(b.first) > 1 ? a.small.width(b.first) / 2 + 8 : 12;
        drawButtonBadge(c, a, bx + half, y + h - 44, b.first);
        a.medium.draw(c, b.second, bx + 2 * half + 8, y + h - 44 - a.medium.lineHeight() / 2, INK, Font::Left, false);
        bx += 44 + a.medium.width(b.second) + 36;
    }
}
