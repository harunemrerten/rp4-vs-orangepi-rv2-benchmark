#pragma once
#include "gfx/assets.h"
#include <string>
#include <vector>

struct MapLight { float x, y, radius; int kind; };               // dunya pikseli

class World {
public:
    void load(const std::string& base);                          // base + ".map" / ".png"
    int w = 0, h = 0, startX = 0, startY = 0;
    std::vector<MapLight> lights;

    bool solid(int x, int y) const { return x < 0 || y < 0 || x >= w || y >= h || solid_[size_t(y * w + x)]; }
    bool boxBlocked(float x0, float y0, float x1, float y1) const;
    void drawBase(Canvas& c, int camX, int camY) const { drawLayer(c, base_, camX, camY, true); }
    void drawOver(Canvas& c, int camX, int camY) const { drawLayer(c, over_, camX, camY, false); }
    const Image& minimap() const { return mini_; }               // kare basina MINI piksel
    static constexpr int MINI = 4;

    // Hedeften geriye BFS: dist[hucre] = hedefe adim sayisi (ulasilamazsa BIG)
    static constexpr int BIG = 1 << 20;
    void distances(int tx, int ty, std::vector<int>& dist) const;
    void nearestFree(int& x, int& y) const;                      // duvara denk gelen hedefi en yakin zemine cek
    bool lineOfSight(int x0, int y0, int x1, int y1) const;

private:
    void drawLayer(Canvas& c, const std::vector<int>& layer, int camX, int camY, bool opaque) const;
    Image atlas_, mini_;
    std::vector<int> base_, over_;
    std::vector<uint8_t> solid_;
};
