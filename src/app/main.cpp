#include <windows.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <string>
#include <thread>

#include "features/cache.h"
#include "menu/menu.h"
#include "overlay/overlay.h"
#include "core/log.h"
#include "core/timing.h"

bool g_menuOpen = false;

namespace
{
    std::atomic<bool> g_consoleRunning{ true };

    void enable_vt()
    {
        HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
        DWORD mode = 0;
        if (GetConsoleMode(out, &mode))
            SetConsoleMode(out, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
    }

    void draw_table(const cache::snapshot& snap)
    {
        std::printf("\x1b[H\x1b[K");

        if (!snap.ready)
        {
            std::printf("\x1b[90m[%s]\x1b[0m\n\x1b[J", snap.status.c_str());
            std::fflush(stdout);
            return;
        }

        std::printf("\x1b[97mMonarch-ext-Robrun\x1b[0m  \x1b[90mplayers\x1b[0m %zu"
                    "   \x1b[90mbuild\x1b[0m %s\x1b[K\n",
                    snap.players.size(), snap.build.c_str());

        std::printf("\x1b[90m###  %-24s %10s %10s %10s %8s\x1b[0m\x1b[K\n",
                    "name", "x", "y", "z", "dist");

        std::size_t index = 0;
        for (const cache::entity& e : snap.players)
        {
            ++index;

            if (!e.has_position)
            {
                std::printf("\x1b[90m%c%3zu %-24s %10s %10s %10s %8s\x1b[0m\x1b[K\n",
                            e.is_local ? '*' : ' ', index,
                            e.name[0] ? e.name : "-", "-", "-", "-", "no pos");
                continue;
            }

            std::printf("%c%3zu %-24s %10.2f %10.2f %10.2f %8.1f\x1b[K\n",
                        e.is_local ? '*' : ' ', index,
                        e.name[0] ? e.name : "-",
                        e.position.x, e.position.y, e.position.z, e.distance);
        }

        std::printf("\x1b[J");
        std::fflush(stdout);
    }

    void console_loop()
    {
        enable_vt();
        std::printf("\x1b[2J\x1b[H");

        std::uint64_t seen = 0;
        std::uint64_t last_draw = 0;

        while (g_consoleRunning.load(std::memory_order_relaxed))
        {
            const auto snap = cache::get();

            const std::uint64_t now_ms = GetTickCount64();
            if (snap && snap->sequence != seen && now_ms - last_draw >= 100)
            {
                seen = snap->sequence;
                last_draw = now_ms;
                draw_table(*snap);
            }

            precise_wait_us(100000);
        }
    }
}

int main(int argc, char** argv)
{
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

    HANDLE single = CreateMutexW(nullptr, FALSE, L"Global\\MonarchExtRobrunSingleton");
    if (single && GetLastError() == ERROR_ALREADY_EXISTS)
        return 0;

    if (argc > 1 && std::strcmp(argv[1], "--probe") == 0)
    {
        process_memory probe;
        const bool ok = probe.attach(L"ROB RUN.exe");
        rlog("probe: attach=%d", ok ? 1 : 0);
        MessageBoxA(nullptr, ok ? "Process attach: OK" : "Process attach: failed",
                    "Monarch probe", ok ? MB_ICONINFORMATION : MB_ICONERROR);
        return ok ? 0 : 1;
    }

    OverlayConfig cfg;
    cfg.windowTitle = L" ";

    bool show_console = false;
    for (int i = 1; i < argc; ++i)
    {
        if (std::strcmp(argv[i], "--layered") == 0)
            cfg.preferLayered = true;
        else if (std::strcmp(argv[i], "--console") == 0)
            show_console = true;
    }

    if (show_console)
    {
        if (AllocConsole())
        {
            FILE* f = nullptr;
            freopen_s(&f, "CONOUT$", "w", stdout);
            freopen_s(&f, "CONOUT$", "w", stderr);
            freopen_s(&f, "CONIN$", "r", stdin);
        }
    }

    rlog("app: start layered=%d console=%d", cfg.preferLayered ? 1 : 0, show_console ? 1 : 0);

    Overlay overlay(cfg);
    if (!overlay.Initialize())
    {
        rlog("app: overlay init failed");
        MessageBoxA(nullptr, "Overlay Initialize failed.", "Monarch-ext-Robrun", MB_ICONERROR);
        return 1;
    }

    Overlay::SetMenuOpen(false);

    cache::start();

    overlay.SetRenderCallback([](ImDrawList* dl, int w, int h, float fps, bool menuOpen) {
        (void)fps;
        Menu::RenderOverlays(dl, w, h);
        Menu::RenderMenu(menuOpen);
    });

    std::thread console;
    if (show_console)
        console = std::thread(console_loop);

    overlay.Run();

    g_consoleRunning = false;

    if (console.joinable())
        console.join();

    cache::stop();
    return 0;
}
