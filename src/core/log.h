#pragma once

#include <windows.h>

#include <cstdarg>
#include <cstdio>
#include <string>

inline void rlog(const char* fmt, ...)
{
    static SRWLOCK lock = SRWLOCK_INIT;

    wchar_t path[MAX_PATH]{};
    if (!GetModuleFileNameW(nullptr, path, MAX_PATH))
        return;

    std::wstring file(path);
    const std::size_t cut = file.find_last_of(L"\\/");
    if (cut == std::wstring::npos)
        return;
    file.erase(cut + 1);
    file += L"Monarch-ext-Robrun.log";

    AcquireSRWLockExclusive(&lock);

    FILE* f = nullptr;
    if (_wfopen_s(&f, file.c_str(), L"a") == 0 && f)
    {
        SYSTEMTIME st{};
        GetLocalTime(&st);
        std::fprintf(f, "[%02u:%02u:%02u.%03u] ", st.wHour, st.wMinute, st.wSecond, st.wMilliseconds);

        va_list args;
        va_start(args, fmt);
        std::vfprintf(f, fmt, args);
        va_end(args);

        std::fputc('\n', f);
        std::fflush(f);
        std::fclose(f);
    }

    ReleaseSRWLockExclusive(&lock);
}
