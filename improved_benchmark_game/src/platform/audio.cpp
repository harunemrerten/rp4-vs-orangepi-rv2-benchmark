#include "platform/audio.h"
#include "core/clock.h"
#include "core/log.h"
#include <SDL.h>
#include <algorithm>
#include <alsa/asoundlib.h>
#include <cmath>
#include <cstring>

static constexpr int RATE = 48000, PERIOD = 512;

Audio::Clip Audio::loadWav(const std::string& path) {
    Clip c;
    SDL_AudioSpec sp{};
    Uint8* buf = nullptr;
    Uint32 len = 0;
    if (!SDL_LoadWAV(path.c_str(), &sp, &buf, &len)) { logMsg("Ses dosyasi acilamadi: %s", path.c_str()); return c; }
    if (sp.format == AUDIO_S16LSB) {
        c.channels = sp.channels;
        c.rate = sp.freq;
        c.pcm.resize(len / 2);
        memcpy(c.pcm.data(), buf, c.pcm.size() * 2);
    } else logMsg("Desteklenmeyen ses bicimi: %s", path.c_str());
    SDL_FreeWAV(buf);
    return c;
}

void Audio::start(const std::string& dir, const std::string& device, int musicVol, int sfxVol) {
    static const char* sn[] = {"ates", "buz", "isinlan", "cember", "vurus", "patla", "hasar", "balcik", "mucevher", "iksir", "asama", "bitti", "sec", "onay", "sayac", "oldu"};
    static const char* mn[] = {"menu", "zindan", "koy", "gece"};
    SDL_SetHint(SDL_HINT_WAVE_FACT_CHUNK, "truncate");           // ADPCM blok dolgusunu at: dongu dikissiz kalir
    for (size_t i = 0; i < size_t(Sfx::Count); ++i) sfx_[i] = loadWav(dir + "/sfx/" + sn[i] + ".wav");
    for (size_t i = 0; i < size_t(Music::Count); ++i) music_[i] = loadWav(dir + "/music/" + mn[i] + ".wav");
    want_ = device;
    musicVol_ = float(musicVol) / 100.f;
    sfxVol_ = float(sfxVol) / 100.f;
    voices_.reserve(32);
    run_ = true;
    th_ = std::thread([this] { run(); });
}

void Audio::stop() {
    run_ = false;
    if (th_.joinable()) th_.join();
}

std::string Audio::device() const { std::lock_guard<std::mutex> l(mx_); return opened_.empty() ? "yok" : opened_; }

void Audio::play(Sfx s, float vol, float pan) {
    const Clip& c = sfx_[size_t(s)];
    if (c.pcm.empty()) return;
    pan = std::clamp(pan, -1.f, 1.f);
    std::lock_guard<std::mutex> l(mx_);
    if (voices_.size() >= 24) voices_.erase(voices_.begin());
    voices_.push_back({&c, 0, vol * std::min(1.f, 1.f - pan * .7f), vol * std::min(1.f, 1.f + pan * .7f)});
}

void Audio::music(Music m) { nextMusic_ = int(m); }

void Audio::mix(int16_t* out, int frames) {
    static thread_local std::vector<float> acc;
    acc.assign(size_t(frames) * 2, 0.f);
    const int want = nextMusic_;
    const float duckTarget = duck_ ? .3f : 1.f;
    for (int i = 0; i < frames; ++i) {
        if (curMusic_ != want) {                                 // ~0.4 sn yumusak gecis
            fade_ -= 1.f / (RATE * .4f);
            if (fade_ <= 0) { fade_ = 0; curMusic_ = want; musicPos_ = 0; }
        } else fade_ = std::min(1.f, fade_ + 1.f / (RATE * .4f));
        duckGain_ += (duckTarget - duckGain_) * .0005f;
        if (curMusic_ < 0) continue;
        const Clip& m = music_[size_t(curMusic_)];
        const size_t n = m.frames();
        if (n < 2) continue;
        const size_t p = size_t(musicPos_), q = p + 1 < n ? p + 1 : 0;
        const float f = float(musicPos_ - double(p)), g = musicVol_ * fade_ * duckGain_ * .8f;
        for (int c = 0; c < 2; ++c) {
            const size_t ch = size_t(m.channels == 2 ? c : 0), st = size_t(m.channels);
            acc[size_t(i) * 2 + size_t(c)] += (float(m.pcm[p * st + ch]) * (1 - f) + float(m.pcm[q * st + ch]) * f) * g;
        }
        musicPos_ += double(m.rate) / RATE;
        if (musicPos_ >= double(n)) musicPos_ -= double(n);
    }
    {
        std::lock_guard<std::mutex> l(mx_);
        for (auto& v : voices_) {
            const size_t n = std::min(size_t(frames), v.clip->frames() - v.pos), st = size_t(v.clip->channels);
            for (size_t i = 0; i < n; ++i) {
                const float s = float(v.clip->pcm[(v.pos + i) * st]) * sfxVol_;
                acc[i * 2] += s * v.l;
                acc[i * 2 + 1] += s * v.r;
            }
            v.pos += n;
        }
        voices_.erase(std::remove_if(voices_.begin(), voices_.end(), [](const Voice& v) { return v.pos >= v.clip->frames(); }), voices_.end());
    }
    for (size_t i = 0; i < acc.size(); ++i) {
        const float x = acc[i] / 32768.f;                        // yumusak sinirlayici
        out[i] = int16_t(std::clamp(x / (1.f + std::max(0.f, std::fabs(x) - .8f)), -1.f, 1.f) * 32767.f);
    }
}

// ---------------------------------------------------------------- ALSA
static bool has(const std::string& s, const char* k) { return strcasestr(s.c_str(), k) != nullptr; }

