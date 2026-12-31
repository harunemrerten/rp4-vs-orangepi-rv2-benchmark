// Grafik yuku: binlerce alfa/toplamali karisimli parcacik + tam ekran dinamik gece isiklandirmasi.
#include "bench/workload.h"
#include "core/clock.h"
#include "core/rng.h"
#include <algorithm>
#include <cmath>

namespace {
Image glow(int size, int r, int g, int b, float power, float strength, bool additive) {
    Image im(size, size);
    const float c = float(size - 1) / 2;
    for (int y = 0; y < size; ++y)
        for (int x = 0; x < size; ++x) {
            const float d = std::hypot(float(x) - c, float(y) - c) / (c + .5f);
            const float a = d >= 1 ? 0 : std::pow(1 - d, power) * strength;
            const auto ch = [&](int v) { return uint32_t(float(v) * a); };
            im.row(y)[x] = uint32_t(additive ? 0 : 255 * a) << 24 | ch(r) << 16 | ch(g) << 8 | ch(b);
        }
    return im;
}

class GraphicsLoad final : public Workload {
public:
    explicit GraphicsLoad(const Config& c) : cfg_(c) {
        kinds_ = {{glow(12, 235, 240, 255, 1.2f, .34f, false), false},   // kar
                  {glow(24, 255, 214, 110, 3.8f, .34f, true), true},     // ates bocegi
                  {glow(18, 255, 128, 48, 2.8f, .34f, true), true},      // koz
                  {glow(32, 120, 150, 230, 2.2f, .05f, false), false}};  // sis
        Rng r(77);
        const int n = *std::max_element(cfg_.gfxParticles.begin(), cfg_.gfxParticles.end());
        for (int i = 0; i < n; ++i) {
            const int k = i % 8;
            const uint8_t kind = k < 4 ? 0 : k == 4 ? 1 : k == 5 ? 2 : 3;
            const float depth = r.range(.6f, 1.3f);
            const float vy = kind == 0 ? r.range(40.f, 90.f) : kind == 2 ? r.range(-70.f, -30.f) : r.range(-8.f, 8.f);
            p_.push_back({r.range(0.f, W), r.range(0.f, H), r.range(-18.f, 18.f), vy, r.range(0.f, 6.28f), depth, kind});
        }
    }
    void draw(Canvas& c, int stage, float camX, float camY, const std::vector<Light>& lights) override {
        const size_t s = size_t(stage);
        const uint64_t t0 = nowNs(), px0 = c.pixels, sp0 = c.sprites;
        lighting(c, lights);
        time_ += 1.f / 60;
        const size_t n = size_t(cfg_.gfxParticles[s]);
        for (size_t i = 0; i < n; ++i) {
            P& p = p_[i];
            p.x += (p.vx + 14 * std::sin(time_ * 1.3f + p.phase)) / 60;
            p.y += p.vy / 60;
            const Kind& k = kinds_[p.kind];
            const int x = int(wrap(p.x - camX * p.depth, W)) - 32, y = int(wrap(p.y - camY * p.depth, H)) - 32;
            if (k.additive) c.add(k.img, x, y); else c.blend(k.img, x, y);
        }
        ns_[s] += nowNs() - t0;
        px_[s] += c.pixels - px0 + uint64_t(c.w()) * uint64_t(c.h());
        sp_[s] += c.sprites - sp0;
        ++fr_[s];
    }
    void resetStats() override { ns_ = {}; px_ = {}; sp_ = {}; fr_ = {}; }
    std::vector<LoadMetric> metrics() const override {
        LoadMetric fill{"grafik_mpiksel_sn", "Piksel doldurma hızı", "Mpiksel/sn", {}, 0, 0}, spr{"grafik_sprite_kare", "Kare başına sprite", "adet", {}, 0, 0},
            ms{"grafik_efekt_ms", "Efekt çizim süresi", "ms/kare", {}, 0, 2};
        uint64_t n = 0, p = 0, q = 0, f = 0;
        for (size_t s = 0; s < STAGES; ++s) {
            if (fr_[s]) {
                fill.stage[s] = double(px_[s]) * 1e3 / double(ns_[s]);
                spr.stage[s] = double(sp_[s]) / double(fr_[s]);
                ms.stage[s] = double(ns_[s]) / 1e6 / double(fr_[s]);
            }
            n += ns_[s]; p += px_[s]; q += sp_[s]; f += fr_[s];
        }
        if (f) { fill.total = double(p) * 1e3 / double(n); spr.total = double(q) / double(f); ms.total = double(n) / 1e6 / double(f); }
        return {fill, spr, ms};
    }
    std::string note() const override { return "CPU üzerinde yazılımsal çizim (iki kartta aynı kod, GPU kullanılmaz), tek iş parçacığı"; }

private:
    static constexpr float W = 1024 + 64, H = 600 + 64;          // kenarda 32 px pay
    static float wrap(float v, float m) { v = std::fmod(v, m); return v < 0 ? v + m : v; }

