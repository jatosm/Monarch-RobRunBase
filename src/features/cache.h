#pragma once
#include <atomic>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "sdk/types.h"

namespace cache
{
    using rust::vector3;

    enum entity_flags : unsigned
    {
        flag_reload = 1u << 0,
        flag_knocked = 1u << 1,
        flag_cuffing = 1u << 2,
        flag_cuffed = 1u << 3,
        flag_surrender = 1u << 4,
        flag_sprint = 1u << 5,
        flag_crouch = 1u << 6,
        flag_vehicle = 1u << 7,
        flag_armor = 1u << 8,
        flag_melee = 1u << 9,
        flag_arrest = 1u << 10,
        flag_all = (1u << 11) - 1u
    };

    struct entity final
    {
        std::int32_t id{ 0 };
        std::uint64_t address{ 0 };
        std::uint64_t model{ 0 };

        char name[32]{};
        char item[40]{};
        char role[16]{};
        bool role_known{ false };
        std::uint64_t velocity_model{ 0 };
        vector3 position{};
        vector3 velocity{};
        vector3 head{};
        vector3 pelvis{};

        static constexpr int bone_count = 19;
        float bones[bone_count][3]{};
        std::int8_t bone_parent[bone_count]{};
        std::uint32_t bone_mask{ 0 };

        float health{ 0.0f };
        float max_health{ 0.0f };
        float distance{ 0.0f };
        float distance_to_eye{ 0.0f };
        float height{ 1.75f };

        std::uint64_t flags{ 0 };
        bool sleeping{ false };
        bool wounded{ false };
        bool is_local{ false };
        bool has_position{ false };
        bool has_head{ false };
        bool dead{ false };
        bool knocked{ false };

        int kind{ 0 };
        int role_id{ 0 };
        char prefab[32]{};
    };

    struct hide_spot final
    {
        vector3 position{};
        bool occupied{ false };
    };

    struct snapshot final
    {
        bool ready{ false };
        std::string status{ "waiting for ROB RUN.exe" };
        std::string build;

        std::uint64_t game_assembly{ 0 };
        std::uint64_t battle{ 0 };
        std::uint64_t sequence{ 0 };
        std::uint64_t time_ms{ 0 };

        bool has_camera{ false };
        float cam_pos[3]{};
        float cam_fwd[3]{};
        float cam_right[3]{};
        float cam_up[3]{};
        float fov{ 65.0f };

        bool has_matrix{ false };
        float view[16]{};
        float proj[16]{};

        entity local_entity{};
        std::vector<entity> players;
        std::vector<hide_spot> hides;

        static constexpr int team_max = 24;
        int team_ids[team_max]{};
        int team_count{ 0 };

        bool is_teammate(int id) const
        {
            if (!id)
                return false;
            for (int i = 0; i < team_count; ++i)
                if (team_ids[i] == id)
                    return true;
            return false;
        }
    };

    std::shared_ptr<const snapshot> get();

    bool read_velocity(std::uint64_t model, vector3& out);

    bool read_view(float (&view)[16], float aspect);
    bool game_focused();
    bool capture_ui_foreground();
    std::uint32_t target_pid();

    void start();
    void stop();
}
