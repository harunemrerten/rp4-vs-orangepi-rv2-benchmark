// CPU yuku: her "is" oyunlarda gercekten gorulen uc parcadan olusur:
//   1) A* yol bulma (tamsayi + dallanma)   2) cok cisimli fizik (float + sqrt)   3) siralama + ozet (tamsayi)
// Veri L1/L2'ye sigar; bellek hizi bu testi etkilemesin diye.
#include "bench/thread_pool.h"
#include "bench/workload.h"
#include "core/clock.h"
#include "core/rng.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace {
uint32_t pathJob(uint32_t seed) {
    constexpr int N = 32;
    uint8_t wall[N * N];
    uint16_t cost[N * N];
    Rng r(seed);
    for (int i = 0; i < N * N; ++i) { wall[i] = r.next() % 100 < 26; cost[i] = 0xFFFF; }
    wall[0] = wall[N * N - 1] = 0;
    struct Node { uint32_t key; bool operator<(const Node& o) const { return key > o.key; } };   // key = f<<16 | hucre
    Node heap[N * N * 4];
    int n = 0;
    uint32_t visited = 0;
    auto push = [&](int cell, int g) {
        const int h = (N - 1 - cell % N) + (N - 1 - cell / N);
        if (n < N * N * 4) { heap[n++] = {uint32_t(g + h) << 16 | uint32_t(cell)}; std::push_heap(heap, heap + n); }
    };
    cost[0] = 0;
    push(0, 0);
    while (n) {
        std::pop_heap(heap, heap + n);
        const int c = int(heap[--n].key & 0xFFFF);
        ++visited;
        if (c == N * N - 1) break;
        const int x = c % N, y = c / N, g = cost[c] + 1;
        const int nb[4] = {x + 1 < N ? c + 1 : -1, x ? c - 1 : -1, y + 1 < N ? c + N : -1, y ? c - N : -1};
        for (int k : nb) if (k >= 0 && !wall[k] && g < cost[k]) { cost[k] = uint16_t(g); push(k, g); }
    }
    return visited * 31u + cost[N * N - 1];
}

float physicsJob(uint32_t seed) {
    constexpr int N = 64;
    float x[N], y[N], vx[N], vy[N];
    Rng r(seed);
    for (int i = 0; i < N; ++i) { x[i] = r.unit() * 100; y[i] = r.unit() * 100; vx[i] = vy[i] = 0; }
    for (int step = 0; step < 3; ++step) {
        for (int i = 0; i < N; ++i) {
            float ax = 0, ay = 0;
            for (int j = 0; j < N; ++j) {
                const float dx = x[j] - x[i], dy = y[j] - y[i], d2 = dx * dx + dy * dy + 0.5f;
                const float inv = 1.f / (d2 * std::sqrt(d2));
                ax += dx * inv; ay += dy * inv;
            }
            vx[i] += ax * .016f; vy[i] += ay * .016f;
        }
        for (int i = 0; i < N; ++i) { x[i] += vx[i]; y[i] += vy[i]; }
    }
    return x[0] + y[N - 1];
}

uint32_t sortJob(uint32_t seed) {
    uint32_t v[1024], h = 2166136261u;
    Rng r(seed);
    for (auto& e : v) e = r.next();
    std::sort(std::begin(v), std::end(v));
    for (uint32_t e : v) h = (h ^ e) * 16777619u;
    return h;
}

class CpuLoad final : public Workload {
public:
    explicit CpuLoad(const Config& c) : cfg_(c), pool_(c.cpuThreads ? c.cpuThreads : int(std::max(1u, std::thread::hardware_concurrency()))) {}
    void step(int stage) override {
        const int jobs = cfg_.cpuJobs[size_t(stage)];
        std::atomic<uint32_t> sum{0};
        const uint64_t t = nowNs();
        pool_.run(jobs, [&](int i) {
            const uint32_t seed = uint32_t(i) + 1;               // her karede ayni isler -> ayni dogrulama toplami
            volatile float sink = physicsJob(seed);
            (void)sink;
            sum += pathJob(seed) ^ sortJob(seed);
        });
        ns_[size_t(stage)] += nowNs() - t;
        done_[size_t(stage)] += uint64_t(jobs);
        check_[size_t(stage)] = sum;
    }
    void resetStats() override { ns_ = {}; done_ = {}; }
    std::vector<LoadMetric> metrics() const override {
        LoadMetric rate{"cpu_is_hizi", "CPU iş hızı", "iş/sn", {}, 0, 0}, per{"cpu_is_basina_us", "İş başına süre", "µs", {}, 0, 1};
        uint64_t n = 0, t = 0;
        for (size_t s = 0; s < STAGES; ++s) {
            if (done_[s]) { rate.stage[s] = double(done_[s]) / (double(ns_[s]) / 1e9); per.stage[s] = double(ns_[s]) / 1e3 / double(done_[s]); }
            n += done_[s]; t += ns_[s];
        }
        if (n) { rate.total = double(n) / (double(t) / 1e9); per.total = double(t) / 1e3 / double(n); }
        return {rate, per};
    }
    std::string note() const override {
        char b[160];
        snprintf(b, sizeof b, "%d iş parçacığı; doğrulama toplamı %08x/%08x/%08x (iki kartta aynı olmalı)", pool_.size(), check_[0], check_[1], check_[2]);
        return b;
    }
private:
    const Config& cfg_;
    ThreadPool pool_;
    std::array<uint64_t, STAGES> ns_{}, done_{};
    std::array<uint32_t, STAGES> check_{};
};
}  // namespace

std::unique_ptr<Workload> makeCpuLoad(const Config& c) { return std::make_unique<CpuLoad>(c); }
