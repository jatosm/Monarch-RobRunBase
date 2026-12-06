#pragma once
#include <cstdint>
#include <string_view>

namespace off
{

    inline constexpr std::string_view build = "0.7.3.407136029";

    inline constexpr wchar_t process_name[] = L"ROB RUN.exe";
    inline constexpr std::string_view game_assembly = "GameAssembly.dll";
    inline constexpr std::string_view unity_player = "UnityPlayer.dll";

    inline constexpr std::uint64_t unity_gom_rva = 0x2277BB8;
    inline constexpr std::uint64_t unity_type_table_rva = 0x2230768;

    inline constexpr std::uint64_t klass_name = 0x10;

    namespace entry
    {
        inline constexpr std::uint64_t game = 0x28;
    }

    namespace game
    {
        inline constexpr std::uint64_t updaters = 0x20;
        inline constexpr std::uint64_t game_model = 0xD8;
        inline constexpr std::uint64_t game_model_alt = 0xD0;
    }

    namespace game_model
    {
        inline constexpr std::uint64_t battle = 0x10;
    }

    namespace battle
    {
        inline constexpr std::uint64_t entities = 0x90;
        inline constexpr std::uint64_t camera = 0x358;
        inline constexpr std::uint64_t world_alt = 0x518;
        inline constexpr std::uint64_t rotation_input = 0x40;
        inline constexpr std::uint64_t aim_target = 0x198;
        inline constexpr std::uint64_t input = 0x50;
        inline constexpr std::uint64_t shot_auto = 0x1F8;
        inline constexpr std::uint64_t shot_single = 0x200;
    }

    namespace entities
    {
        inline constexpr std::uint64_t models = 0x50;
        inline constexpr std::uint64_t world = 0x60;
        inline constexpr std::uint64_t player = 0xD0;
        inline constexpr std::uint64_t player_server = 0x20;
    }

    namespace shot
    {
        inline constexpr std::uint64_t look = 0x20;
    }

    namespace weapon
    {
        inline constexpr std::uint64_t in_hands = 0x170;
        inline constexpr std::uint64_t wrap = 0x10;
        inline constexpr std::uint64_t data = 0x10;
        inline constexpr std::uint64_t weapon_fn = 0x50;
        inline constexpr std::uint64_t spread_fn = 0x70;
        inline constexpr std::uint64_t spread_value = 0x20;
    }

    namespace spread
    {
        inline constexpr std::uint64_t private_off = 0x10;
        inline constexpr std::uint64_t model = 0x220;
        inline constexpr std::uint64_t radius = 0x14;
        inline constexpr std::uint64_t off_x = 0x20;
        inline constexpr std::uint64_t off_y = 0x24;
        inline constexpr std::uint64_t state = 0x18;
        inline constexpr std::uint64_t state_min = 0x10;
        inline constexpr std::uint64_t state_max = 0x14;
    }

    namespace item
    {
        inline constexpr std::uint64_t hands = 0x170;
        inline constexpr std::uint64_t wrap = 0x10;
        inline constexpr std::uint64_t data = 0x10;
        inline constexpr std::uint64_t string_value = 0x18;
        inline constexpr std::uint64_t ident = 0x10;
    }

    namespace code
    {
        inline constexpr std::uint64_t recoil = 0xB248D0;
        inline constexpr std::uint64_t look_skip = 0xAA00B6;
        inline constexpr std::uint64_t store_manual = 0xAA021D;
        inline constexpr std::uint64_t store_auto = 0xA914E7;
        inline constexpr std::uint64_t cur_xy_manual = 0xAA01E0;
        inline constexpr std::uint64_t cur_z_manual = 0xAA01E9;
        inline constexpr std::uint64_t prev_xy_manual = 0xAA01F2;
        inline constexpr std::uint64_t prev_z_manual = 0xAA01FB;
        inline constexpr std::uint64_t cur_xy_auto = 0xA914A1;
        inline constexpr std::uint64_t cur_z_auto = 0xA914AA;
        inline constexpr std::uint64_t prev_xy_auto = 0xA914B3;
        inline constexpr std::uint64_t prev_z_auto = 0xA914BC;
    }

