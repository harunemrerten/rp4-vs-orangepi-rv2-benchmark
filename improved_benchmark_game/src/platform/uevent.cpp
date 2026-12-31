#include "platform/uevent.h"
#include <cstring>
#include <linux/netlink.h>
#include <string>
#include <sys/socket.h>
#include <unistd.h>

UeventSocket::UeventSocket() {
    fd_ = socket(AF_NETLINK, SOCK_DGRAM | SOCK_NONBLOCK | SOCK_CLOEXEC, NETLINK_KOBJECT_UEVENT);
    if (fd_ < 0) return;
    sockaddr_nl a{};
    a.nl_family = AF_NETLINK;
    a.nl_groups = 1;
    if (bind(fd_, reinterpret_cast<sockaddr*>(&a), sizeof a) < 0) { close(fd_); fd_ = -1; }
}
UeventSocket::~UeventSocket() { if (fd_ >= 0) close(fd_); }

bool UeventSocket::drainFor(const char* subsystem) {
    if (fd_ < 0) return false;
    const std::string want = std::string("SUBSYSTEM=") + subsystem;
    bool hit = false;
    char buf[8192];
    for (ssize_t n; (n = recv(fd_, buf, sizeof buf - 1, 0)) > 0;) {
        buf[n] = 0;
        for (ssize_t i = 0; i < n; i += ssize_t(strlen(buf + i)) + 1)
            if (want == buf + i) hit = true;
    }
    return hit;
}
