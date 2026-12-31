#ifndef SLEEP_NOTICE_H
#define SLEEP_NOTICE_H

#include <chrono>
#include <condition_variable>
#include <mutex>

namespace mssm {

// Tells a program that the computer is about to sleep, and lets it finish something first.
// This only happens on Windows. Elsewhere, isSleeping is always false.
class SleepNotice {
private:
    std::mutex              mutex;
    std::condition_variable changed;
    bool                    sleeping{false};
    bool                    ready{false};
    void*                   registration{nullptr};

public:
    SleepNotice();
    ~SleepNotice();
    SleepNotice(const SleepNotice&) = delete;
    SleepNotice& operator=(const SleepNotice&) = delete;

    // Check this often. Once it's true, the computer waits for waitUntilAwake, but not for long.
    bool isSleeping();

    // Returns when the computer is awake again, or after maxTime
    void waitUntilAwake(std::chrono::milliseconds maxTime = std::chrono::seconds(30));

    // The system calls these, from another thread. The first one waits for waitUntilAwake.
    void fallAsleep();
    void wakeUp();
};

} // namespace mssm

#endif // SLEEP_NOTICE_H
