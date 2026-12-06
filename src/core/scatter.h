#pragma once

#include <cstddef>
#include <cstdint>

struct BASE_SCATTER_SPAN
{
    std::uint64_t address;
    std::uint32_t size;
    std::uint32_t offset;
};

constexpr std::size_t BASE_MAX_SCATTER = 1024;
constexpr std::size_t BASE_MAX_COPY = 0x00100000u;
