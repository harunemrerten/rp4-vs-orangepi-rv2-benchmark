#pragma once
#include <array>
#include <cstdint>
#include <string>

// config/testbench.cfg icerigi. Karsilastirma gecerli olsun diye iki kartta da AYNI dosya kullanilmali;
// is yukunu belirleyen alanlarin ozeti (loadHash) her rapora yazilir.
struct Config {
    using Stages = std::array<int, 3>;            // hafif, orta, agir

    int testSeconds = 90;                         // uc asamaya esit bolunur
    std::string recordDir = "kayitlar";
    std::string poweroffCmd = "poweroff";
    std::string audioDevice = "auto";
    int musicVolume = 60, sfxVolume = 80;
    bool frameCsv = true;

    int cpuMhz = 0;                               // hedef sabit frekans; uygulayan acilis betigi (board/S99testbench), 0 = sinir yok
    int cpuThreads = 4;                           // 0 = karttaki butun cekirdekler
    Stages cpuJobs{16, 64, 160};
    int ramArrayMb = 64;                          // uc dizi: toplam 3x
    Stages ramSweepMb{8, 20, 40};
    Stages ramRandomReads{5000, 15000, 30000};
    Stages gfxParticles{300, 1000, 2500};
    Stages enemies{8, 13, 18};

    bool load(const std::string& path);
    std::string loadSummary() const;
    uint32_t loadHash() const;
};
