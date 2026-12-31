#include "metrics/recorder.h"
#include <algorithm>
#include <cmath>

void Recorder::begin(double seconds, double hz) {
    pending_.clear(); rows_.clear(); lat_.clear();
    rows_.reserve(size_t(seconds * (hz + 5)));                   // test sirasinda yeniden ayirma olmasin
    lat_.reserve(4096);
    prevFlip_ = 0; t_ = 0;
    targetMs_ = 1000.0 / hz;
}

void Recorder::onFlip(const FlipEvent& f) {
    while (!pending_.empty() && pending_.front().id < f.frameId) pending_.pop_front();
    if (pending_.empty() || pending_.front().id != f.frameId) return;
    const SubmitInfo s = std::move(pending_.front());
    pending_.pop_front();
    FrameRow r;
    r.stage = s.stage; r.enemies = s.enemies;
    r.workMs = double(s.workNs) / 1e6; r.loadMs = double(s.loadNs) / 1e6; r.drawMs = double(s.drawNs) / 1e6;
    for (uint64_t in : s.inputs) {
        const double ms = (double(f.timeNs) - double(in)) / 1e6;
        if (ms <= 0 || ms > 5000) continue;
        lat_.push_back({ms, s.stage});
        r.latencyMs = std::max(r.latencyMs, ms);
    }
    if (prevFlip_ && f.timeNs > prevFlip_) {
        r.frameMs = double(f.timeNs - prevFlip_) / 1e6;
        t_ += r.frameMs / 1000;
        r.t = t_;
        rows_.push_back(r);
    }
    prevFlip_ = f.timeNs;
}

static double mean(const std::vector<double>& v) {
    double s = 0;
    for (double x : v) s += x;
    return v.empty() ? 0 : s / double(v.size());
}
static double pct(const std::vector<double>& sorted, double p) {
    if (sorted.empty()) return 0;
    const double i = p * double(sorted.size() - 1);
    const size_t a = size_t(i), b = std::min(a + 1, sorted.size() - 1);
    return sorted[a] + (sorted[b] - sorted[a]) * (i - double(a));
}

Stats Recorder::stats(int stage, const std::vector<SysSample>& sys) const {
    Stats s;
    std::vector<double> ft, wk, ld, dr, la;
    double t0 = 1e30, t1 = -1;
    for (const auto& r : rows_) {
        if (stage >= 0 && r.stage != stage) continue;
        if (!ft.empty()) s.jitter += std::fabs(r.frameMs - ft.back());
        ft.push_back(r.frameMs); wk.push_back(r.workMs); ld.push_back(r.loadMs); dr.push_back(r.drawMs);
        t0 = std::min(t0, r.t - r.frameMs / 1000); t1 = std::max(t1, r.t);
        if (r.frameMs <= targetMs_ * 1.5) s.onTimePct += 1;
        if (r.frameMs > targetMs_ * 2.5) ++s.stutters;
    }
    for (const auto& l : lat_) if (stage < 0 || l.stage == stage) la.push_back(l.ms);
    s.frames = int(ft.size());
    if (s.frames) {
        const double n = s.frames;
        s.mean = mean(ft);
        s.seconds = s.mean * n / 1000;
        s.fps = 1000 / s.mean;
        for (double x : ft) s.var += (x - s.mean) * (x - s.mean);
        s.var /= n; s.sd = std::sqrt(s.var);
        if (n > 1) s.jitter /= n - 1;
        s.onTimePct *= 100 / n;
        s.work = mean(wk); s.load = mean(ld); s.draw = mean(dr);
        std::sort(ft.begin(), ft.end()); std::sort(wk.begin(), wk.end());
        s.p50 = pct(ft, .5); s.p95 = pct(ft, .95); s.p99 = pct(ft, .99); s.max = ft.back(); s.workP95 = pct(wk, .95);
        s.fpsMin = 1000 / s.max;
        const size_t worst = std::max<size_t>(1, ft.size() / 100);
        s.fps1Low = 1000 / mean(std::vector<double>(ft.end() - long(worst), ft.end()));
    }
    if (!la.empty()) {
        std::sort(la.begin(), la.end());
        s.inputs = int(la.size()); s.latMean = mean(la); s.latP95 = pct(la, .95); s.latMax = la.back();
    }
    std::vector<double> ct, cg, ru, rg, te, fr;
    for (const auto& x : sys) {
        if (stage >= 0 && (x.t < t0 || x.t > t1)) continue;
        ct.push_back(x.cpuTotal); cg.push_back(x.cpuGame); ru.push_back(x.ramUsedMb); rg.push_back(x.ramGameMb);
        if (x.tempC > 0) te.push_back(x.tempC);
        if (x.freqMhz > 0) fr.push_back(x.freqMhz);
    }
    auto mx = [](const std::vector<double>& v) { return v.empty() ? 0 : *std::max_element(v.begin(), v.end()); };
    s.cpuTotal = mean(ct); s.cpuTotalMax = mx(ct); s.cpuGame = mean(cg);
    s.ramUsed = mean(ru); s.ramUsedMax = mx(ru); s.ramGame = mean(rg);
    if (!te.empty()) { s.tempMean = mean(te); s.tempMax = mx(te); }
    if (!fr.empty()) { s.freqMean = mean(fr); s.freqMin = *std::min_element(fr.begin(), fr.end()); }
    return s;
}
