#pragma once
#include "core/config.h"
#include "metrics/player_store.h"
#include "metrics/recorder.h"
#include <map>

struct TestResult {
    int player = 0;
    TestKind kind = TestKind::Cpu;
    bool completed = false;                                      // false: sure dolmadan cikildi
    int score = 0, kills = 0, deaths = 0;
    int pauses = 0, displayLosses = 0, padLosses = 0;
    uint32_t audioUnderruns = 0;
    std::string display, backend, pad, audio;
    std::vector<LoadMetric> loadMetrics;
    std::string loadNote;
    Stats total;
    std::array<Stats, STAGES> stage;
};

// Bir testin butun dosyalarini yazar (oyuncuN_cputest.txt / _saniyelik.csv / _kareler.csv) ve ortak tabloya satir ekler.
bool saveTest(const PlayerStore& store, const Config& cfg, const DeviceInfo& dev, const TestResult& r,
              const Recorder& rec, const std::vector<SysSample>& sys);
// Oyuncunun tum_sonuclar.csv'deki kayitlari (sutun adi -> deger; test basina son satir, yoksa bos).
// Cihaz test ortasinda kapansa da hangi bolumlerin bittigi buradan bilinir.
using SavedTests = std::array<std::map<std::string, std::string>, 3>;
SavedTests loadPlayerTests(const PlayerStore& store, int player);
inline bool isCompleted(const std::map<std::string, std::string>& t) { const auto i = t.find("tamamlandi"); return i != t.end() && i->second == "1"; }
void savePlayerSummary(const PlayerStore& store, const DeviceInfo& dev, int player);
