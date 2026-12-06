#pragma once
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

#include "scatter.h"

inline bool valid_addr(std::uint64_t a)
{
    return a >= 0x10000 && a < 0x7FFFFFFFFFFFull && (a & 7) == 0;
}

inline bool in_module(std::uint64_t p, std::uint64_t base, std::uint64_t size)
{
    return base != 0 && p >= base && p < base + size;
}

class process_memory final
{
public:
    bool attach(const wchar_t* process_name);
    void detach();

    bool attached() const { return pid_ != 0 && handle_ != nullptr; }
    std::uint32_t pid() const { return pid_; }
    std::uint64_t base() const { return base_; }
    std::uint64_t game_assembly() const { return ga_; }
    std::uint64_t module(std::string_view name) const;

    bool read_raw(std::uint64_t address, void* dst, std::size_t size) const;
    bool write_raw(std::uint64_t address, const void* src, std::size_t size) const;
    bool read_scatter(std::span<const BASE_SCATTER_SPAN> spans, void* out, std::size_t out_size) const;

    template <typename T>
    T read(std::uint64_t address) const
    {
        T out{};
        read_raw(address, &out, sizeof(T));
        return out;
    }

    template <typename T>
    bool write(std::uint64_t address, const T& value) const
    {
        return write_raw(address, &value, sizeof(T));
    }

private:
    bool open_target(std::uint32_t pid);
    std::uint64_t module_toolhelp(const wchar_t* name) const;

    HANDLE handle_{ nullptr };
    std::uint32_t pid_{ 0 };
    std::uint64_t base_{ 0 };
    std::uint64_t ga_{ 0 };
};

extern process_memory mem;
