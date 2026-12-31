#include "game/bot.h"
#include <cmath>

PadState botPad(const Game& g, float t) {
    PadState s;
    const auto& p = g.player();
    const Enemy* near = nullptr;
    float nd = 1e9f, px = 0, py = 0;
    for (const auto& e : g.enemies()) {
        const float dx = p.x - e.x, dy = p.y - e.y, d = std::max(1.f, std::hypot(dx, dy));
        if (d < nd) { nd = d; near = &e; }
        if (d < 170) { px += dx / d * (170 - d) / 60; py += dy / d * (170 - d) / 60; }   // yakindakilerden uzaklas
    }
    static thread_local std::vector<int> dist;                   // devriye: haritada gezinen hedefe BFS ile yuru
    int gx = int(float(g.world().w) * (.5f + .42f * std::sin(t * .11f))), gy = int(float(g.world().h) * (.5f + .40f * std::cos(t * .17f)));
    g.world().nearestFree(gx, gy);
    g.world().distances(gx, gy, dist);
    const int tx = p.tileX(), ty = p.tileY();
    int best = World::BIG;
    float dx = 0, dy = 0;
    const int nx[4] = {1, -1, 0, 0}, ny[4] = {0, 0, 1, -1};
    for (int i = 0; i < 4; ++i)
        if (!g.world().solid(tx + nx[i], ty + ny[i]) && dist[size_t((ty + ny[i]) * g.world().w + tx + nx[i])] < best) {
            best = dist[size_t((ty + ny[i]) * g.world().w + tx + nx[i])];
            dx = float((tx + nx[i]) * TILE + TILE / 2) - p.x; dy = float((ty + ny[i]) * TILE + TILE / 2) - p.y;
        }
    const float m = std::max(1.f, std::hypot(dx, dy));
    px += dx / m * .8f; py += dy / m * .8f;
    const float n = std::max(1.f, std::hypot(px, py));
    s.lx = px / n; s.ly = py / n;
    if (near && nd < 380) {
        s.rx = (near->x - p.x) / nd; s.ry = (near->y - p.y) / nd;
        s.down[size_t(Btn::A)] = std::fmod(t, .5f) < .25f;       // ayrik basislar: gecikme ornegi uretir
    }
    s.down[size_t(Btn::X)] = nd < 110;
    s.down[size_t(Btn::Y)] = nd < 160 && std::fmod(t, 3.f) < .1f;
    s.down[size_t(Btn::B)] = nd < 60;
    return s;
}
