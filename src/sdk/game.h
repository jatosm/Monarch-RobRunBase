#pragma once
#include <cstdint>
#include <string>

namespace game
{
    struct roots final
    {
        std::uint64_t unity_entry{ 0 };
        std::uint64_t game{ 0 };
        std::uint64_t game_model{ 0 };
        std::uint64_t battle{ 0 };
        std::uint64_t entities{ 0 };
        std::uint64_t world{ 0 };
        std::uint64_t camera{ 0 };
        std::uint64_t local{ 0 };
        bool in_session{ false };
    };

    bool class_named(std::uint64_t object, const char* want);
    bool object_valid(std::uint64_t object);
    std::string class_name_of(std::uint64_t object);

    std::uint64_t find_unity_entry(std::uint64_t unity_player_base);
    void debug_probe();
    bool resolve_roots(roots& out, std::uint64_t unity_entry = 0);

    extern bool debug_chain;
}
