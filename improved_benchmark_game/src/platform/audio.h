#pragma once
#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

enum class Sfx { Fire, Ice, Blink, Ring, Hit, Explode, Hurt, Goo, Gem, Potion, Stage, Finish, Select, Confirm, Tick, Death, Count };
enum class Music { Menu, Dungeon, Village, Night, Count };

// ALSA'ya dogrudan yazan kucuk yazilim mikseri (ayri is parcacigi).
// Kart yoksa veya calisirken kaybolursa oyun sessiz surer; ses aygiti geri gelince kendisi yeniden acar.
class Audio {
public:
    ~Audio() { stop(); }
    void start(const std::string& assetDir, const std::string& device, int musicVol, int sfxVol);
    void stop();
    void play(Sfx s, float vol = 1.f, float pan = 0.f);          // pan -1..1
    void music(Music m);
    void duck(bool on) { duck_ = on; }                           // duraklatmada muzigi kis
    uint32_t underruns() const { return underruns_; }
    std::string device() const;

private:
    struct Clip { std::vector<int16_t> pcm; int channels = 1, rate = 48000; size_t frames() const { return pcm.size() / size_t(channels); } };
    struct Voice { const Clip* clip; size_t pos; float l, r; };
    static Clip loadWav(const std::string& path);
    void run();
    void mix(int16_t* out, int frames);
    Clip sfx_[size_t(Sfx::Count)], music_[size_t(Music::Count)];
    std::vector<Voice> voices_;
    mutable std::mutex mx_;
    std::string want_, opened_;
    std::thread th_;
    std::atomic<bool> run_{false}, duck_{false};
    std::atomic<int> nextMusic_{-1};
    std::atomic<uint32_t> underruns_{0};
    int curMusic_ = -1;
    double musicPos_ = 0;
    float musicVol_ = 0, sfxVol_ = 0, fade_ = 0, duckGain_ = 1;
};
