#pragma once

#include <windows.h>
#include <intrin.h>

#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 0x00000002
#endif

inline void precise_wait_us(long long us)
{
    if (us <= 0)
        return;

    static thread_local HANDLE timer = CreateWaitableTimerExW(nullptr, nullptr,
                                                              CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,
                                                              TIMER_ALL_ACCESS);
    if (timer)
    {
        LARGE_INTEGER due{};
        due.QuadPart = -(us * 10);
        if (SetWaitableTimer(timer, &due, 0, nullptr, nullptr, FALSE))
        {
            WaitForSingleObject(timer, INFINITE);
            return;
        }
    }

    if (us > 2000)
    {
        Sleep(static_cast<DWORD>((us - 1500) / 1000));
        us = 1500;
    }

    LARGE_INTEGER freq{}, start{}, now{};
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&start);
    for (;;)
    {
        _mm_pause();
        QueryPerformanceCounter(&now);
        if ((now.QuadPart - start.QuadPart) * 1000000LL >= us * freq.QuadPart)
            break;
    }
}
