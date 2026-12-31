#include "metrics/sys_sampler.h"
#include "core/clock.h"
#include <algorithm>
#include <fstream>
#include <sstream>
#include <sys/resource.h>
#include <sys/utsname.h>
#include <unistd.h>

static std::string readLine(const std::string& p) {
    std::ifstream f(p);
    std::string s;
    std::getline(f, s, '\0');
    while (!s.empty() && (s.back() == '\n' || s.back() == ' ')) s.pop_back();
    return s;
}
static double readNum(const std::string& p) {
    std::ifstream f(p);
    double v;
    return f >> v ? v : -1;
}
static double memInfoMb(const char* key) {
    std::ifstream f("/proc/meminfo");
    std::string k;
    double v;
    for (std::string line; std::getline(f, line);) {
        std::istringstream s(line);
        if (s >> k >> v && k == key) return v / 1024;
    }
    return 0;
}

SysSampler::SysSampler() : th_([this] { run(); }) {}
SysSampler::~SysSampler() { run_ = false; th_.join(); }
void SysSampler::clear() { std::lock_guard<std::mutex> l(mx_); all_.clear(); }
SysSample SysSampler::latest() const { std::lock_guard<std::mutex> l(mx_); return last_; }
std::vector<SysSample> SysSampler::samples() const { std::lock_guard<std::mutex> l(mx_); return all_; }

void SysSampler::run() {
    uint64_t pBusy = 0, pAll = 0, pWall = nowNs();
    double pGame = 0;
    const double totalMb = memInfoMb("MemTotal:");
    const double page = double(sysconf(_SC_PAGESIZE)) / 1048576.0;
    bool first = true;
    while (run_) {
        SysSample s;
        {
            std::ifstream f("/proc/stat");
            std::string cpu;
            uint64_t v[8]{}, all = 0;
            f >> cpu;
            for (auto& x : v) { f >> x; all += x; }
            const uint64_t busy = all - v[3] - v[4];             // idle + iowait disinda kalan
            if (all > pAll) s.cpuTotal = 100.0 * double(busy - pBusy) / double(all - pAll);
            pBusy = busy; pAll = all;
        }
        rusage ru{};
        getrusage(RUSAGE_SELF, &ru);
        const double game = double(ru.ru_utime.tv_sec + ru.ru_stime.tv_sec) + double(ru.ru_utime.tv_usec + ru.ru_stime.tv_usec) / 1e6;
        const uint64_t wall = nowNs();
        s.cpuGame = 100.0 * (game - pGame) / (double(wall - pWall) / 1e9);
        pGame = game; pWall = wall;
        s.ramUsedMb = totalMb - memInfoMb("MemAvailable:");
        { std::ifstream f("/proc/self/statm"); double a, rss = 0; f >> a >> rss; s.ramGameMb = rss * page; }
        for (int i = 0; i < 12; ++i) {                           // en sicak bolge
            const double t = readNum("/sys/class/thermal/thermal_zone" + std::to_string(i) + "/temp");
            if (t > 0) s.tempC = std::max(s.tempC, t > 1000 ? t / 1000 : t);
        }
        const double khz = readNum("/sys/devices/system/cpu/cpu0/cpufreq/scaling_cur_freq");
        if (khz > 0) s.freqMhz = khz / 1000;
        s.t = time_;
        if (!first) {
            std::lock_guard<std::mutex> l(mx_);
            last_ = s;
            if (rec_) all_.push_back(s);
        }
        first = false;
        for (int i = 0; i < 25 && run_; ++i) sleepNs(20000000);
    }
}

DeviceInfo readDeviceInfo() {
    DeviceInfo d;
    d.model = readLine("/proc/device-tree/model");
    if (d.model.empty()) d.model = readLine("/sys/devices/virtual/dmi/id/product_name");
    if (d.model.empty()) d.model = "bilinmiyor";
    utsname u{};
    uname(&u);
    d.arch = u.machine;
    d.kernel = u.release;
#if defined(__ARM_NEON)
    d.simd = "NEON";
#elif defined(__riscv_vector)
    d.simd = "RVV";
#elif defined(__SSE2__)
    d.simd = "SSE2";
#else
    d.simd = "yok (skaler)";
#endif
    d.governor = readLine("/sys/devices/system/cpu/cpu0/cpufreq/scaling_governor");
    if (d.governor.empty()) d.governor = "bilinmiyor";
    d.cores = int(sysconf(_SC_NPROCESSORS_ONLN));
    for (int i = 0; i < 64; ++i) {                // acik cekirdeklerin hepsi ayni sinirda mi
        const std::string dir = "/sys/devices/system/cpu/cpu" + std::to_string(i) + "/cpufreq/";
        const double lo = readNum(dir + "scaling_min_freq") / 1000, hi = readNum(dir + "scaling_max_freq") / 1000;
        if (!(lo > 0) || !(hi > 0)) continue;
        d.mhzMin = d.mhzMin > 0 ? std::min(d.mhzMin, lo) : lo;
        d.mhzMax = std::max(d.mhzMax, hi);
    }
    d.ramMb = memInfoMb("MemTotal:");
    return d;
}
