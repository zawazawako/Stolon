// Windows implementation of ReplayPlatform.h, with stubs for other platforms.
// Tooling only (VoxChordReplay); nothing here is linked into the plugin.

#include "ReplayPlatform.h"

#if defined (_WIN32)

 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #ifndef WIN32_LEAN_AND_MEAN
  #define WIN32_LEAN_AND_MEAN
 #endif
 #include <windows.h>
 #include <mmsystem.h>
 #include <avrt.h>
 #include <powrprof.h>
 #include <powersetting.h>

 #include <algorithm>
 #include <vector>

 #ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
  #define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 0x00000002
 #endif

namespace replay
{
namespace
{
    HANDLE pacingTimer = nullptr;
    HANDLE mmcssHandle = nullptr;
    int previousPriority = THREAD_PRIORITY_NORMAL;
    bool priorityChanged = false;
    bool timerPeriodSet = false;
    bool pacingActive = false;

    std::string toUtf8 (const wchar_t* text)
    {
        if (text == nullptr || *text == 0)
            return {};

        const auto bytes = WideCharToMultiByte (CP_UTF8, 0, text, -1, nullptr, 0, nullptr, nullptr);
        if (bytes <= 1)
            return {};

        std::string result (static_cast<size_t> (bytes), '\0');
        WideCharToMultiByte (CP_UTF8, 0, text, -1, result.data(), bytes, nullptr, nullptr);
        result.resize (static_cast<size_t> (bytes - 1));
        return result;
    }
} // namespace

PowerInfo queryPowerInfo()
{
    PowerInfo info;

    SYSTEM_POWER_STATUS status {};
    if (GetSystemPowerStatus (&status) != 0)
    {
        if (status.ACLineStatus == 0)
            info.source = "battery";
        else if (status.ACLineStatus == 1)
            info.source = "AC";
    }

    GUID* active = nullptr;
    if (PowerGetActiveScheme (nullptr, &active) == ERROR_SUCCESS && active != nullptr)
    {
        DWORD size = 0;
        if (PowerReadFriendlyName (nullptr, active, nullptr, nullptr, nullptr, &size) == ERROR_SUCCESS && size > 0)
        {
            std::vector<UCHAR> buffer (size + sizeof (wchar_t), 0);
            if (PowerReadFriendlyName (nullptr, active, nullptr, nullptr, buffer.data(), &size) == ERROR_SUCCESS)
            {
                const auto name = toUtf8 (reinterpret_cast<const wchar_t*> (buffer.data()));
                if (! name.empty())
                    info.plan = name;
            }
        }

        LocalFree (active);
    }

    return info;
}

bool isRealtimePacingSupported() noexcept
{
    return true;
}

bool beginRealtimePacing (std::string& description)
{
    if (pacingActive)
        return true;

    pacingTimer = CreateWaitableTimerExW (nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
    if (pacingTimer != nullptr)
    {
        description = "high-resolution waitable timer";
    }
    else
    {
        timerPeriodSet = timeBeginPeriod (1) == TIMERR_NOERROR;
        description = timerPeriodSet ? "timeBeginPeriod(1) + Sleep(1)" : "Sleep(1) (timeBeginPeriod failed)";
    }

    const auto thread = GetCurrentThread();
    previousPriority = GetThreadPriority (thread);
    priorityChanged = SetThreadPriority (thread, THREAD_PRIORITY_TIME_CRITICAL) != 0;
    description += priorityChanged ? ", priority TIME_CRITICAL" : ", priority unchanged (SetThreadPriority failed)";

    DWORD taskIndex = 0;
    mmcssHandle = AvSetMmThreadCharacteristicsW (L"Pro Audio", &taskIndex);
    if (mmcssHandle != nullptr)
        description += ", MMCSS Pro Audio";
    else
        description += ", MMCSS failed (error " + std::to_string (GetLastError()) + ")";

    pacingActive = true;
    return true;
}

void sleepUntil (std::chrono::steady_clock::time_point deadline)
{
    using namespace std::chrono;

    for (;;)
    {
        const auto now = steady_clock::now();
        if (now >= deadline)
            return;

        const auto remaining = duration_cast<nanoseconds> (deadline - now).count();

        if (pacingTimer != nullptr)
        {
            // Relative due time in 100 ns units (negative = relative).
            LARGE_INTEGER due {};
            due.QuadPart = -std::max<long long> (1, remaining / 100);
            if (SetWaitableTimer (pacingTimer, &due, 0, nullptr, nullptr, FALSE) == 0)
                return;
            WaitForSingleObject (pacingTimer, INFINITE);
        }
        else
        {
            const auto milliseconds = std::max<long long> (1, remaining / 1000000);
            Sleep (static_cast<DWORD> (milliseconds));
        }
    }
}

void endRealtimePacing()
{
    if (! pacingActive)
        return;

    if (mmcssHandle != nullptr)
    {
        AvRevertMmThreadCharacteristics (mmcssHandle);
        mmcssHandle = nullptr;
    }

    if (priorityChanged)
    {
        SetThreadPriority (GetCurrentThread(), previousPriority);
        priorityChanged = false;
    }

    if (timerPeriodSet)
    {
        timeEndPeriod (1);
        timerPeriodSet = false;
    }

    if (pacingTimer != nullptr)
    {
        CloseHandle (pacingTimer);
        pacingTimer = nullptr;
    }

    pacingActive = false;
}
} // namespace replay

#else

 #include <thread>

namespace replay
{
PowerInfo queryPowerInfo()
{
    return {};
}

bool isRealtimePacingSupported() noexcept
{
    return false;
}

bool beginRealtimePacing (std::string& description)
{
    description = "unsupported on this platform";
    return false;
}

void sleepUntil (std::chrono::steady_clock::time_point deadline)
{
    std::this_thread::sleep_until (deadline);
}

void endRealtimePacing()
{
}
} // namespace replay

#endif
