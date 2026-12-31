// Dogrudan DRM/KMS cikisi: X11/Wayland/SDL-video/EGL yok.
//   canvas (RAM) --memcpy--> bostaki dumb buffer --page flip--> CRTC --> HDMI
// Flip olaylarini ayri, yuksek oncelikli bir is parcacigi dinler. Orange Pi RV2'nin ekran surucusu
// vblank zaman damgasini doldurmaz (0 gelir); o durumda olayin GELDIGI an yazilir. Olay ana dongude
// okunsaydi, geciken karelerde ekrana cikis ani yerine isin bittigi an olculurdu.
// HDMI cikarilinca oyun calismaya devam eder; geri takilinca mod yeniden kurulur.
#include "core/clock.h"
#include "core/log.h"
#include "platform/display.h"
#include "platform/uevent.h"

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstring>
#include <drm_fourcc.h>
#include <fcntl.h>
#include <fstream>
#include <mutex>
#include <poll.h>
#include <pthread.h>
#include <sched.h>
#include <stdexcept>
#include <sys/eventfd.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <thread>
#include <unistd.h>
#include <xf86drm.h>
#include <xf86drmMode.h>

namespace {

struct DumbBuffer {
    uint32_t handle = 0, fb = 0, pitch = 0;
    uint64_t size = 0;
    uint8_t* map = nullptr;
};

class KmsDisplay final : public Display {
public:
    KmsDisplay() {
        lastRetry_ = nowNs();
        if (!openCard() || !setupOutput())
            logMsg("Ekran su an hazir degil; HDMI bekleniyor (oyun calismaya devam eder)");
    }
    ~KmsDisplay() override {
        waitFlip(200);
        if (saved_) {
            drmModeSetCrtc(fd_, saved_->crtc_id, saved_->buffer_id, saved_->x, saved_->y, &connector_, 1, &saved_->mode);
            drmModeFreeCrtc(saved_);
        }
        stopEvents();
        destroyBuffers();
        if (fd_ >= 0) { drmDropMaster(fd_); close(fd_); }
    }

    const char* backend() const override { return "DRM/KMS (dumb buffer + page flip)"; }
    bool connected() const override { return connected_; }
    double refreshHz() const override { return hz_; }
    std::string describe() const override {
        char b[160];
        snprintf(b, sizeof b, "%s, %s, %dx%d @ %.2f Hz", driver_.c_str(), connName_.c_str(), mode_.hdisplay, mode_.vdisplay, hz_);
        return b;
    }

    uint64_t present(const Canvas& c, uint64_t id) override {
        const uint64_t t0 = nowNs();
        if (!connected_) { sleepNs(16666667); return nowNs() - t0; }
        if (!waitFlip(250)) {
            logMsg("Page flip bildirimi gelmedi; mod yeniden kuruluyor");
            clearPending();
            needModeset_ = true;
        }
        const uint64_t waited = nowNs() - t0;
        collect();                                // onceki kareler, mod kurulumunda eklenen kareden once gelsin
        blit(c, buf_[back_]);
        if (needModeset_) {
            if (!modeset(buf_[back_].fb)) { connected_ = false; return waited; }
            flips_.push_back({id, nowNs()});
        } else {
            { std::lock_guard<std::mutex> l(m_); pendingId_ = id; pending_ = true; }   // olay ioctl donmeden gelebilir
            int r;
            // EBUSY: surucu onceki flip'i henuz bitirmedi
            for (int i = 0; (r = drmModePageFlip(fd_, crtc_, buf_[back_].fb, DRM_MODE_PAGE_FLIP_EVENT, this)) == -EBUSY && i < 40; ++i)
                sleepNs(500000);
            if (r != 0) {
                clearPending();
                if (flipErrors_++ < 5) logMsg("Page flip hatasi: %s", strerror(-r));
                needModeset_ = true;
                return waited;
            }
        }
        back_ ^= 1;
        collect();
        return waited;
    }

