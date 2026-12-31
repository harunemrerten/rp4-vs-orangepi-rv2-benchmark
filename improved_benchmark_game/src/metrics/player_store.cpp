#include "metrics/player_store.h"
#include "core/log.h"
#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <filesystem>
#include <fstream>
#include <sys/statvfs.h>
#include <unistd.h>

namespace fs = std::filesystem;

static void syncPath(const std::string& p) {
    const int fd = open(p.c_str(), O_RDONLY | O_CLOEXEC);
    if (fd >= 0) { fsync(fd); close(fd); }
}
static bool writeAll(int fd, const std::string& s) {
    for (size_t o = 0; o < s.size();) {
        const ssize_t n = write(fd, s.data() + o, s.size() - o);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) return false;
        o += size_t(n);
    }
    return fsync(fd) == 0;
}

bool writeFileSafely(const std::string& path, const std::string& content) {
    const std::string tmp = path + ".tmp";
    const int fd = open(tmp.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    bool ok = fd >= 0 && writeAll(fd, content);
    const int err = errno;
    if (fd >= 0) close(fd);
    ok = ok && rename(tmp.c_str(), path.c_str()) == 0;
    if (!ok) { logMsg("KAYIT HATASI %s: %s", path.c_str(), strerror(err)); unlink(tmp.c_str()); }
    else syncPath(fs::path(path).parent_path().string());
    return ok;
}

bool appendFileSafely(const std::string& path, const std::string& content) {
    const int fd = open(path.c_str(), O_RDWR | O_CREAT | O_APPEND | O_CLOEXEC, 0644);
    char last = '\n';
    const off_t size = fd >= 0 ? lseek(fd, 0, SEEK_END) : 0;
    if (size > 0 && pread(fd, &last, 1, size - 1) != 1) last = '\n';
    const bool ok = fd >= 0 && writeAll(fd, (last == '\n' ? "" : "\n") + content);   // guc kesilmis yarim satira yapisma
    if (!ok) logMsg("KAYIT HATASI %s: %s", path.c_str(), strerror(errno));
    if (fd >= 0) close(fd);
    return ok;
}

PlayerStore::PlayerStore(std::string root) : root_(std::move(root)) {
    std::error_code ec;
    fs::create_directories(root_, ec);
    ok_ = access(root_.c_str(), W_OK) == 0;
}

int PlayerStore::nextNumber() const {
    int top = 0;
    std::ifstream(root_ + "/.son_oyuncu") >> top;
    std::error_code ec;
    for (const auto& e : fs::directory_iterator(root_, ec)) {
        const std::string n = e.path().filename().string();
        if (n.rfind("oyuncu", 0) == 0) top = std::max(top, atoi(n.c_str() + 6));
    }
    return top + 1;
}

int PlayerStore::claimNext() {
    const int n = nextNumber();
    std::error_code ec;
    fs::create_directories(dir(n), ec);
    if (ec) logMsg("Oyuncu klasoru acilamadi: %s", ec.message().c_str());
    writeFileSafely(root_ + "/.son_oyuncu", std::to_string(n) + "\n");
    syncPath(root_);
    return n;
}

double PlayerStore::freeMb() const {
    struct statvfs v{};
    return statvfs(root_.c_str(), &v) == 0 ? double(v.f_bavail) * double(v.f_frsize) / 1048576.0 : 0;
}
