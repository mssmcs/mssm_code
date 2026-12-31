#include "sleep_notice.h"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace mssm {

#ifdef _WIN32

namespace {

// MinGW's headers don't have these, so they're from Microsoft's documentation of
// PowerRegisterSuspendResumeNotification. It also works on laptops with Modern Standby.
struct Subscription {
    ULONG(CALLBACK* callback)(void* context, ULONG type, void* setting);
    void* context;
};
using Register = DWORD(WINAPI*)(DWORD flags, HANDLE recipient, void** registration);
using Unregister = DWORD(WINAPI*)(void* registration);

constexpr DWORD NotifyCallback = 2; // DEVICE_NOTIFY_CALLBACK
constexpr ULONG Suspend = 0x4;           // PBT_APMSUSPEND
constexpr ULONG ResumeSuspend = 0x7;     // PBT_APMRESUMESUSPEND
constexpr ULONG ResumeAutomatic = 0x12;  // PBT_APMRESUMEAUTOMATIC

ULONG CALLBACK onPowerChange(void* context, ULONG type, void*)
{
    auto& notice = *static_cast<SleepNotice*>(context);
    if (type == Suspend) {
        notice.fallAsleep();
    }
    else if (type == ResumeSuspend || type == ResumeAutomatic) {
        notice.wakeUp();
    }
    return ERROR_SUCCESS;
}

template <typename Function>
Function powerFunction(const char* name)
{
    static const HMODULE library = LoadLibraryExW(L"powrprof.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    return library ? reinterpret_cast<Function>(reinterpret_cast<void*>(GetProcAddress(library, name))) : nullptr;
}

} // namespace

SleepNotice::SleepNotice()
{
    if (auto add = powerFunction<Register>("PowerRegisterSuspendResumeNotification")) {
        Subscription subscription{onPowerChange, this};
        if (add(NotifyCallback, &subscription, &registration) != ERROR_SUCCESS) {
            registration = nullptr;
        }
    }
}

SleepNotice::~SleepNotice()
{
    wakeUp(); // so that nothing waits for this
    if (auto remove = powerFunction<Unregister>("PowerUnregisterSuspendResumeNotification"); remove && registration) {
        remove(registration);
    }
}

#else

SleepNotice::SleepNotice() = default;
SleepNotice::~SleepNotice() = default;

#endif

bool SleepNotice::isSleeping()
{
    std::lock_guard lock(mutex);
    return sleeping;
}

void SleepNotice::waitUntilAwake(std::chrono::milliseconds maxTime)
{
    std::unique_lock lock(mutex);
    ready = true;
    changed.notify_all();
    changed.wait_for(lock, maxTime, [this] { return !sleeping; });
    sleeping = false;
}

void SleepNotice::fallAsleep()
{
    std::unique_lock lock(mutex);
    sleeping = true;
    ready = false;
    // Windows only waits for a few seconds, for all programs together
    changed.wait_for(lock, std::chrono::milliseconds(1500), [this] { return ready || !sleeping; });
}

void SleepNotice::wakeUp()
{
    std::lock_guard lock(mutex);
    sleeping = false;
    changed.notify_all();
}

} // namespace mssm