    void poll() override {
        const uint64_t t = nowNs();
        collect();
        if (uevent_.drainFor("drm")) checkAt_ = t + 150000000ull;    // EDID'in oturmasi icin kisa bekleme
        if (!connected_) {
            if (t - lastRetry_ < 500000000ull) return;
            lastRetry_ = t;
            if (fd_ < 0 && !openCard()) return;
            setupOutput();
            return;
        }
        // Bildirim kacarsa diye sysfs durumu saniyede bir okunur (EDID okumaz, maliyeti ihmal edilebilir)
        if (t - lastStatus_ > 1000000000ull) {
            lastStatus_ = t;
            if (!statusPath_.empty() && !sysfsConnected()) checkAt_ = t;
        }
        if (checkAt_ && t >= checkAt_) { checkAt_ = 0; recheck(); }
    }

private:
    // ------------------------------------------------------------ kart ve cikis secimi
    bool openCard() {
        bool any = false;
        for (int i = 0; i < 8; ++i) {
            const std::string path = "/dev/dri/card" + std::to_string(i);
            const int fd = open(path.c_str(), O_RDWR | O_CLOEXEC);
            if (fd < 0) continue;
            any = true;
            uint64_t dumb = 0;
            drmModeRes* res = drmModeGetResources(fd);
            const bool ok = res && res->count_connectors > 0 && res->count_crtcs > 0 &&
                            drmGetCap(fd, DRM_CAP_DUMB_BUFFER, &dumb) == 0 && dumb;
            if (res) drmModeFreeResources(res);
            if (!ok) { close(fd); continue; }     // orn. yalnizca render yapan v3d / PowerVR karti
            if (drmSetMaster(fd) != 0 && !drmIsMaster(fd)) {
                if (!warned_) logMsg("%s: DRM master alinamadi (baska bir program ekrani kullaniyor)", path.c_str());
                close(fd);
                continue;
            }
            fd_ = fd;
            cardIndex_ = i;
            if (drmVersion* v = drmGetVersion(fd)) { driver_.assign(v->name, size_t(v->name_len)); drmFreeVersion(v); }
            uint64_t mono = 0;
            drmGetCap(fd, DRM_CAP_TIMESTAMP_MONOTONIC, &mono);
            monotonic_ = mono == 1;
            logMsg("DRM karti: %s (%s)", path.c_str(), driver_.c_str());
            startEvents();
            return true;
        }
        if (!warned_) {
            warned_ = true;
            logMsg(any ? "Uygun KMS karti bulunamadi." : "/dev/dri/card* yok: KMS surucusu yuklu degil. "
                   "RPi4'te config.txt icine 'dtoverlay=vc4-kms-v3d' eklenmeli.");
        }
        return false;
    }

    drmModeConnector* findConnector() {
        drmModeRes* res = drmModeGetResources(fd_);
        if (!res) return nullptr;
        drmModeConnector* found = nullptr;
        for (int i = 0; i < res->count_connectors && !found; ++i) {
            drmModeConnector* c = drmModeGetConnector(fd_, res->connectors[i]);
            if (c && c->connection == DRM_MODE_CONNECTED && c->count_modes > 0) found = c;
            else if (c) drmModeFreeConnector(c);
        }
        drmModeFreeResources(res);
        return found;
    }

    uint32_t findCrtc(const drmModeConnector* c) {
        if (drmModeEncoder* e = c->encoder_id ? drmModeGetEncoder(fd_, c->encoder_id) : nullptr) {
            const uint32_t id = e->crtc_id;
            drmModeFreeEncoder(e);
            if (id) return id;
        }
        uint32_t id = 0;
        drmModeRes* res = drmModeGetResources(fd_);
        for (int i = 0; res && i < c->count_encoders && !id; ++i) {
            drmModeEncoder* e = drmModeGetEncoder(fd_, c->encoders[i]);
            if (!e) continue;
            for (int k = 0; k < res->count_crtcs && !id; ++k)
                if (e->possible_crtcs & (1u << k)) id = res->crtcs[k];
            drmModeFreeEncoder(e);
        }
        if (res) drmModeFreeResources(res);
        return id;
    }

    static double modeHz(const drmModeModeInfo& m) {
        if (!m.htotal || !m.vtotal) return m.vrefresh ? m.vrefresh : 60;
        double hz = m.clock * 1000.0 / (double(m.htotal) * m.vtotal);
        if (m.flags & DRM_MODE_FLAG_INTERLACE) hz *= 2;
        return hz;
    }

    static drmModeModeInfo pickMode(const drmModeConnector* c) {
        const drmModeModeInfo* best = nullptr;    // once 1024x600 @ ~60 Hz
        for (int i = 0; i < c->count_modes; ++i) {
            const auto& m = c->modes[i];
            if (m.hdisplay != SCREEN_W || m.vdisplay != SCREEN_H) continue;
            if (!best || std::fabs(modeHz(m) - 60) < std::fabs(modeHz(*best) - 60)) best = &m;
        }
        for (int i = 0; i < c->count_modes && !best; ++i)
            if (c->modes[i].type & DRM_MODE_TYPE_PREFERRED) best = &c->modes[i];
        return best ? *best : c->modes[0];
    }