    // 1/8 cozunurlukte isik haritasi hesaplanir, ekrana cift dogrusal buyutulerek carpilir.
    void lighting(Canvas& c, const std::vector<Light>& lights) {
        const int gw = c.w() / 8 + 1, gh = c.h() / 8 + 1;
        map_.assign(size_t(gw * gh), {74, 84, 138});             // ay isigi
        for (const auto& l : lights) {
            const float flick = l.kind ? 1.f : 1.f + .05f * std::sin(time_ * 9 + l.x);
            const float R = l.radius * flick, r2 = R * R;
            const int x0 = std::max(0, int((l.x - R) / 8)), x1 = std::min(gw - 1, int((l.x + R) / 8) + 1);
            const int y0 = std::max(0, int((l.y - R) / 8)), y1 = std::min(gh - 1, int((l.y + R) / 8) + 1);
            for (int y = y0; y <= y1; ++y)
                for (int x = x0; x <= x1; ++x) {
                    const float dx = float(x * 8) - l.x, dy = float(y * 8) - l.y, d2 = dx * dx + dy * dy;
                    if (d2 >= r2) continue;
                    const float a = 1 - d2 / r2, k = a * a;
                    auto& m = map_[size_t(y * gw + x)];
                    m.r += int((l.kind ? 50 : 210) * k); m.g += int((l.kind ? 110 : 160) * k); m.b += int((l.kind ? 160 : 70) * k);
                }
        }
        for (auto& m : map_) { m.r = std::min(m.r, 255); m.g = std::min(m.g, 255); m.b = std::min(m.b, 255); }
        for (int y = 0; y < c.h(); ++y) {
            uint32_t* d = c.row(y);
            const int fy = y & 7;
            const L* a = &map_[size_t(y / 8 * gw)];
            const L* b = a + gw;
            for (int gx = 0; gx + 1 < gw; ++gx) {
                const int r0 = a[gx].r * (8 - fy) + b[gx].r * fy, r1 = a[gx + 1].r * (8 - fy) + b[gx + 1].r * fy;
                const int g0 = a[gx].g * (8 - fy) + b[gx].g * fy, g1 = a[gx + 1].g * (8 - fy) + b[gx + 1].g * fy;
                const int b0 = a[gx].b * (8 - fy) + b[gx].b * fy, b1 = a[gx + 1].b * (8 - fy) + b[gx + 1].b * fy;
                for (int i = 0; i < 8; ++i) {
                    const uint32_t p = d[gx * 8 + i];
                    const uint32_t r = (p >> 16 & 255u) * uint32_t(r0 * (8 - i) + r1 * i) >> 14;
                    const uint32_t g = (p >> 8 & 255u) * uint32_t(g0 * (8 - i) + g1 * i) >> 14;
                    const uint32_t bl = (p & 255u) * uint32_t(b0 * (8 - i) + b1 * i) >> 14;
                    d[gx * 8 + i] = 0xFF000000u | r << 16 | g << 8 | bl;
                }
            }
        }
    }

    struct Kind { Image img; bool additive; };
    struct P { float x, y, vx, vy, phase, depth; uint8_t kind; };
    struct L { int r, g, b; };
    const Config& cfg_;
    std::vector<Kind> kinds_;
    std::vector<P> p_;
    std::vector<L> map_;
    float time_ = 0;
    std::array<uint64_t, STAGES> ns_{}, px_{}, sp_{}, fr_{};
};
}  // namespace

std::unique_ptr<Workload> makeGraphicsLoad(const Config& c) { return std::make_unique<GraphicsLoad>(c); }
