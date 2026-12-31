#pragma once
#include "core/config.h"
#include "gfx/canvas.h"
#include <array>
#include <memory>
#include <string>
#include <vector>

enum class TestKind { Cpu, Ram, Graphics };
constexpr int STAGES = 3;
const char* testKey(TestKind k);                                 // dosya adi: cputest / ramtest / graphictest
const char* testTitle(TestKind k);                               // raporlarda: CPU TESTİ ...
const char* stageName(int s);                                    // Hafif / Orta / Ağır

struct Light { float x, y, radius; int kind; };                  // ekran koordinati; kind 0 sicak, 1 soguk

// Teste ozel sonuc satiri (genel + asama basina). digits: raporda ondalik basamak
struct LoadMetric { std::string key, label, unit; std::array<double, STAGES> stage; double total; int digits; };

// Her karede calisan olculu is yuku. Kare basina is miktari SABITTIR (hiz degil);
// yavas kart ayni isi daha uzun surede yapar ve FPS'i bu yuzden duser.
class Workload {
public:
    virtual ~Workload() = default;
    virtual void step(int /*stage*/) {}                                                   // CPU / RAM isi
    virtual void draw(Canvas&, int /*stage*/, float /*camX*/, float /*camY*/, const std::vector<Light>&) {}   // grafik isi
    virtual void resetStats() = 0;                                                        // isinma bitince
    virtual std::vector<LoadMetric> metrics() const = 0;
    virtual std::string note() const { return ""; }
};

std::unique_ptr<Workload> makeWorkload(TestKind k, const Config& cfg);
std::unique_ptr<Workload> makeCpuLoad(const Config& cfg);
std::unique_ptr<Workload> makeRamLoad(const Config& cfg);
std::unique_ptr<Workload> makeGraphicsLoad(const Config& cfg);