    bool setupOutput() {
        if (fd_ < 0) return false;
        drmModeConnector* c = findConnector();
        if (!c) return false;
        const drmModeModeInfo m = pickMode(c);
        const uint32_t crtc = findCrtc(c);
        connector_ = c->connector_id;
        const char* type = drmModeGetConnectorTypeName(c->connector_type);
        connName_ = std::string(type ? type : "?") + "-" + std::to_string(c->connector_type_id);
        drmModeFreeConnector(c);
        if (!crtc) { logMsg("CRTC bulunamadi"); return false; }
        if (!saved_) saved_ = drmModeGetCrtc(fd_, crtc);

        clearPending();
        const bool same = buf_[0].map && m.hdisplay == mode_.hdisplay && m.vdisplay == mode_.vdisplay;
        crtc_ = crtc;
        mode_ = m;
        hz_ = modeHz(m);
        if (!same) {
            destroyBuffers();
            for (auto& b : buf_)
                if (!createBuffer(b)) { destroyBuffers(); return false; }
        }
        statusPath_ = "/sys/class/drm/card" + std::to_string(cardIndex_) + "-" + connName_ + "/status";
        needModeset_ = connected_ = true;
        logMsg("Ekran: %s", describe().c_str());
        if (m.hdisplay != SCREEN_W || m.vdisplay != SCREEN_H)
            logMsg("UYARI: ekran 1024x600 modu bildirmedi; goruntu %s", m.hdisplay < SCREEN_W || m.vdisplay < SCREEN_H ? "kucultulecek" : "ortalanacak");
        return true;
    }

    bool sysfsConnected() const {
        std::ifstream f(statusPath_);
        std::string s;
        return !(f >> s) || s == "connected";
    }

    void recheck() {
        drmModeConnector* c = drmModeGetConnector(fd_, connector_);
        const bool on = c && c->connection == DRM_MODE_CONNECTED;
        if (c) drmModeFreeConnector(c);
        if (on) {                                 // hizli cek-tak: ayni ekran, mod yeniden kurulur
            waitFlip(100);
            if (!setupOutput()) connected_ = false;
        } else {
            logMsg("HDMI cikarildi (%s)", connName_.c_str());
            waitFlip(100);
            clearPending();
            connected_ = false;
        }
    }

    // ------------------------------------------------------------ tamponlar
    bool createBuffer(DumbBuffer& b) {
        drm_mode_create_dumb cd{};
        cd.width = mode_.hdisplay; cd.height = mode_.vdisplay; cd.bpp = 32;
        if (drmIoctl(fd_, DRM_IOCTL_MODE_CREATE_DUMB, &cd) < 0) { logMsg("CREATE_DUMB: %s", strerror(errno)); return false; }
        b.handle = cd.handle; b.pitch = cd.pitch; b.size = cd.size;
        const uint32_t h[4] = {b.handle}, p[4] = {b.pitch}, o[4] = {};
        if (drmModeAddFB2(fd_, cd.width, cd.height, DRM_FORMAT_XRGB8888, h, p, o, &b.fb, 0) &&
            drmModeAddFB(fd_, cd.width, cd.height, 24, 32, b.pitch, b.handle, &b.fb)) {
            logMsg("AddFB: %s", strerror(errno));
            return false;
        }
        drm_mode_map_dumb md{};
        md.handle = b.handle;
        if (drmIoctl(fd_, DRM_IOCTL_MODE_MAP_DUMB, &md) < 0) { logMsg("MAP_DUMB: %s", strerror(errno)); return false; }
        void* m = mmap(nullptr, b.size, PROT_READ | PROT_WRITE, MAP_SHARED, fd_, off_t(md.offset));
        if (m == MAP_FAILED) { logMsg("mmap: %s", strerror(errno)); return false; }
        b.map = static_cast<uint8_t*>(m);
        memset(b.map, 0, b.size);
        return true;
    }

    void destroyBuffers() {
        for (auto& b : buf_) {
            if (b.map) munmap(b.map, b.size);
            if (b.fb) drmModeRmFB(fd_, b.fb);
            if (b.handle) { drm_mode_destroy_dumb d{b.handle}; drmIoctl(fd_, DRM_IOCTL_MODE_DESTROY_DUMB, &d); }
            b = {};
        }
        back_ = 0;
    }

    void blit(const Canvas& c, DumbBuffer& b) const {
        const int W = mode_.hdisplay, H = mode_.vdisplay;
        if (W >= c.w() && H >= c.h()) {           // birebir ya da ortalanmis
            uint8_t* d = b.map + size_t((H - c.h()) / 2) * b.pitch + size_t((W - c.w()) / 2) * 4;
            for (int y = 0; y < c.h(); ++y) memcpy(d + size_t(y) * b.pitch, c.image().row(y), size_t(c.w()) * 4);
            return;
        }
        for (int y = 0; y < H; ++y) {
            const uint32_t* s = c.image().row(y * c.h() / H);
            auto* d = reinterpret_cast<uint32_t*>(b.map + size_t(y) * b.pitch);
            for (int x = 0; x < W; ++x) d[x] = s[x * c.w() / W];
        }
    }

