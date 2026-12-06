#include "memory.h"

#include "log.h"

#include <cstring>
#include <mutex>
#include <tlhelp32.h>

extern "C" void Rax_SetSsns(unsigned long read_ssn, unsigned long write_ssn);
extern "C" long Rax_ReadVirtualMemory(void* process, void* base, void* buffer,
                                      std::size_t size, std::size_t* read);
extern "C" long Rax_WriteVirtualMemory(void* process, void* base, const void* buffer,
                                       std::size_t size, std::size_t* written);

namespace
{

std::recursive_mutex g_io_mutex;

std::uint32_t resolve_ssn(const char* name)
{
    static const HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
    if (!ntdll)
        return 0;

    const auto* p = reinterpret_cast<const unsigned char*>(GetProcAddress(ntdll, name));
    if (!p || p[0] != 0x4C || p[1] != 0x8B || p[2] != 0xD1 || p[3] != 0xB8)
        return 0;

    std::uint32_t ssn = 0;
    std::memcpy(&ssn, p + 4, sizeof(ssn));
    return ssn;
}

bool ensure_ssns()
{
    static const bool ready = []
    {
        const std::uint32_t rd = resolve_ssn("NtReadVirtualMemory");
        const std::uint32_t wr = resolve_ssn("NtWriteVirtualMemory");
        if (!rd || !wr)
            return false;

        Rax_SetSsns(rd, wr);
        return true;
    }();

    return ready;
}

std::uint32_t find_pid(const wchar_t* process_name)
{
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE)
        return 0;

    PROCESSENTRY32W pe{};
    pe.dwSize = sizeof(pe);

    std::uint32_t found = 0;
    if (Process32FirstW(snap, &pe))
    {
        do
        {
            if (lstrcmpiW(pe.szExeFile, process_name) == 0)
            {
                found = pe.th32ProcessID;
                break;
            }
        } while (Process32NextW(snap, &pe));
    }

    CloseHandle(snap);
    return found;
}

}

process_memory mem;

bool process_memory::attach(const wchar_t* process_name)
{
    detach();

    const std::uint32_t pid = find_pid(process_name);
    if (pid == 0)
        return false;

    if (!open_target(pid))
        return false;

    base_ = module_toolhelp(L"ROB RUN.exe");
    ga_ = module_toolhelp(L"GameAssembly.dll");

    pid_ = pid;
    rlog("mem: attached pid=%u base=0x%llX ga=0x%llX",
         pid,
         static_cast<unsigned long long>(base_),
         static_cast<unsigned long long>(ga_));
    return true;
}

void process_memory::detach()
{
    if (handle_)
    {
        CloseHandle(handle_);
        handle_ = nullptr;
    }

    pid_ = 0;
    base_ = 0;
    ga_ = 0;
}

bool process_memory::open_target(std::uint32_t pid)
{
    handle_ = OpenProcess(PROCESS_VM_READ | PROCESS_VM_WRITE | PROCESS_VM_OPERATION |
                          PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    return handle_ != nullptr;
}

std::uint64_t process_memory::module_toolhelp(const wchar_t* name) const
{
    if (!pid_)
        return 0;

    HANDLE mods = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, pid_);
    if (mods == INVALID_HANDLE_VALUE)
        return 0;

    MODULEENTRY32W me{};
    me.dwSize = sizeof(me);

    std::uint64_t found = 0;
    if (Module32FirstW(mods, &me))
    {
        do
        {
            if (lstrcmpiW(me.szModule, name) == 0)
            {
                found = reinterpret_cast<std::uint64_t>(me.modBaseAddr);
                break;
            }
        } while (Module32NextW(mods, &me));
    }

    CloseHandle(mods);
    return found;
}

std::uint64_t process_memory::module(std::string_view name) const
{
    if (!pid_)
        return 0;

    if (name == "GameAssembly.dll")
        return ga_;

    const std::wstring wide(name.begin(), name.end());
    return module_toolhelp(wide.c_str());
}

bool process_memory::read_raw(std::uint64_t address, void* dst, std::size_t size) const
{
    if (!attached() || address < 0x10000 || address >= 0x7FFFFFFFFFFFull ||
        dst == nullptr || size == 0 || address + size < address)
    {
        return false;
    }

    std::lock_guard lock(g_io_mutex);

    if (ensure_ssns())
        return Rax_ReadVirtualMemory(handle_, reinterpret_cast<void*>(address), dst, size, nullptr) == 0;

    auto* out = static_cast<std::uint8_t*>(dst);
    std::size_t left = size;
    std::uint64_t at = address;

    while (left)
    {
        const std::size_t to_page = 0x1000 - static_cast<std::size_t>(at & 0xFFF);
        const std::size_t chunk = left < to_page ? left : to_page;
        SIZE_T got = 0;
        if (!ReadProcessMemory(handle_, reinterpret_cast<LPCVOID>(at), out, chunk, &got) ||
            got != chunk)
        {
            return false;
        }
        at += chunk;
        out += chunk;
        left -= chunk;
    }

    return true;
}

bool process_memory::write_raw(std::uint64_t address, const void* src, std::size_t size) const
{
    if (!attached() || address < 0x10000 || address >= 0x7FFFFFFFFFFFull ||
        src == nullptr || size == 0 || address + size < address)
    {
        return false;
    }

    std::lock_guard lock(g_io_mutex);

    if (ensure_ssns())
        return Rax_WriteVirtualMemory(handle_, reinterpret_cast<void*>(address), src, size, nullptr) == 0;

    SIZE_T written = 0;
    return WriteProcessMemory(handle_, reinterpret_cast<LPVOID>(address), src, size, &written) &&
           written == size;
}

bool process_memory::read_scatter(std::span<const BASE_SCATTER_SPAN> spans, void* out,
                                  std::size_t out_size) const
{
    if (!attached() || spans.empty() || out == nullptr || out_size == 0)
        return false;

    std::lock_guard lock(g_io_mutex);

    auto* bytes = static_cast<std::uint8_t*>(out);
    for (const BASE_SCATTER_SPAN& span : spans)
    {
        if (span.offset > out_size || span.size > out_size - span.offset)
            return false;
        if (!read_raw(span.address, bytes + span.offset, span.size))
            std::memset(bytes + span.offset, 0, span.size);
    }

    return true;
}
