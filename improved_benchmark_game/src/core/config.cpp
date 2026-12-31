#include "core/config.h"
#include "core/log.h"
#include <algorithm>
#include <cstdio>
#include <fstream>
#include <functional>
#include <map>
#include <sstream>

static std::string trim(std::string s) {
    const char* ws = " \t\r\n";
    s.erase(0, s.find_first_not_of(ws));
    const auto e = s.find_last_not_of(ws);
    return e == std::string::npos ? "" : s.substr(0, e + 1);
}

bool Config::load(const std::string& path) {
    std::ifstream f(path);
    if (!f) { logMsg("Ayar dosyasi yok (%s), varsayilanlar kullaniliyor", path.c_str()); return false; }

    auto integer = [](int& dst, int lo, int hi) {
        return [&dst, lo, hi](const std::string& v) { dst = std::clamp(std::stoi(v), lo, hi); };
    };
    auto stages = [](Stages& dst, int hi) {
        return [&dst, hi](const std::string& v) {
            std::stringstream ss(v);
            std::string part;
            Stages tmp = dst;
            for (int i = 0; i < 3; ++i) {
                if (!std::getline(ss, part, ',')) throw std::invalid_argument("uc deger gerekli");
                tmp[size_t(i)] = std::clamp(std::stoi(part), 0, hi);
            }
            dst = tmp;
        };
    };
    auto text = [](std::string& dst) { return [&dst](const std::string& v) { dst = v; }; };
    int csv = frameCsv;
    const std::map<std::string, std::function<void(const std::string&)>> keys{
        {"test_suresi_sn", integer(testSeconds, 6, 3600)},
        {"kayit_klasoru", text(recordDir)},
        {"kapatma_komutu", text(poweroffCmd)},
        {"ses_aygiti", text(audioDevice)},
        {"muzik_sesi", integer(musicVolume, 0, 100)},
        {"efekt_sesi", integer(sfxVolume, 0, 100)},
        {"kare_csv_yaz", integer(csv, 0, 1)},
        {"cpu_mhz", integer(cpuMhz, 0, 10000)},
        {"cpu_is_parcacigi", integer(cpuThreads, 0, 64)},
        {"cpu_is_sayisi", stages(cpuJobs, 100000)},
        {"ram_dizi_mb", integer(ramArrayMb, 4, 512)},
        {"ram_tarama_mb", stages(ramSweepMb, 4096)},
        {"ram_rastgele_okuma", stages(ramRandomReads, 10000000)},
        {"grafik_parcacik", stages(gfxParticles, 200000)},
        {"dusman_sayisi", stages(enemies, 60)},
    };
    std::string line;
    for (int no = 1; std::getline(f, line); ++no) {
        line = trim(line.substr(0, line.find('#')));
        if (line.empty()) continue;
        const auto eq = line.find('=');
        const std::string key = trim(line.substr(0, eq));
        const auto it = keys.find(key);
        if (eq == std::string::npos || it == keys.end()) {
            logMsg("Ayar satiri %d taninmadi: %s", no, line.c_str());
            continue;
        }
        try { it->second(trim(line.substr(eq + 1))); }
        catch (const std::exception&) { logMsg("Ayar satiri %d gecersiz deger: %s", no, line.c_str()); }
    }
    frameCsv = csv;
    return true;
}

std::string Config::loadSummary() const {
    char b[512];
    auto s = [](const Stages& v) { return std::to_string(v[0]) + "/" + std::to_string(v[1]) + "/" + std::to_string(v[2]); };
    snprintf(b, sizeof b, "sure=%ds cpu_mhz=%d cpu_is=%s cpu_thread=%d ram_dizi=3x%dMB ram_tarama=%sMB ram_rastgele=%s parcacik=%s dusman=%s",
             testSeconds, cpuMhz, s(cpuJobs).c_str(), cpuThreads, ramArrayMb, s(ramSweepMb).c_str(), s(ramRandomReads).c_str(),
             s(gfxParticles).c_str(), s(enemies).c_str());
    return b;
}

uint32_t Config::loadHash() const {
    uint32_t h = 2166136261u;                     // FNV-1a
    for (unsigned char c : loadSummary()) h = (h ^ c) * 16777619u;
    return h;
}
