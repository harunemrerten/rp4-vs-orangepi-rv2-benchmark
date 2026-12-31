#pragma once
#include "gfx/canvas.h"
#include <memory>
#include <string>
#include <vector>

constexpr int SCREEN_W = 1024, SCREEN_H = 600;    // 7" HDMI panelin dogal cozunurlugu

struct FlipEvent { uint64_t frameId, timeNs; };   // karenin ekrana ciktigi an (KMS'te vblank zaman damgasi)

class Display {
public:
    virtual ~Display() = default;
    // Kareyi ekrana gonderir. Bos tampon icin bekledigi sureyi dondurur (ns); bu sure "is" sayilmaz.
    virtual uint64_t present(const Canvas& c, uint64_t frameId) = 0;
    virtual void poll() {}                        // tak-cikar olaylarini isler
    virtual bool connected() const { return true; }
    virtual std::string describe() const = 0;
    virtual double refreshHz() const { return 60.0; }
    virtual const char* backend() const = 0;
    std::vector<FlipEvent> takeFlips() { return std::move(flips_); }

protected:
    std::vector<FlipEvent> flips_;
};

std::unique_ptr<Display> makeKmsDisplay();                       // kartlar: dogrudan DRM/KMS
std::unique_ptr<Display> makeSdlDisplay(bool vsync);             // PC'de deneme penceresi
std::unique_ptr<Display> makeNullDisplay();                      // ekransiz otomatik test