    namespace entity_model
    {
        inline constexpr std::uint64_t client = 0x20;
    }

    namespace client
    {
        inline constexpr std::uint64_t set_move = 0x30;
    }

    namespace set_move
    {
        inline constexpr std::uint64_t x = 0x10;
    }

    namespace world
    {
        inline constexpr std::uint64_t characters = 0x18;
        inline constexpr std::uint64_t containers = 0x20;
        inline constexpr std::uint64_t loots = 0x38;
        inline constexpr std::uint64_t vehicles = 0x58;
        inline constexpr std::uint64_t cars = 0x60;
        inline constexpr std::uint64_t helicopters = 0x68;
        inline constexpr std::uint64_t hide_objects = 0x1B0;
    }

    namespace dict
    {
        inline constexpr std::uint64_t entries = 0x18;
        inline constexpr std::uint64_t count = 0x20;
        inline constexpr std::uint64_t array_data = 0x20;
        inline constexpr std::uint64_t entry_stride = 0x18;
        inline constexpr std::uint64_t entry_value = 0x10;
    }

    namespace cmcore
    {
        inline constexpr std::uint64_t typeinfo = 136249544;
        inline constexpr std::uint64_t statics = 184;
        inline constexpr std::uint64_t instance = 8;
        inline constexpr std::uint64_t brains = 16;
        inline constexpr std::uint64_t list_items = 16;
        inline constexpr std::uint64_t list_size = 24;
        inline constexpr std::uint64_t arr_data = 32;
        inline constexpr std::uint64_t brain_cam = 80;
        inline constexpr std::uint64_t cached_ptr = 16;
        inline constexpr std::uint64_t cam_fov = 368;

        inline constexpr std::uint64_t native_view = 0x70;
        inline constexpr std::uint64_t native_proj = 0xB0;
    }

    namespace chr
    {
        inline constexpr std::uint64_t private_model = 0x10;
        inline constexpr std::uint64_t id = 0x38;
        inline constexpr std::uint64_t data = 0x40;
        inline constexpr std::uint64_t transform = 0x58;
        inline constexpr std::uint64_t replicated = 0x60;
        inline constexpr std::uint64_t config = 0x48;
        inline constexpr std::uint64_t replicated_pos = 0x10;
        inline constexpr std::uint64_t cfg_physics = 0x18;
        inline constexpr std::uint64_t cfg_radius = 0x18;
        inline constexpr std::uint64_t cfg_stand = 0x1C;
        inline constexpr std::uint64_t cfg_crouch = 0x20;
        inline constexpr std::uint64_t look = 0x70;
        inline constexpr std::uint64_t velocity = 0xB8;
        inline constexpr std::uint64_t is_dead = 0xF0;
        inline constexpr std::uint64_t skeleton = 0x138;
        inline constexpr std::uint64_t weapon = 0x150;
        inline constexpr std::uint64_t crouch = 0x160;
        inline constexpr std::uint64_t crouch_flag = 0x10;
        inline constexpr std::uint64_t nickname = 0x1C0;
        inline constexpr std::uint64_t in_vehicle = 0x1D0;
        inline constexpr std::uint64_t state = 0x1E8;
        inline constexpr std::uint64_t stance = 0x1F8;
        inline constexpr std::uint64_t role = 0x210;
        inline constexpr std::uint64_t player_battle = 0x260;
        inline constexpr std::uint64_t knockdown = 0x2D8;
        inline constexpr std::uint64_t knockdown_end = 0x10;
        inline constexpr std::uint64_t knockdown_phase = 0x18;
        inline constexpr std::uint64_t arrest = 0x250;
        inline constexpr std::uint64_t arrest_state = 0x10;

        inline constexpr std::uint32_t slice = 0x2B0;
    }

    namespace flag
    {
        inline constexpr std::uint64_t sprint = 0x148;
        inline constexpr std::uint64_t reload = 0x158;
        inline constexpr std::uint64_t armor = 0x1B8;
        inline constexpr std::uint64_t vehicle = 0x1C8;
        inline constexpr std::uint64_t melee = 0x288;
        inline constexpr std::uint64_t inv_entry = 0x10;
        inline constexpr std::uint64_t inv_slot = 0x08;
        inline constexpr std::uint64_t surrender = 0x70;
        inline constexpr std::uint64_t knock = chr::knockdown;
        inline constexpr std::uint64_t knock_end = chr::knockdown_end;
        inline constexpr std::uint64_t knock_phase = chr::knockdown_phase;
        inline constexpr std::uint64_t arr_state = chr::arrest_state;
    }

