#pragma once
// Cekirdegin tak-cikar bildirimleri (netlink). Imajlarda udev olmadigi icin dogrudan dinlenir.
class UeventSocket {
public:
    UeventSocket();
    ~UeventSocket();
    UeventSocket(const UeventSocket&) = delete;
    UeventSocket& operator=(const UeventSocket&) = delete;
    bool drainFor(const char* subsystem);         // bu alt sistemden olay geldiyse true
private:
    int fd_ = -1;
};
