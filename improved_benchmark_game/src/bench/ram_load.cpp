// RAM yuku: onbellege sigmayan dizilerde STREAM tarzi kopyalama + triad (bant genisligi) ve
// tek dongulu rastgele isaretci takibi (gecikme). Tek is parcacigi.
// CMake bu dosyayi -fno-tree-loop-distribute-patterns ile derler: dongu libc memcpy'sine donusmesin,
// iki kartta da ayni C++ dongusu olculsun.
#include "bench/workload.h"
#include "core/clock.h"
#include "core/rng.h"
#include <algorithm>
#include <numeric>

namespace {
class RamLoad final : public Workload {
public:
    explicit RamLoad(const Config& c) : cfg_(c), n_(size_t(c.ramArrayMb) * 1024 * 1024 / sizeof(double)), a_(n_, 1.0), b_(n_, 2.0), c_(n_, 0.0), next_(8u << 20) {
        std::iota(next_.begin(), next_.end(), 0u);               // Sattolo: 32 MB'lik tek dev dongu
        Rng r(490);
        for (size_t i = next_.size() - 1; i > 0; --i) std::swap(next_[i], next_[r.next() % uint32_t(i)]);
    }
    void step(int stage) override {
        const size_t s = size_t(stage);
        // Trafik STREAM usulu sayilir: kopya 16 B, triad 24 B / eleman. Trafigin yarisi kopya yarisi triad.
        const size_t traffic = size_t(cfg_.ramSweepMb[s]) * 1024 * 1024 / 2;
        const uint64_t t0 = nowNs();
        sweep(traffic / 16, [&](size_t i, size_t e) { for (; i < e; ++i) b_[i] = a_[i]; });
        const uint64_t t1 = nowNs();
        sweep(traffic / 24, [&](size_t i, size_t e) { for (; i < e; ++i) c_[i] = a_[i] + 3.0 * b_[i]; });
        const uint64_t t2 = nowNs();
        const int reads = cfg_.ramRandomReads[s];
        uint32_t p = pos_;
        for (int i = 0; i < reads; ++i) p = next_[p];
        pos_ = p;
        const uint64_t t3 = nowNs();
        copy_[s].add(traffic, t1 - t0); triad_[s].add(traffic, t2 - t1); rnd_[s].add(size_t(reads), t3 - t2);
    }
    void resetStats() override { copy_ = {}; triad_ = {}; rnd_ = {}; }
    std::vector<LoadMetric> metrics() const override {
        auto mk = [](const char* k, const char* l, const char* u, const std::array<Acc, STAGES>& a, bool rate) {
            LoadMetric m{k, l, u, {}, 0, rate ? 0 : 1};
            Acc t;
            auto val = [&](const Acc& x) { return !x.units || !x.ns ? 0.0 : rate ? double(x.units) / 1e6 / (double(x.ns) / 1e9) : double(x.ns) / double(x.units); };
            for (size_t i = 0; i < STAGES; ++i) { m.stage[i] = val(a[i]); t.units += a[i].units; t.ns += a[i].ns; }
            m.total = val(t);
            return m;
        };
        return {mk("ram_kopyalama_mb_sn", "Bellek kopyalama", "MB/sn", copy_, true),
                mk("ram_triad_mb_sn", "Bellek triad", "MB/sn", triad_, true),
                mk("ram_gecikme_ns", "Rastgele erişim", "ns", rnd_, false)};
    }
    std::string note() const override {
        return "3 x " + std::to_string(cfg_.ramArrayMb) + " MB dizi + 32 MB rastgele erişim tablosu, tek iş parçacığı";
    }
private:
    struct Acc { uint64_t units = 0, ns = 0; void add(size_t u, uint64_t t) { units += u; ns += t; } };
    template <class F> void sweep(size_t count, F f) {           // diziyi kaldigi yerden, basa sararak tarar
        while (count) {
            const size_t k = std::min(count, n_ - cur_);
            f(cur_, cur_ + k);
            cur_ = (cur_ + k) % n_;
            count -= k;
        }
    }
    const Config& cfg_;
    size_t n_, cur_ = 0;
    std::vector<double> a_, b_, c_;
    std::vector<uint32_t> next_;
    uint32_t pos_ = 0;
    std::array<Acc, STAGES> copy_{}, triad_{}, rnd_{};
};
}  // namespace

std::unique_ptr<Workload> makeRamLoad(const Config& c) { return std::make_unique<RamLoad>(c); }