    namespace private_model
    {
        inline constexpr std::uint64_t health = 0x1B0;
        inline constexpr std::uint64_t armor = 0x178;
        inline constexpr std::uint64_t inventory = 0x150;
    }

    namespace health
    {
        inline constexpr std::uint64_t amount = 0x10;
        inline constexpr std::uint64_t dead = 0x18;
        inline constexpr std::uint64_t max = 0x20;
    }

    namespace primitive
    {
        inline constexpr std::uint64_t data = 0x10;
        inline constexpr std::uint64_t value = 0x18;
    }

    namespace transform
    {
        inline constexpr std::uint64_t x = 0x10;
        inline constexpr std::uint64_t y = 0x14;
        inline constexpr std::uint64_t z = 0x18;
        inline constexpr std::uint64_t yaw = 0x20;

        inline constexpr std::uint64_t px = 0x10;
        inline constexpr std::uint64_t py = 0x18;
        inline constexpr std::uint64_t pz = 0x20;
    }

    namespace camera
    {
        inline constexpr std::uint64_t position = 0x10;
        inline constexpr std::uint64_t orientation = 0x1C;
        inline constexpr std::uint64_t forward = 0x3C;
        inline constexpr std::uint64_t right = 0x48;
        inline constexpr std::uint64_t up = 0x54;
        inline constexpr std::uint64_t distance = 0x60;
    }

    namespace input
    {
        inline constexpr std::uint64_t yaw = 0x10;
        inline constexpr std::uint64_t pitch = 0x14;
        inline constexpr std::uint64_t roll = 0x18;
        inline constexpr std::uint64_t look = 0x18;
        inline constexpr std::uint64_t look_changed = 0x32;
        inline constexpr std::uint64_t shot_look = 0x38;
    }

    namespace str
    {
        inline constexpr std::uint64_t length = 0x10;
        inline constexpr std::uint64_t chars = 0x14;
    }

    namespace slot
    {
        inline constexpr std::uint64_t nickname = 0x20;
        inline constexpr std::uint64_t data = 0x10;
        inline constexpr std::uint64_t nick_prim = 0x30;
    }

    namespace updater
    {
        inline constexpr std::uint64_t screen_current = 0x50;
        inline constexpr std::uint64_t screen_inner = 0x18;
        inline constexpr std::uint64_t battle_entities = 0x90;
        inline constexpr std::uint64_t battle_model = 0x70;
        inline constexpr std::uint64_t char_views = 0x110;
    }

    namespace view
    {
        inline constexpr std::uint64_t head_pos = 0xE8;
    }

    namespace bone
    {
        inline constexpr std::uint64_t tr_hier = 0x28;
        inline constexpr std::uint64_t tr_index = 0x30;
        inline constexpr std::uint64_t hier_node_cap = 0x10;
        inline constexpr std::uint64_t hier_trs = 0x18;
        inline constexpr std::uint64_t hier_parents = 0x20;
        inline constexpr std::uint64_t hier_count = 0x28;
        inline constexpr std::uint64_t hier_ptrs = 0x30;
        inline constexpr std::uint32_t trs_stride = 0x30;
    }

    namespace role
    {
        inline constexpr std::uint64_t id = 0x10;
        inline constexpr std::uint64_t index = 0x18;
    }

    namespace tdi
    {
        inline constexpr std::uint32_t unity_entry = 29368;
        inline constexpr std::uint32_t game = 29399;
        inline constexpr std::uint32_t game_model = 29400;
        inline constexpr std::uint32_t battle_model = 5526;
        inline constexpr std::uint32_t battle_entities = 5516;
        inline constexpr std::uint32_t world_entities = 3345;
        inline constexpr std::uint32_t battle_camera = 7892;
        inline constexpr std::uint32_t battle_character = 4319;
        inline constexpr std::uint32_t player_entity = 8696;
    }
}
