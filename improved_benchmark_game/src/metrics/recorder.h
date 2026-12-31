#pragma once
#include "bench/workload.h"
#include "metrics/sys_sampler.h"
#include "platform/display.h"
#include <deque>

struct FrameRow {
    double t = 0;                                                // sn, olculen sure icinde
    double frameMs = 0;                                          // ardisik iki karenin ekrana cikis araligi
    double workMs = 0, loadMs = 0, drawMs = 0;                   // is = beklemeler haric toplam
    double latencyMs = -1;                                       // bu karede ekrana yansiyan en eski girdi
    int stage = 0, enemies = 0;
};

// Bir bolumun (genel ya da tek asama) hazir istatistikleri. Raporlar ve CSV yalnizca bunu kullanir.
struct Stats {
    int frames = 0;
    double seconds = 0, fps = 0, fps1Low = 0, fpsMin = 0;
    double mean = 0, var = 0, sd = 0, p50 = 0, p95 = 0, p99 = 0, max = 0, jitter = 0;
    double onTimePct = 0;                                        // hedef sureyi en cok %50 asan kareler
    int stutters = 0;                                            // hedefin 2.5 katindan uzun kareler
    double work = 0, workP95 = 0, load = 0, draw = 0;
    int inputs = 0;
    double latMean = 0, latP95 = 0, latMax = 0;
    double cpuTotal = 0, cpuTotalMax = 0, cpuGame = 0, ramUsed = 0, ramUsedMax = 0, ramGame = 0;
    double tempMean = -1, tempMax = -1, freqMin = -1, freqMean = -1;
};

struct SubmitInfo { uint64_t id = 0, workNs = 0, loadNs = 0, drawNs = 0; int stage = 0, enemies = 0; std::vector<uint64_t> inputs; };

// Kareleri RAM'de biriktirir; test surerken diske HIC yazilmaz (SD kart yazmasi olcumu bozar).
class Recorder {
public:
    void begin(double seconds, double refreshHz);
    void submit(SubmitInfo s) { pending_.push_back(std::move(s)); }
    void onFlip(const FlipEvent& f);
    void breakTiming() { pending_.clear(); prevFlip_ = 0; }      // duraklatma / kablo cikmasi olcume girmez
    const std::vector<FrameRow>& frames() const { return rows_; }
    double targetMs() const { return targetMs_; }
    Stats stats(int stage, const std::vector<SysSample>& sys) const;   // stage < 0: tum test

private:
    std::deque<SubmitInfo> pending_;
    std::vector<FrameRow> rows_;
    struct Latency { double ms; int stage; };
    std::vector<Latency> lat_;
    uint64_t prevFlip_ = 0;
    double t_ = 0, targetMs_ = 1000.0 / 60;
};
