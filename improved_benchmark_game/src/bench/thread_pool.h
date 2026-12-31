#pragma once
#include <atomic>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>

// Sabit is parcacigi havuzu; ana is parcacigi da calisir (threads=4 -> 3 yardimci + ana).
class ThreadPool {
public:
    explicit ThreadPool(int threads) {
        for (int i = 1; i < threads; ++i) workers_.emplace_back([this] { loop(); });
    }
    ~ThreadPool() {
        { std::lock_guard<std::mutex> l(mx_); stop_ = true; }
        start_.notify_all();
        for (auto& w : workers_) w.join();
    }
    int size() const { return int(workers_.size()) + 1; }
    void run(int jobs, const std::function<void(int)>& fn) {
        {
            std::lock_guard<std::mutex> l(mx_);
            fn_ = &fn; jobs_ = jobs; next_ = 0; busy_ = int(workers_.size()); ++gen_;
        }
        start_.notify_all();
        drain();
        std::unique_lock<std::mutex> l(mx_);
        done_.wait(l, [this] { return busy_ == 0; });
    }
private:
    void drain() { for (int i; (i = next_.fetch_add(1)) < jobs_;) (*fn_)(i); }
    void loop() {
        uint64_t seen = 0;
        for (;;) {
            {
                std::unique_lock<std::mutex> l(mx_);
                start_.wait(l, [&] { return stop_ || gen_ != seen; });
                if (stop_) return;
                seen = gen_;
            }
            drain();
            std::lock_guard<std::mutex> l(mx_);
            if (--busy_ == 0) done_.notify_one();
        }
    }
    std::vector<std::thread> workers_;
    std::mutex mx_;
    std::condition_variable start_, done_;
    const std::function<void(int)>* fn_ = nullptr;
    std::atomic<int> next_{0};
    int jobs_ = 0, busy_ = 0;
    uint64_t gen_ = 0;
    bool stop_ = false;
};