    bool modeset(uint32_t fb) {
        const int r = drmModeSetCrtc(fd_, crtc_, fb, 0, 0, &connector_, 1, &mode_);
        if (r) { logMsg("SetCrtc hatasi: %s", strerror(-r)); return false; }
        needModeset_ = false;
        return true;
    }

    // ------------------------------------------------------------ flip olaylari
    static void onFlip(int, unsigned, unsigned sec, unsigned usec, void* self) {
        auto* d = static_cast<KmsDisplay*>(self);
        const uint64_t now = nowNs();
        uint64_t ts = uint64_t(sec) * 1000000000ull + uint64_t(usec) * 1000ull;
        // Gecersiz damga: bos, gelecekte ya da bir flip bekleme suresinden eski
        const bool valid = d->monotonic_ && ts != 0 && ts <= now + 50000000ull && ts + 250000000ull >= now;
        if (!valid) ts = now;
        {
            std::lock_guard<std::mutex> l(d->m_);
            if (!d->pending_) return;             // mod degisiminden once kalmis olay
            d->pending_ = false;
            d->arrived_.push_back({d->pendingId_, ts});
            d->stampSource_ = valid ? 1 : 2;
        }
        d->cv_.notify_one();
    }
    void startEvents() {
        stopFd_ = eventfd(0, EFD_CLOEXEC);
        if (stopFd_ < 0) throw std::runtime_error("eventfd acilamadi");
        events_ = std::thread([this] {
            sched_param sp{};
            sp.sched_priority = 30;               // yuk altinda bile damga gecikmesin; root degilse gecersiz kalir
            pthread_setschedparam(pthread_self(), SCHED_FIFO, &sp);
            pollfd p[2] = {{fd_, POLLIN, 0}, {stopFd_, POLLIN, 0}};
            while (true) {
                if (::poll(p, 2, -1) < 0) { if (errno == EINTR) continue; return; }
                if (p[1].revents) return;
                if (p[0].revents & POLLIN) {
                    drmEventContext ev{};
                    ev.version = 2;
                    ev.page_flip_handler = onFlip;
                    drmHandleEvent(fd_, &ev);
                } else if (p[0].revents) sleepNs(10000000);      // surucu hatasi: islemciyi mesgul etme
            }
        });
    }
    void stopEvents() {
        if (!events_.joinable()) return;
        const uint64_t one = 1;
        if (write(stopFd_, &one, sizeof one) != sizeof one) logMsg("Ekran olay parcacigi uyandirilamadi");
        events_.join();
        close(stopFd_);
    }
    void clearPending() { std::lock_guard<std::mutex> l(m_); pending_ = false; }
    // Gelen olaylari ana dongunun listesine aktarir
    void collect() {
        int src;
        {
            std::lock_guard<std::mutex> l(m_);
            flips_.insert(flips_.end(), arrived_.begin(), arrived_.end());
            arrived_.clear();
            src = stampSource_;
        }
        if (src != loggedSource_) {
            loggedSource_ = src;
            logMsg("Kare zamani: %s", src == 1 ? "surucunun vblank damgasi" : "flip olayinin gelis ani (surucu damga vermiyor)");
        }
    }
    bool waitFlip(int timeoutMs) {
        std::unique_lock<std::mutex> l(m_);
        return cv_.wait_for(l, std::chrono::milliseconds(timeoutMs), [this] { return !pending_; });
    }

    int fd_ = -1, cardIndex_ = 0, back_ = 0, flipErrors_ = 0;
    std::string driver_ = "?", connName_ = "?", statusPath_;
    uint32_t connector_ = 0, crtc_ = 0;
    drmModeModeInfo mode_{};
    drmModeCrtc* saved_ = nullptr;
    double hz_ = 60;
    DumbBuffer buf_[2];
    bool connected_ = false, needModeset_ = false, monotonic_ = false, warned_ = false;
    std::thread events_;
    int stopFd_ = -1, loggedSource_ = 0;
    std::mutex m_;                                // asagidaki dort alan olay parcacigiyla paylasilir
    std::condition_variable cv_;
    bool pending_ = false;
    uint64_t pendingId_ = 0;
    std::vector<FlipEvent> arrived_;
    int stampSource_ = 0;                         // 1: surucu damgasi, 2: gelis ani
    uint64_t checkAt_ = 0, lastRetry_ = 0, lastStatus_ = 0;
    UeventSocket uevent_;
};

}  // namespace

std::unique_ptr<Display> makeKmsDisplay() { return std::make_unique<KmsDisplay>(); }
