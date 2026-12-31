#pragma once
#include <atomic>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

struct SysSample {
    double t = 0;                                                // test ici zaman (sn)
    double cpuTotal = 0;                                         // tum cekirdeklerin ortalamasi, %
    double cpuGame = 0;                                          // oyunun kullanimi, tek cekirdek = %100
    double ramUsedMb = 0, ramGameMb = 0;
    double tempC = -1, freqMhz = -1;                             // okunamazsa -1
};

// /proc ve /sys'den saniyede iki ornek alir (ayri is parcacigi, olcumu etkilemeyecek kadar hafif).
class SysSampler {
public:
    SysSampler();
    ~SysSampler();
    void setRecording(bool on) { rec_ = on; }
    void setTestTime(double t) { time_ = t; }
    void clear();
    SysSample latest() const;
    std::vector<SysSample> samples() const;

private:
    void run();
    mutable std::mutex mx_;
    std::vector<SysSample> all_;
    SysSample last_;
    std::atomic<bool> run_{true}, rec_{false};
    std::atomic<double> time_{0};
    std::thread th_;
};

struct DeviceInfo { std::string model, arch, simd, kernel, governor; int cores = 0; double ramMb = 0; double mhzMin = 0, mhzMax = 0; };  // izin verilen frekans araligi
DeviceInfo readDeviceInfo();