// Kulaklik jakina bagli karti bulur. RPi4: "Headphones", OrangePi RV2: "snd-es8323". HDMI en sona kalir.
static std::string pickCard(int& index, int& best, bool verbose) {
    best = -100;
    std::string dev;
    for (int c = -1; snd_card_next(&c) == 0 && c >= 0;) {
        char *n = nullptr, *ln = nullptr;
        if (snd_card_get_name(c, &n) < 0) continue;
        snd_card_get_longname(c, &ln);
        const std::string s = std::string(n ? n : "") + " " + (ln ? ln : "");
        free(n);
        free(ln);
        int score = 0;
        if (has(s, "headphone") || has(s, "es83") || has(s, "es81") || has(s, "codec") || has(s, "analog")) score = 10;
        if (has(s, "hdmi")) score = -10;
        if (verbose) logMsg("Ses karti %d: %s", c, s.c_str());
        if (score > best) { best = score; index = c; dev = "plughw:" + std::to_string(c) + ",0"; }
    }
    return dev;
}

// Kodeklerin bircogu sessiz acilir: calma seviyelerini ac. Mikrofon gecisi (bypass) anahtarlarina dokunma.
static void unmute(int card) {
    snd_mixer_t* m = nullptr;
    if (snd_mixer_open(&m, 0) < 0) return;
    const std::string ctl = "hw:" + std::to_string(card);
    if (snd_mixer_attach(m, ctl.c_str()) == 0 && snd_mixer_selem_register(m, nullptr, nullptr) == 0 && snd_mixer_load(m) == 0)
        for (auto* e = snd_mixer_first_elem(m); e; e = snd_mixer_elem_next(e)) {
            const std::string n = snd_mixer_selem_get_name(e);
            if (has(n, "bypass") || has(n, "mic") || has(n, "capture") || has(n, "loopback")) continue;
            long lo, hi;
            if (snd_mixer_selem_has_playback_volume(e) && snd_mixer_selem_get_playback_volume_range(e, &lo, &hi) == 0)
                snd_mixer_selem_set_playback_volume_all(e, lo + (hi - lo) * 85 / 100);
            if (snd_mixer_selem_has_playback_switch(e)) snd_mixer_selem_set_playback_switch_all(e, 1);
        }
    snd_mixer_close(m);
}

static void quietAlsa(const char*, int, const char*, int, const char*, ...) {}

void Audio::run() {
    snd_lib_error_set_handler(quietAlsa);
    sched_param sp{};
    sp.sched_priority = 20;
    pthread_setschedparam(pthread_self(), SCHED_FIFO, &sp);      // root degilse sessizce gecersiz kalir
    snd_pcm_t* pcm = nullptr;
    std::vector<int16_t> buf(size_t(PERIOD) * 2);
    uint64_t retryAt = 0, betterAt = 0;
    int score = 0;
    bool warned = false;
    while (run_) {
        if (!pcm && nowNs() >= retryAt) {
            int card = -1;
            score = 0;
            const std::string dev = want_ == "auto" ? pickCard(card, score, !warned) : want_;
            int r = dev.empty() ? -ENODEV : snd_pcm_open(&pcm, dev.c_str(), SND_PCM_STREAM_PLAYBACK, 0);
            if (r >= 0) {
                r = snd_pcm_set_params(pcm, SND_PCM_FORMAT_S16_LE, SND_PCM_ACCESS_RW_INTERLEAVED, 2, RATE, 1, 60000);
                if (r < 0) snd_pcm_close(pcm);
            }
            if (r < 0) {
                pcm = nullptr;
                retryAt = nowNs() + 2000000000ull;
                if (!warned) logMsg("Ses aygiti acilamadi (%s): %s. Sessiz devam, tekrar denenecek.", dev.c_str(), snd_strerror(r));
                warned = true;
            } else {
                if (card >= 0) unmute(card);
                warned = false;
                logMsg("Ses aygiti: %s%s", dev.c_str(), score < 0 ? "  UYARI: kulaklik cikisi yok, ses HDMI'dan" : "");
                betterAt = nowNs() + 3000000000ull;
                std::lock_guard<std::mutex> l(mx_);
                opened_ = dev;
            }
        }
        if (pcm && score < 0 && nowNs() >= betterAt) {           // kulaklik surucusu gec yuklenmis olabilir
            int card = -1, now = 0;
            betterAt = nowNs() + 3000000000ull;
            pickCard(card, now, false);
            if (now > score) {
                snd_pcm_close(pcm);
                pcm = nullptr;
                retryAt = 0;
                continue;
            }
        }
        mix(buf.data(), PERIOD);                                 // aygit yokken de akar ki sesler birikmesin
        if (!pcm) { sleepNs(uint64_t(PERIOD) * 1000000000ull / RATE); continue; }
        const int16_t* p = buf.data();
        for (snd_pcm_sframes_t left = PERIOD; left > 0 && pcm;) {
            snd_pcm_sframes_t n = snd_pcm_writei(pcm, p, snd_pcm_uframes_t(left));
            if (n >= 0) { p += n * 2; left -= n; continue; }
            if (n == -EPIPE) ++underruns_;
            if (n == -EINTR || n == -EAGAIN) continue;
            if ((n == -EPIPE || n == -ESTRPIPE) && snd_pcm_recover(pcm, int(n), 1) == 0) continue;
            logMsg("Ses aygiti kayboldu: %s. Yeniden baglanilacak.", snd_strerror(int(n)));
            snd_pcm_close(pcm);
            pcm = nullptr;
            retryAt = nowNs() + 1000000000ull;
            std::lock_guard<std::mutex> l(mx_);
            opened_.clear();
        }
    }
    if (pcm) { snd_pcm_drop(pcm); snd_pcm_close(pcm); }
}
