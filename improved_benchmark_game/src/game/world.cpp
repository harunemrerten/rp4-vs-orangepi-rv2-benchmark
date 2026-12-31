#include "game/world.h"
#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <stdexcept>

void World::load(const std::string& path) {
    const Image raw = Image::load(path + ".png");
    std::ifstream f(path + ".map");
    size_t nl = 0;
    if (!(f >> w >> h >> startX >> startY >> nl)) throw std::runtime_error("Harita okunamadi: " + path);
    lights.resize(nl);
    for (auto& l : lights) { f >> l.x >> l.y >> l.radius >> l.kind; l.x *= 3; l.y *= 3; l.radius *= 3; }
    const size_t n = size_t(w) * size_t(h);
    base_.resize(n); over_.resize(n); solid_.resize(n);
    for (int& v : base_) f >> v;
    for (int& v : over_) f >> v;
    for (auto& s : solid_) { int v; f >> v; s = uint8_t(v); }
    if (!f) throw std::runtime_error("Harita eksik: " + path);
    atlas_ = raw.scaled(3);

    mini_ = Image(w * MINI, h * MINI);                           // her 4x4 kaynak pikselin ortalamasi
    for (int y = 0; y < h * MINI; ++y)
        for (int x = 0; x < w * MINI; ++x) {
            uint32_t sum[3]{};
            for (int k = 0; k < 16; ++k) {
                uint32_t p = 0xFF000000u;
                const size_t cell = size_t(y / MINI * w + x / MINI);
                for (int id : {base_[cell], over_[cell]}) {
                    if (id < 0) continue;
                    const uint32_t s = raw.row(id / 16 * 16 + y % MINI * 4 + k / 4)[id % 16 * 16 + x % MINI * 4 + k % 4];
                    if (s >> 24 > 127) p = s;
                }
                for (int c = 0; c < 3; ++c) sum[c] += p >> (8 * c) & 255u;
            }
            mini_.row(y)[x] = 0xFF000000u | sum[2] / 16 << 16 | sum[1] / 16 << 8 | sum[0] / 16;
        }
}

void World::drawLayer(Canvas& c, const std::vector<int>& layer, int camX, int camY, bool opaque) const {
    const int x0 = std::max(0, camX / TILE), x1 = std::min(w - 1, (camX + c.w() - 1) / TILE);
    const int y0 = std::max(0, camY / TILE), y1 = std::min(h - 1, (camY + c.h() - 1) / TILE);
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x) {
            const int id = layer[size_t(y * w + x)];
            if (id < 0) continue;
            const Rect r{id % 16 * TILE, id / 16 * TILE, TILE, TILE};
            if (opaque) c.copy(atlas_, r, x * TILE - camX, y * TILE - camY);
            else c.blend(atlas_, r, x * TILE - camX, y * TILE - camY);
        }
}

bool World::boxBlocked(float x0, float y0, float x1, float y1) const {
    const auto t = [](float v) { return v < 0 ? -1 : int(v) / TILE; };
    for (int y = t(y0); y <= t(y1); ++y)
        for (int x = t(x0); x <= t(x1); ++x) if (solid(x, y)) return true;
    return false;
}

void World::distances(int tx, int ty, std::vector<int>& d) const {
    d.assign(size_t(w * h), BIG);
    if (solid(tx, ty)) return;
    static thread_local std::vector<int> q;
    q.clear();
    q.push_back(ty * w + tx);
    d[size_t(q[0])] = 0;
    for (size_t i = 0; i < q.size(); ++i) {
        const int c = q[i], x = c % w, y = c / w, nd = d[size_t(c)] + 1;
        const int nx[4] = {x + 1, x - 1, x, x}, ny[4] = {y, y, y + 1, y - 1};
        for (int k = 0; k < 4; ++k) {
            const size_t e = size_t(ny[k] * w + nx[k]);
            if (!solid(nx[k], ny[k]) && d[e] > nd) { d[e] = nd; q.push_back(int(e)); }
        }
    }
}

void World::nearestFree(int& x, int& y) const {
    x = std::clamp(x, 0, w - 1);
    y = std::clamp(y, 0, h - 1);
    for (int r = 0; r < std::max(w, h); ++r)
        for (int j = -r; j <= r; ++j)
            for (int i = -r; i <= r; ++i)
                if (std::max(std::abs(i), std::abs(j)) == r && !solid(x + i, y + j)) { x += i; y += j; return; }
}

bool World::lineOfSight(int x0, int y0, int x1, int y1) const {
    const int n = std::max(std::abs(x1 - x0), std::abs(y1 - y0)) * 2;
    for (int i = 1; i < n; ++i) {
        const float t = float(i) / float(n);
        if (solid(int(float(x0) + float(x1 - x0) * t + .5f), int(float(y0) + float(y1 - y0) * t + .5f))) return false;
    }
    return true;
}
