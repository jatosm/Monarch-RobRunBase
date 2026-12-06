#include "cache.h"

#include "memory.h"
#include "offsets.h"
#include "timing.h"
#include "core/log.h"
#include "sdk/game.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <thread>
#include <unordered_map>
#include <vector>

namespace
{

    std::mutex publish_mtx;
    std::shared_ptr<const cache::snapshot> published{ std::make_shared<cache::snapshot>() };

    std::atomic<bool> running{ false };
    std::thread worker;

    constexpr int tick_ms = 120;
    constexpr int fast_ms = 5;

    std::uint64_t g_entry = 0;
    std::uint64_t g_entry_checked = 0;
    game::roots g_roots{};
    std::uint64_t g_roots_at = 0;

    struct roster_ent final
    {
        std::uint64_t character{ 0 };
        std::int32_t id{ 0 };
        std::uint64_t set_move{ 0 };
        std::uint64_t prim{ 0 };
        std::uint64_t transform{ 0 };
        std::uint64_t crouch_prim{ 0 };
        std::uint64_t dead_prim{ 0 };
        std::uint64_t view{ 0 };
        std::uint64_t head_native{ 0 };
        std::uint64_t hier{ 0 };
        std::uint64_t hier_trs{ 0 };
        std::vector<std::int32_t> head_chain;
        std::uint32_t head_max_idx{ 0 };
        bool head_contig{ false };

        struct bone_chain final
        {
            std::int32_t node[24]{};
            std::uint8_t len{ 0 };
            std::int8_t parent{ -1 };
        };
        bone_chain bones[19];
        std::uint32_t bone_max_idx{ 0 };
        bool bones_resolved{ false };

        float stand_height{ 1.75f };
        float crouch_height{ 1.25f };
        char name[32]{};
        char item[40]{};
        char role[16]{};
        bool name_resolved{ false };
        bool item_resolved{ false };
        bool role_resolved{ false };
        std::uint64_t role_at{ 0 };
        bool config_resolved{ false };
        std::uint64_t last_seen{ 0 };
    };

    std::unordered_map<std::uint64_t, roster_ent> g_meta;
    std::vector<roster_ent> g_roster;

    void read_role(std::uint64_t character, char (&out)[16]);
    bool resolve_bone_set(const std::int32_t* par, std::int32_t cnt, std::int32_t head, roster_ent& ent);
    bool scatter_chunked(const std::vector<BASE_SCATTER_SPAN>& spans, void* out, std::size_t out_size);

    int role_id_for(const char* role)
    {
        if (!role || !role[0])
            return 0;
        if (std::strcmp(role, "Cop") == 0)
            return 1;
        if (std::strcmp(role, "Robber") == 0)
            return 2;
        return 3;
    }

    bool wide_eq(const wchar_t* w, int len, const char* want)
    {
        if (len < 1 || len > 24)
            return false;
        int i = 0;
        for (; want[i]; ++i)
        {
            if (i >= len || w[i] != (wchar_t)want[i])
                return false;
        }
        return i == len;
    }

    void resolve_knockdowns(cache::snapshot& snap)
    {
        static std::uint64_t last_at = 0;
        const std::uint64_t now = GetTickCount64();
        if (now - last_at < 200)
            return;
        last_at = now;

        const std::size_t n = std::min(g_roster.size(), snap.players.size());
        if (n == 0)
            return;

        static thread_local std::vector<BASE_SCATTER_SPAN> spans;
        struct roots_pair { std::uint64_t knock; std::uint64_t arrest; };
        std::vector<roots_pair> roots(n, roots_pair{});
        spans.clear();
        for (std::size_t i = 0; i < n; ++i)
        {
            const std::uint64_t ch = g_roster[i].character;
            if (!valid_addr(ch))
                continue;
            spans.push_back({ ch + off::chr::knockdown, 8, static_cast<std::uint32_t>(i * sizeof(roots_pair)) });
            spans.push_back({ ch + off::chr::arrest, 8, static_cast<std::uint32_t>(i * sizeof(roots_pair) + 8) });
        }
        if (spans.empty() || !scatter_chunked(spans, roots.data(), roots.size() * sizeof(roots_pair)))
            return;

        struct data_trip { std::uint64_t end_prim; std::uint64_t phase_data; std::uint64_t arrest_data; };
        std::vector<data_trip> trip(n, data_trip{});
        spans.clear();
        for (std::size_t i = 0; i < n; ++i)
        {
            if (valid_addr(roots[i].knock))
            {
                spans.push_back({ roots[i].knock + off::chr::knockdown_end, 8, static_cast<std::uint32_t>(i * sizeof(data_trip)) });
                spans.push_back({ roots[i].knock + off::chr::knockdown_phase, 8, static_cast<std::uint32_t>(i * sizeof(data_trip) + 8) });
            }
            if (valid_addr(roots[i].arrest))
                spans.push_back({ roots[i].arrest + off::chr::arrest_state, 8, static_cast<std::uint32_t>(i * sizeof(data_trip) + 16) });
        }
        if (spans.empty() || !scatter_chunked(spans, trip.data(), trip.size() * sizeof(data_trip)))
            return;

        struct vals { long long end_ts; std::uint64_t phase; std::uint64_t arrest; };
        std::vector<vals> v(n, vals{ 0, 0, 0 });
        spans.clear();
        for (std::size_t i = 0; i < n; ++i)
        {
            if (valid_addr(trip[i].end_prim))
                spans.push_back({ trip[i].end_prim + off::primitive::value, 8, static_cast<std::uint32_t>(i * sizeof(vals)) });
            if (valid_addr(trip[i].phase_data))
                spans.push_back({ trip[i].phase_data + off::primitive::value, 8, static_cast<std::uint32_t>(i * sizeof(vals) + 8) });
            if (valid_addr(trip[i].arrest_data))
                spans.push_back({ trip[i].arrest_data + off::primitive::value, 8, static_cast<std::uint32_t>(i * sizeof(vals) + 16) });
        }
        if (spans.empty() || !scatter_chunked(spans, v.data(), v.size() * sizeof(vals)))
            return;

        std::vector<std::uint64_t> strp(n * 2, 0);
        spans.clear();
        for (std::size_t i = 0; i < n; ++i)
        {
            if (valid_addr(v[i].phase))
                spans.push_back({ v[i].phase + off::role::id, 8, static_cast<std::uint32_t>(i * 16) });
            if (valid_addr(v[i].arrest))
                spans.push_back({ v[i].arrest + off::role::id, 8, static_cast<std::uint32_t>(i * 16 + 8) });
        }
        if (spans.empty() || !scatter_chunked(spans, strp.data(), strp.size() * 8))
            return;

        constexpr std::size_t k_str = 40;
        std::vector<unsigned char> text(n * 2 * k_str, 0);
        spans.clear();
        for (std::size_t i = 0; i < n; ++i)
        {
            for (int k = 0; k < 2; ++k)
            {
                const std::uint64_t p = strp[i * 2 + k];
                if (!valid_addr(p))
                    continue;
                spans.push_back({ p + off::str::length, static_cast<std::uint32_t>(k_str),
                                  static_cast<std::uint32_t>((i * 2 + k) * k_str) });
            }
        }
        if (spans.empty() || !scatter_chunked(spans, text.data(), text.size()))
            return;

        for (std::size_t i = 0; i < n; ++i)
        {
            bool knocked = false;
            const unsigned char* rec = text.data() + (i * 2) * k_str;
            const unsigned char* arr = text.data() + (i * 2 + 1) * k_str;

            std::int32_t len = 0;
            std::memcpy(&len, rec, 4);
            std::int32_t arr_len = 0;
            std::memcpy(&arr_len, arr, 4);

            const wchar_t* phase = reinterpret_cast<const wchar_t*>(rec + 4);
            const wchar_t* arrest = reinterpret_cast<const wchar_t*>(arr + 4);
            const bool getting_up = wide_eq(arrest, arr_len, "getting_up");

            if (wide_eq(phase, len, "knocked_out") && v[i].end_ts > 0 && !getting_up)
                knocked = true;

            snap.players[i].knocked = knocked;
        }
    }

    void resolve_flags(cache::snapshot& snap)
    {
        constexpr std::size_t k_max = 48;
        const std::size_t n = std::min(snap.players.size(), k_max);
        for (std::size_t i = 0; i < n; ++i)
            snap.players[i].flags = 0;
        if (n == 0)
            return;

        static thread_local std::vector<BASE_SCATTER_SPAN> spans;
        static thread_local std::vector<std::uint64_t> child;
        static thread_local std::vector<unsigned char> raw;
        static thread_local std::vector<unsigned char> val;
        static thread_local std::vector<std::uint64_t> prim;
        static thread_local std::vector<std::uint64_t> seat;
        static thread_local std::vector<std::uint64_t> kind;
        static thread_local std::vector<std::uint64_t> strp;
        static thread_local std::vector<std::int32_t> slen;
        static thread_local std::vector<wchar_t> sch;
        static thread_local std::vector<std::uint64_t> ends;
        static thread_local std::vector<long long> end_ts;

        constexpr std::uint64_t hop[8] = {
            off::flag::sprint, off::flag::reload, off::chr::crouch, off::flag::armor,
            off::flag::vehicle, off::chr::arrest, off::flag::melee, off::flag::knock
        };
        constexpr std::uint64_t inner[8] = {
            off::primitive::data, off::primitive::data, off::primitive::data,
            off::primitive::data, off::flag::inv_entry, off::flag::arr_state,
            off::primitive::data, off::flag::knock_phase
        };
        constexpr std::uint32_t width[8] = { 1, 8, 1, 1, 4, 8, 8, 8 };
        constexpr int k_stride = 72;

        child.assign(n * 8, 0);
        spans.clear();
        for (std::size_t i = 0; i < n; ++i)
        {
            const std::uint64_t model = snap.players[i].address;
            if (!valid_addr(model))
                continue;
            for (int k = 0; k < 8; ++k)
                spans.push_back({ model + hop[k], 8, static_cast<std::uint32_t>((i * 8 + k) * 8) });
        }
        if (spans.empty() || !scatter_chunked(spans, child.data(), child.size() * 8))
            return;

        raw.assign(n * k_stride, 0);
        spans.clear();
        for (std::size_t i = 0; i < n; ++i)
        {
            for (int k = 0; k < 8; ++k)
            {
                const std::uint64_t at = child[i * 8 + k];
                const std::uint32_t slot = static_cast<std::uint32_t>(i * k_stride + k * 8);
                if (at <= 0xffff)
                    continue;
                spans.push_back({ at + inner[k], 8, slot });
            }
            const std::uint64_t knock = child[i * 8 + 7];
            if (knock > 0xffff)
                spans.push_back({ knock + off::flag::surrender, 3, static_cast<std::uint32_t>(i * k_stride + 64) });
        }
        if (spans.empty() || !scatter_chunked(spans, raw.data(), raw.size()))
            return;

        val.assign(n * 64, 0);
        spans.clear();
        for (std::size_t i = 0; i < n; ++i)
        {
            for (int k = 0; k < 8; ++k)
            {
                std::uint64_t data = 0;
                std::memcpy(&data, raw.data() + i * k_stride + k * 8, sizeof(data));
                if (data <= 0xffff)
                    continue;
                spans.push_back({ data + off::primitive::value, width[k], static_cast<std::uint32_t>(i * 64 + k * 8) });
            }
        }
        if (!spans.empty() && !scatter_chunked(spans, val.data(), val.size()))
            return;

        prim.assign(n, 0);
        spans.clear();
        for (std::size_t i = 0; i < n; ++i)
        {
            const std::uint64_t inv = child[i * 8 + 4];
            if (inv > 0xffff)
                spans.push_back({ inv + off::flag::inv_entry + off::flag::inv_slot, 8, static_cast<std::uint32_t>(i * 8) });
        }
        if (!spans.empty())
            scatter_chunked(spans, prim.data(), prim.size() * 8);

        seat.assign(n, 0);
        spans.clear();
        for (std::size_t i = 0; i < n; ++i)
        {
            if (prim[i] > 0xffff)
                spans.push_back({ prim[i] + off::primitive::value, 8, static_cast<std::uint32_t>(i * 8) });
        }
        if (!spans.empty() && !scatter_chunked(spans, seat.data(), seat.size() * 8))
            seat.assign(n, 0);

        kind.assign(n * 3, 0);
        for (std::size_t i = 0; i < n; ++i)
        {
            std::memcpy(&kind[i * 3 + 0], val.data() + i * 64 + 8, 8);
            std::memcpy(&kind[i * 3 + 1], val.data() + i * 64 + 56, 8);
            std::memcpy(&kind[i * 3 + 2], val.data() + i * 64 + 40, 8);
        }

        strp.assign(n * 3, 0);
        spans.clear();
        for (std::size_t i = 0; i < n; ++i)
        {
            for (int k = 0; k < 3; ++k)
            {
                if (kind[i * 3 + k] > 0xffff)
                    spans.push_back({ kind[i * 3 + k] + off::role::id, 8, static_cast<std::uint32_t>((i * 3 + k) * 8) });
            }
        }
        if (!spans.empty())
            scatter_chunked(spans, strp.data(), strp.size() * 8);

        slen.assign(n * 3, 0);
        spans.clear();
        for (std::size_t i = 0; i < n; ++i)
        {
            for (int k = 0; k < 3; ++k)
            {
                if (strp[i * 3 + k] > 0xffff)
                    spans.push_back({ strp[i * 3 + k] + off::str::length, 4, static_cast<std::uint32_t>((i * 3 + k) * 4) });
            }
        }
        if (!spans.empty())
            scatter_chunked(spans, slen.data(), slen.size() * 4);

        sch.assign(n * 3 * 24, 0);
        spans.clear();
        for (std::size_t i = 0; i < n; ++i)
        {
            for (int k = 0; k < 3; ++k)
            {
                const std::int32_t len = slen[i * 3 + k];
                const std::uint64_t at = strp[i * 3 + k];
                if (len < 1 || len > 24 || at <= 0xffff)
                    continue;
                spans.push_back({ at + off::str::chars, static_cast<std::uint32_t>(len * 2), static_cast<std::uint32_t>((i * 3 + k) * 48) });
            }
        }
        if (!spans.empty())
            scatter_chunked(spans, sch.data(), sch.size() * sizeof(wchar_t));

        ends.assign(n, 0);
        spans.clear();
        for (std::size_t i = 0; i < n; ++i)
        {
            const std::uint64_t knock = child[i * 8 + 7];
            if (knock > 0xffff)
                spans.push_back({ knock + off::flag::knock_end, 8, static_cast<std::uint32_t>(i * 8) });
        }
        if (!spans.empty())
            scatter_chunked(spans, ends.data(), ends.size() * 8);

        end_ts.assign(n, 0);
        spans.clear();
        for (std::size_t i = 0; i < n; ++i)
        {
            if (ends[i] > 0xffff)
                spans.push_back({ ends[i] + off::primitive::value, 8, static_cast<std::uint32_t>(i * 8) });
        }
        if (!spans.empty())
            scatter_chunked(spans, end_ts.data(), end_ts.size() * 8);

        struct melee_seen { std::uint64_t model; long long hit; unsigned long long till; };
        static melee_seen seen[k_max]{};
        const unsigned long long now = GetTickCount64();

        auto same = [](const wchar_t* w, std::int32_t len, const char* want)
        {
            if (len < 1 || len > 24)
                return false;
            int i = 0;
            for (; want[i]; ++i)
            {
                if (i >= len || w[i] != static_cast<wchar_t>(want[i]))
                    return false;
            }
            return i == len;
        };

        for (std::size_t i = 0; i < n; ++i)
        {
            cache::entity& e = snap.players[i];
            unsigned f = 0;
            const unsigned char* mark = raw.data() + i * k_stride + 64;
            const wchar_t* weapon = sch.data() + (i * 3 + 0) * 24;
            const wchar_t* phase = sch.data() + (i * 3 + 1) * 24;
            const wchar_t* arrest = sch.data() + (i * 3 + 2) * 24;
            long long hit = 0;
            std::memcpy(&hit, val.data() + i * 64 + 48, sizeof(hit));

            if (same(phase, slen[i * 3 + 1], "knocked_out") && end_ts[i] > 0 &&
                !same(arrest, slen[i * 3 + 2], "getting_up") && val[i * 64] != 1 && seat[i] <= 0xffff)
                f |= cache::flag_knocked;
            if (same(weapon, slen[i * 3 + 0], "precast") || same(weapon, slen[i * 3 + 0], "cast"))
                f |= cache::flag_reload;
            if (same(arrest, slen[i * 3 + 2], "handcuff") || same(arrest, slen[i * 3 + 2], "arresting") ||
                same(arrest, slen[i * 3 + 2], "arresting_from_knockout") || same(arrest, slen[i * 3 + 2], "getting_up") ||
                same(arrest, slen[i * 3 + 2], "arrested"))
                f |= cache::flag_arrest;
            if (mark[1] == 1)
                f |= cache::flag_cuffing;
            if (mark[2] == 1)
                f |= cache::flag_cuffed;
            if (mark[0] == 1)
                f |= cache::flag_surrender;
            if (val[i * 64] == 1)
                f |= cache::flag_sprint;
            if (val[i * 64 + 16] == 1)
                f |= cache::flag_crouch;
            if (seat[i] > 0xffff)
                f |= cache::flag_vehicle;
            if (val[i * 64 + 24] == 1)
                f |= cache::flag_armor;

            int slot = -1;
            for (int s = 0; s < static_cast<int>(k_max); ++s)
            {
                if (seen[s].model == e.address)
                {
                    slot = s;
                    break;
                }
                if (slot < 0 && !seen[s].model)
                    slot = s;
            }
            if (slot >= 0)
            {
                if (seen[slot].model != e.address || seen[slot].hit != hit)
                {
                    seen[slot].model = e.address;
                    seen[slot].hit = hit;
                    seen[slot].till = hit ? now + 700 : 0;
                }
                if (hit && now < seen[slot].till)
                    f |= cache::flag_melee;
            }

            if ((f & cache::flag_knocked) && (e.bone_mask & (1u << 4)) && e.bones[4][1] - e.position.y > 1.05f)
                f &= ~cache::flag_knocked;

            e.flags = f;
        }
    }

    void resolve_items(cache::snapshot& snap, std::uint64_t now_ms)
    {
        static std::uint64_t last_at = 0;
        if (snap.players.empty() || now_ms - last_at < 450)
            return;

        static thread_local std::vector<BASE_SCATTER_SPAN> spans;
        static thread_local std::vector<std::uint64_t> hands;
        static thread_local std::vector<std::uint64_t> wrap;
        static thread_local std::vector<std::uint64_t> data;
        static thread_local std::vector<std::uint64_t> str;
        static thread_local std::vector<std::uint64_t> ident;
        static thread_local std::vector<unsigned char> text;

        const std::size_t m = snap.players.size();
        std::vector<std::size_t> missing;
        missing.reserve(m);
        for (std::size_t i = 0; i < m; ++i)
        {
            if (!snap.players[i].item[0] && valid_addr(snap.players[i].address))
                missing.push_back(i);
        }
        if (missing.empty())
            return;
        last_at = now_ms;

        const std::size_t c = missing.size();
        hands.assign(c, 0);
        spans.clear();
        for (std::size_t j = 0; j < c; ++j)
            spans.push_back({ snap.players[missing[j]].address + off::item::hands, 8, static_cast<std::uint32_t>(j * 8) });
        if (!scatter_chunked(spans, hands.data(), hands.size() * 8))
            return;

        wrap.assign(c, 0);
        spans.clear();
        for (std::size_t j = 0; j < c; ++j)
        {
            if (valid_addr(hands[j]))
                spans.push_back({ hands[j] + off::item::wrap, 8, static_cast<std::uint32_t>(j * 8) });
        }
        if (spans.empty() || !scatter_chunked(spans, wrap.data(), wrap.size() * 8))
            return;

        data.assign(c, 0);
        spans.clear();
        for (std::size_t j = 0; j < c; ++j)
        {
            if (valid_addr(wrap[j]))
                spans.push_back({ wrap[j] + off::item::data, 8, static_cast<std::uint32_t>(j * 8) });
        }
        if (spans.empty() || !scatter_chunked(spans, data.data(), data.size() * 8))
            return;

        str.assign(c, 0);
        spans.clear();
        for (std::size_t j = 0; j < c; ++j)
        {
            if (valid_addr(data[j]))
                spans.push_back({ data[j] + off::item::string_value, 8, static_cast<std::uint32_t>(j * 8) });
        }
        if (spans.empty() || !scatter_chunked(spans, str.data(), str.size() * 8))
            return;

        ident.assign(c, 0);
        spans.clear();
        for (std::size_t j = 0; j < c; ++j)
        {
            if (valid_addr(str[j]))
                spans.push_back({ str[j] + off::item::ident, 8, static_cast<std::uint32_t>(j * 8) });
        }
        if (spans.empty() || !scatter_chunked(spans, ident.data(), ident.size() * 8))
            return;

        text.assign(c * 64, 0);
        spans.clear();
        for (std::size_t j = 0; j < c; ++j)
        {
            if (valid_addr(ident[j]))
                spans.push_back({ ident[j] + off::str::length, 4, static_cast<std::uint32_t>(j * 4) });
        }
        if (spans.empty() || !scatter_chunked(spans, text.data(), text.size()))
            return;

        std::vector<std::int32_t> lens(c, 0);
        for (std::size_t j = 0; j < c; ++j)
            std::memcpy(&lens[j], text.data() + j * 4, sizeof(std::int32_t));

        text.assign(c * 48, 0);
        spans.clear();
        for (std::size_t j = 0; j < c; ++j)
        {
            if (lens[j] > 0 && lens[j] <= 24 && valid_addr(ident[j]))
                spans.push_back({ ident[j] + off::str::chars, static_cast<std::uint32_t>(lens[j] * 2), static_cast<std::uint32_t>(j * 48) });
        }
        if (!spans.empty() && !scatter_chunked(spans, text.data(), text.size()))
            return;

        for (std::size_t j = 0; j < c; ++j)
        {
            const std::int32_t len = lens[j];
            if (len <= 0 || len > 24)
                continue;

            const wchar_t* wide = reinterpret_cast<const wchar_t*>(text.data() + j * 48);
            char out[40]{};
            for (int k = 0; k < len; ++k)
            {
                const wchar_t ch = wide[k];
                out[k] = (ch >= 32 && ch < 127) ? static_cast<char>(ch) : '?';
            }
            out[len] = '\0';

            const std::size_t idx = missing[j];
            std::memcpy(snap.players[idx].item, out, sizeof(out));
            auto it = g_meta.find(snap.players[idx].address);
            if (it != g_meta.end())
            {
                std::memcpy(it->second.item, out, sizeof(out));
                it->second.item_resolved = true;
            }
        }
    }

    std::uint64_t g_fov_obj = 0;
    std::uint64_t g_fov_at = 0;
    std::uint64_t g_native_cam = 0;
    std::uint64_t g_entities_updater = 0;
    std::uint64_t g_entities_updater_battle = 0;
    std::uint64_t g_views_at = 0;
    std::uint64_t g_names_at = 0;
    std::uint64_t g_models_at = 0;
    std::uint64_t g_epoch = 0;

    struct vec3 final { float x, y, z; };

    vec3 sub(const vec3& a, const vec3& b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
    float dot(const vec3& a, const vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
    float length(const vec3& a) { return std::sqrt(dot(a, a)); }

    bool sane_pos(const float* p)
    {
        return std::isfinite(p[0]) && std::isfinite(p[1]) && std::isfinite(p[2])
            && std::fabs(p[0]) <= 1.0e5f && std::fabs(p[1]) <= 1.0e5f && std::fabs(p[2]) <= 1.0e5f
            && (p[0] != 0.0f || p[1] != 0.0f || p[2] != 0.0f);
    }

    bool valid_proj_block(const float* p)
    {
        for (int i = 0; i < 16; ++i)
        {
            if (!std::isfinite(p[i]))
                return false;
        }
        return p[0] > 0.0f && p[5] > 0.0f
            && std::fabs(p[11] + 1.0f) < 0.5f
            && std::fabs(p[15]) < 0.5f
            && std::fabs(p[14]) > 1.0e-5f;
    }

    bool scatter_chunked(const std::vector<BASE_SCATTER_SPAN>& spans, void* out, std::size_t out_size)
    {
        if (spans.empty())
            return true;

        constexpr std::size_t k_batch = BASE_MAX_SCATTER;
        for (std::size_t off = 0; off < spans.size(); off += k_batch)
        {
            const std::size_t n = std::min<std::size_t>(k_batch, spans.size() - off);
            if (!mem.read_scatter(std::span<const BASE_SCATTER_SPAN>(spans.data() + off, n), out, out_size))
                return false;
        }
        return true;
    }

    std::uint64_t resolve_fov_object()
    {
        const std::uint64_t ga = mem.game_assembly();
        static std::uint64_t last_dbg = 0;
        const std::uint64_t dbg_now = GetTickCount64();
        const bool dbg = dbg_now - last_dbg > 2000;

        auto fail = [&](const char* stage, std::uint64_t a, std::uint64_t b) -> std::uint64_t {
            if (dbg)
            {
                last_dbg = dbg_now;
                rlog("camresolve: %s a=0x%llX b=0x%llX ga=0x%llX", stage,
                     static_cast<unsigned long long>(a),
                     static_cast<unsigned long long>(b),
                     static_cast<unsigned long long>(ga));
            }
            return 0;
        };

        if (!ga)
            return fail("no-ga", 0, 0);

        const std::uint64_t klass = mem.read<std::uint64_t>(ga + off::cmcore::typeinfo);
        if (!valid_addr(klass))
            return fail("klass", klass, 0);

        const std::uint64_t statics = mem.read<std::uint64_t>(klass + off::cmcore::statics);
        if (!valid_addr(statics))
            return fail("statics", statics, klass);

        const std::uint64_t inst = mem.read<std::uint64_t>(statics + off::cmcore::instance);
        if (!valid_addr(inst))
            return fail("instance", inst, statics);

        const std::uint64_t list = mem.read<std::uint64_t>(inst + off::cmcore::brains);
        if (!valid_addr(list))
            return fail("brains", list, inst);

        const std::uint64_t arr = mem.read<std::uint64_t>(list + off::cmcore::list_items);
        const std::int32_t n = mem.read<std::int32_t>(list + off::cmcore::list_size);
        if (!valid_addr(arr) || n <= 0 || n > 8)
            return fail("list", arr, static_cast<std::uint64_t>(n));

        std::uint64_t fallback_fov = 0;
        std::uint64_t fallback_cam = 0;

        for (std::int32_t i = 0; i < n; ++i)
        {
            const std::uint64_t brain = mem.read<std::uint64_t>(
                arr + off::cmcore::arr_data + static_cast<std::uint64_t>(i) * 8);
            if (!valid_addr(brain))
                continue;

            const std::uint64_t cam_model = mem.read<std::uint64_t>(brain + off::cmcore::brain_cam);
            if (!valid_addr(cam_model))
                continue;

            const std::uint64_t cam = mem.read<std::uint64_t>(cam_model + off::cmcore::cached_ptr);
            if (!valid_addr(cam))
                continue;

            const float f = mem.read<float>(cam + off::cmcore::cam_fov);
            if (!std::isfinite(f) || f < 5.0f || f > 170.0f)
                continue;

            if (!fallback_fov)
            {
                fallback_cam = cam;
                fallback_fov = cam + off::cmcore::cam_fov;
            }

            float proj[16]{};
            if (mem.read_raw(cam + off::cmcore::native_proj, proj, sizeof(proj)) && valid_proj_block(proj))
            {
                g_native_cam = cam;
                return cam + off::cmcore::cam_fov;
            }
        }

        g_native_cam = fallback_cam;
        fail("no-brain", fallback_cam, fallback_fov);
        return fallback_fov;
    }

    bool parse_camera_block(const float* block, cache::snapshot& snap)
    {
        constexpr std::size_t k_fwd = (off::camera::forward - off::camera::position) / 4;
        constexpr std::size_t k_right = (off::camera::right - off::camera::position) / 4;
        constexpr std::size_t k_up = (off::camera::up - off::camera::position) / 4;

        const vec3 pos{ block[0], block[1], block[2] };
        const vec3 fwd{ block[k_fwd], block[k_fwd + 1], block[k_fwd + 2] };
        const vec3 right{ block[k_right], block[k_right + 1], block[k_right + 2] };
        const vec3 up{ block[k_up], block[k_up + 1], block[k_up + 2] };

        for (float v : { pos.x, pos.y, pos.z, fwd.x, fwd.y, fwd.z, right.x, right.y, right.z, up.x, up.y, up.z })
        {
            if (!std::isfinite(v) || std::fabs(v) > 1.0e5f)
                return false;
        }

        snap.has_camera = true;
        snap.cam_pos[0] = pos.x; snap.cam_pos[1] = pos.y; snap.cam_pos[2] = pos.z;
        snap.cam_fwd[0] = fwd.x; snap.cam_fwd[1] = fwd.y; snap.cam_fwd[2] = fwd.z;
        snap.cam_right[0] = right.x; snap.cam_right[1] = right.y; snap.cam_right[2] = right.z;
        snap.cam_up[0] = up.x; snap.cam_up[1] = up.y; snap.cam_up[2] = up.z;
        return true;
    }

    bool parse_matrix_block(const float* block, cache::snapshot& snap)
    {
        snap.has_matrix = false;
        constexpr std::size_t k_proj_floats = (off::cmcore::native_proj - off::cmcore::native_view) / 4;

        const float* view = block;
        const float* proj = block + k_proj_floats;
        if (!valid_proj_block(proj))
            return false;

        for (int i = 0; i < 16; ++i)
        {
            if (!std::isfinite(view[i]))
                return false;
        }

        const float px = -(view[0] * view[12] + view[1] * view[13] + view[2] * view[14]);
        const float py = -(view[4] * view[12] + view[5] * view[13] + view[6] * view[14]);
        const float pz = -(view[8] * view[12] + view[9] * view[13] + view[10] * view[14]);

        const float dx = px - snap.cam_pos[0];
        const float dy = py - snap.cam_pos[1];
        const float dz = pz - snap.cam_pos[2];
        if (!(dx * dx + dy * dy + dz * dz < 25.0f))
            return false;

        std::memcpy(snap.view, view, sizeof(snap.view));
        std::memcpy(snap.proj, proj, sizeof(snap.proj));
        snap.has_matrix = true;
        return true;
    }

    std::uint64_t resolve_entities_updater(std::uint64_t game_obj, std::uint64_t battle)
    {
        if (!valid_addr(game_obj) || !valid_addr(battle))
            return 0;

        if (g_entities_updater_battle == battle && valid_addr(g_entities_updater))
        {
            if (mem.read<std::uint64_t>(g_entities_updater + off::updater::battle_model) == battle)
                return g_entities_updater;
        }

        g_entities_updater = 0;
        g_entities_updater_battle = battle;

        const std::uint64_t list = mem.read<std::uint64_t>(game_obj + off::game::updaters);
        if (!valid_addr(list))
            return 0;

        const std::uint64_t items = mem.read<std::uint64_t>(list + off::cmcore::list_items);
        const std::int32_t size = mem.read<std::int32_t>(list + off::cmcore::list_size);
        if (!valid_addr(items) || size <= 0 || size > 64)
            return 0;

        std::vector<std::uint64_t> ptrs(static_cast<std::size_t>(size), 0);
        if (!mem.read_raw(items + off::cmcore::arr_data, ptrs.data(), ptrs.size() * 8))
            return 0;

        std::vector<BASE_SCATTER_SPAN> spans;
        std::vector<std::uint64_t> pair_buf(ptrs.size() * 2, 0);
        for (std::size_t i = 0; i < ptrs.size(); ++i)
        {
            if (!valid_addr(ptrs[i]))
                continue;
            spans.push_back({ ptrs[i] + off::updater::screen_inner, 8, static_cast<std::uint32_t>(i * 16) });
            spans.push_back({ ptrs[i] + off::updater::screen_current, 8, static_cast<std::uint32_t>(i * 16 + 8) });
        }
        if (spans.empty() || !scatter_chunked(spans, pair_buf.data(), pair_buf.size() * 8))
            return 0;

        std::vector<std::uint64_t> cands;
        cands.reserve(ptrs.size() * 3);
        std::vector<std::uint64_t> cur_screens;
        for (std::size_t i = 0; i < ptrs.size(); ++i)
        {
            if (valid_addr(ptrs[i]))
                cands.push_back(ptrs[i]);
            if (valid_addr(pair_buf[i * 2]))
                cands.push_back(pair_buf[i * 2]);
            if (valid_addr(pair_buf[i * 2 + 1]))
            {
                cands.push_back(pair_buf[i * 2 + 1]);
                cur_screens.push_back(pair_buf[i * 2 + 1]);
            }
        }

        if (!cur_screens.empty())
        {
            spans.clear();
            std::vector<std::uint64_t> screen_inners(cur_screens.size(), 0);
            for (std::size_t i = 0; i < cur_screens.size(); ++i)
                spans.push_back({ cur_screens[i] + off::updater::screen_inner, 8, static_cast<std::uint32_t>(i * 8) });
            if (scatter_chunked(spans, screen_inners.data(), screen_inners.size() * 8))
            {
                for (const std::uint64_t si : screen_inners)
                {
                    if (valid_addr(si))
                        cands.push_back(si);
                }
            }
        }

        if (cands.empty())
            return 0;

        spans.clear();
        struct upd_pair { std::uint64_t beu; std::uint64_t bm; };
        std::vector<upd_pair> upairs(cands.size());
        for (std::size_t i = 0; i < cands.size(); ++i)
        {
            spans.push_back({ cands[i] + off::updater::battle_entities, 8, static_cast<std::uint32_t>(i * 16) });
            spans.push_back({ cands[i] + 0xE0, 8, static_cast<std::uint32_t>(i * 16 + 8) });
        }
        if (!scatter_chunked(spans, upairs.data(), upairs.size() * sizeof(upd_pair)))
            return 0;

        for (const auto& up : upairs)
        {
            if (up.bm == battle && valid_addr(up.beu))
            {
                if (mem.read<std::uint64_t>(up.beu + off::updater::battle_model) == battle)
                {
                    g_entities_updater = up.beu;
                    return up.beu;
                }
            }
        }

        return 0;
    }

    void read_int_dict(std::uint64_t d, std::vector<unsigned char>& raw,
                       std::unordered_map<std::int32_t, std::uint64_t>& out)
    {
        out.clear();
        if (!valid_addr(d))
            return;

        struct { std::uint64_t entries; std::int32_t count; } hdr{};
        if (!mem.read_raw(d + off::dict::entries, &hdr, 12))
            return;
        if (!valid_addr(hdr.entries) || hdr.count <= 0 || hdr.count > 2048)
            return;

        raw.resize(static_cast<std::size_t>(hdr.count) * off::dict::entry_stride);
        if (!mem.read_raw(hdr.entries + off::dict::array_data, raw.data(), raw.size()))
            return;

        out.reserve(static_cast<std::size_t>(hdr.count));
        for (std::int32_t i = 0; i < hdr.count; ++i)
        {
            const unsigned char* base = raw.data() + static_cast<std::size_t>(i) * off::dict::entry_stride;
            std::int32_t hash = 0;
            std::int32_t key = 0;
            std::uint64_t value = 0;
            std::memcpy(&hash, base, sizeof(hash));
            std::memcpy(&key, base + 0x08, sizeof(key));
            std::memcpy(&value, base + off::dict::entry_value, sizeof(value));
            if (hash != -1 && valid_addr(value))
                out[key] = value;
        }
    }

    void read_party(std::uint64_t battle, cache::snapshot& snap)
    {
        snap.team_count = 0;

        const std::uint64_t global = mem.read<std::uint64_t>(battle + 0x170);
        if (!valid_addr(global))
            return;

        const std::uint64_t party = mem.read<std::uint64_t>(global + 0xC8);
        if (!valid_addr(party))
            return;

        const std::uint64_t slots = mem.read<std::uint64_t>(party + 0x18);
        if (!valid_addr(slots))
            return;

        std::int32_t length = 0;
        if (!mem.read_raw(slots + 0x18, &length, sizeof(length)) || length <= 0 || length > 256)
            return;

        std::uint64_t data = mem.read<std::uint64_t>(slots + 0x20);
        if (!valid_addr(data))
            return;

        unsigned char buf[256 * 12];
        const std::size_t bytes = std::min<std::size_t>(static_cast<std::size_t>(length) * 12, sizeof(buf));
        if (!mem.read_raw(data, buf, bytes))
            return;

        for (std::size_t i = 0; i + 12 <= bytes && snap.team_count < cache::snapshot::team_max; ++i)
        {
            const unsigned char* slot = buf + i * 12;
            std::int32_t hash = 0;
            std::int32_t value = 0;
            std::memcpy(&hash, slot, sizeof(hash));
            std::memcpy(&value, slot + 8, sizeof(value));
            if (hash < 0 || value <= 0)
                continue;
            snap.team_ids[snap.team_count++] = value;
        }
    }

    void read_hides(std::uint64_t world, cache::snapshot& snap)
    {
        static thread_local std::vector<unsigned char> raw;
        static thread_local std::unordered_map<std::int32_t, std::uint64_t> map;
        static thread_local std::vector<BASE_SCATTER_SPAN> spans;
        static thread_local std::vector<unsigned char> hdr;
        static thread_local std::vector<unsigned char> pos_buf;

        snap.hides.clear();
        read_int_dict(mem.read<std::uint64_t>(world + off::world::hide_objects), raw, map);
        if (map.empty())
            return;

        std::vector<std::uint64_t> models;
        models.reserve(map.size());
        for (const auto& kv : map)
        {
            if (valid_addr(kv.second))
                models.push_back(kv.second);
        }

        const std::size_t n = models.size();
        if (n == 0 || n > 256)
            return;

        hdr.assign(n * 12, 0);
        spans.clear();
        for (std::size_t i = 0; i < n; ++i)
        {
            spans.push_back({ models[i] + 0x10, 4, static_cast<std::uint32_t>(i * 12) });
            spans.push_back({ models[i] + 0x18, 8, static_cast<std::uint32_t>(i * 12 + 4) });
        }
        if (spans.empty() || !scatter_chunked(spans, hdr.data(), hdr.size()))
            return;

        pos_buf.assign(n * 12, 0);
        spans.clear();
        for (std::size_t i = 0; i < n; ++i)
        {
            std::uint64_t desc = 0;
            std::memcpy(&desc, hdr.data() + i * 12 + 4, sizeof(desc));
            if (valid_addr(desc))
                spans.push_back({ desc + 0x30, 12, static_cast<std::uint32_t>(i * 12) });
        }
        if (spans.empty() || !scatter_chunked(spans, pos_buf.data(), pos_buf.size()))
            return;

        snap.hides.reserve(n);
        for (std::size_t i = 0; i < n; ++i)
        {
            std::uint64_t desc = 0;
            std::memcpy(&desc, hdr.data() + i * 12 + 4, sizeof(desc));
            if (!valid_addr(desc))
                continue;

            std::int32_t entity_id = 0;
            std::memcpy(&entity_id, hdr.data() + i * 12, sizeof(entity_id));

            float p[3]{};
            std::memcpy(p, pos_buf.data() + i * 12, sizeof(p));
            if (!sane_pos(p))
                continue;

            cache::hide_spot spot{};
            spot.position = { p[0], p[1], p[2] };
            spot.occupied = entity_id != -1;
            snap.hides.push_back(spot);
        }
    }

    void resolve_head_chains_batched(const std::vector<std::pair<std::uint64_t, roster_ent*>>& work)
    {
        if (work.empty())
            return;

        const std::size_t m = work.size();
        static thread_local std::vector<BASE_SCATTER_SPAN> spans;
        static thread_local std::vector<std::uint64_t> ptrs1;
        static thread_local std::vector<std::uint64_t> ptrs2;

        spans.clear();
        ptrs1.assign(m, 0);
        for (std::size_t i = 0; i < m; ++i)
            spans.push_back({ work[i].first + off::view::head_pos, 8, static_cast<std::uint32_t>(i * 8) });
        if (!scatter_chunked(spans, ptrs1.data(), ptrs1.size() * 8))
            return;

        spans.clear();
        ptrs2.assign(m, 0);
        for (std::size_t i = 0; i < m; ++i)
        {
            if (valid_addr(ptrs1[i]))
                spans.push_back({ ptrs1[i] + off::cmcore::cached_ptr, 8, static_cast<std::uint32_t>(i * 8) });
        }
        if (spans.empty() || !scatter_chunked(spans, ptrs2.data(), ptrs2.size() * 8))
            return;

        struct th_pair { std::uint64_t hier; std::int32_t idx; std::int32_t pad; };
        static thread_local std::vector<th_pair> ths;
        ths.assign(m, th_pair{});
        spans.clear();
        for (std::size_t i = 0; i < m; ++i)
        {
            if (valid_addr(ptrs2[i]))
                spans.push_back({ ptrs2[i] + off::bone::tr_hier, sizeof(th_pair), static_cast<std::uint32_t>(i * sizeof(th_pair)) });
        }
        if (spans.empty() || !scatter_chunked(spans, ths.data(), ths.size() * sizeof(th_pair)))
            return;

        struct hier_hdr
        {
            std::int32_t count;
            std::int32_t pad;
            std::uint64_t trs;
            std::uint64_t parents;
            std::uint64_t deep_cnt;
            std::uint64_t ptrs;
        };
        static_assert(sizeof(hier_hdr) == 0x28);

        static thread_local std::vector<hier_hdr> hdrs;
        hdrs.assign(m, hier_hdr{});
        spans.clear();
        for (std::size_t i = 0; i < m; ++i)
        {
            if (valid_addr(ths[i].hier) && ths[i].idx >= 0)
                spans.push_back({ ths[i].hier + off::bone::hier_node_cap, sizeof(hier_hdr), static_cast<std::uint32_t>(i * sizeof(hier_hdr)) });
        }
        if (spans.empty() || !scatter_chunked(spans, hdrs.data(), hdrs.size() * sizeof(hier_hdr)))
            return;

        static thread_local std::vector<std::uint32_t> par_off;
        static thread_local std::vector<unsigned char> bulk;
        par_off.assign(m, 0);

        const std::size_t chk_bytes = m * 8;
        std::size_t total_bytes = chk_bytes;
        for (std::size_t i = 0; i < m; ++i)
        {
            const std::int32_t cnt = hdrs[i].count;
            if (valid_addr(ths[i].hier) && valid_addr(hdrs[i].trs) && valid_addr(hdrs[i].parents) &&
                valid_addr(hdrs[i].ptrs) && cnt > 0 && cnt <= 4096 && ths[i].idx >= 0 && ths[i].idx < cnt)
            {
                par_off[i] = static_cast<std::uint32_t>(total_bytes);
                total_bytes += static_cast<std::size_t>(cnt) * 4;
            }
        }

        if (total_bytes <= chk_bytes || total_bytes > BASE_MAX_COPY)
            return;

        spans.clear();
        bulk.assign(total_bytes, 0);
        for (std::size_t i = 0; i < m; ++i)
        {
            if (par_off[i] == 0)
                continue;
            spans.push_back({
                hdrs[i].ptrs + static_cast<std::uint64_t>(ths[i].idx) * 8,
                8,
                static_cast<std::uint32_t>(i * 8)
            });
            spans.push_back({
                hdrs[i].parents,
                static_cast<std::uint32_t>(hdrs[i].count) * 4,
                par_off[i]
            });
        }
        if (spans.empty() || !scatter_chunked(spans, bulk.data(), bulk.size()))
            return;

        for (std::size_t i = 0; i < m; ++i)
        {
            if (par_off[i] == 0)
                continue;

            std::uint64_t verified_nat = 0;
            std::memcpy(&verified_nat, bulk.data() + i * 8, sizeof(verified_nat));
            if (verified_nat != ptrs2[i])
                continue;

            const std::int32_t cnt = hdrs[i].count;
            const std::int32_t* parents = reinterpret_cast<const std::int32_t*>(bulk.data() + par_off[i]);

            std::vector<std::int32_t> chain;
            chain.reserve(16);
            std::int32_t cur = ths[i].idx;
            bool ok = true;
            std::uint32_t max_idx = 0;

            for (int step = 0; step < 32 && cur >= 0 && cur < cnt; ++step)
            {
                for (const std::int32_t seen : chain)
                {
                    if (seen == cur)
                    {
                        ok = false;
                        break;
                    }
                }
                if (!ok)
                    break;
                if (static_cast<std::uint32_t>(cur) > max_idx)
                    max_idx = static_cast<std::uint32_t>(cur);
                chain.push_back(cur);
                cur = parents[cur];
            }

            if (ok && cur < 0 && !chain.empty())
            {
                roster_ent* ent = work[i].second;
                ent->view = work[i].first;
                ent->head_native = ptrs2[i];
                ent->hier = ths[i].hier;
                ent->hier_trs = hdrs[i].trs;
                ent->head_chain = std::move(chain);
                ent->head_max_idx = max_idx;
                ent->head_contig = (max_idx <= 64);
                ent->bones_resolved = false;
                resolve_bone_set(parents, cnt, ths[i].idx, *ent);
            }
        }
    }

    bool compose_chain(const float* trs_flat, const std::int32_t* chain, std::size_t n, bool contig, vec3& out)
    {
        if (n == 0)
            return false;

        auto bone_ptr = [&](std::size_t s) -> const float*
        {
            return contig
                ? (trs_flat + static_cast<std::size_t>(chain[s]) * 12)
                : (trs_flat + s * 12);
        };

        const float* p0 = bone_ptr(0);
        float p[3] = { p0[0], p0[1], p0[2] };
        for (std::size_t s = 1; s < n; ++s)
        {
            const float* m = bone_ptr(s);
            const float vx = p[0] * m[8];
            const float vy = p[1] * m[9];
            const float vz = p[2] * m[10];
            const float tx = 2.0f * (m[5] * vz - m[6] * vy);
            const float ty = 2.0f * (m[6] * vx - m[4] * vz);
            const float tz = 2.0f * (m[4] * vy - m[5] * vx);
            p[0] = vx + m[7] * tx + (m[5] * tz - m[6] * ty) + m[0];
            p[1] = vy + m[7] * ty + (m[6] * tx - m[4] * tz) + m[1];
            p[2] = vz + m[7] * tz + (m[4] * ty - m[5] * tx) + m[2];
        }

        if (!sane_pos(p))
            return false;

        out = { p[0], p[1], p[2] };
        return true;
    }

    bool compose_head_pos(const float* trs_flat, const roster_ent& ent, bool contig, vec3& out)
    {
        return compose_chain(trs_flat, ent.head_chain.data(), ent.head_chain.size(), contig, out);
    }

    bool resolve_bone_set(const std::int32_t* par, std::int32_t cnt, std::int32_t head, roster_ent& ent)
    {
        if (head < 0 || head >= cnt || cnt > 4096)
            return false;

        std::vector<std::int32_t> depth(cnt, -1);
        std::vector<std::vector<std::int32_t>> kids(cnt);
        std::vector<std::int32_t> order;
        order.reserve(cnt);

        for (std::int32_t i = 0; i < cnt; ++i)
        {
            std::int32_t d = 0;
            std::int32_t p = par[i];
            while (p >= 0 && p < cnt && d < 64)
            {
                p = par[p];
                ++d;
            }
            if (p >= 0)
                continue;
            depth[i] = d;
            order.push_back(i);
            if (par[i] >= 0)
                kids[par[i]].push_back(i);
        }

        std::sort(order.begin(), order.end(),
                  [&](std::int32_t a, std::int32_t b) { return depth[a] > depth[b]; });

        std::vector<std::int32_t> sub(cnt, 1), hgt(cnt, 1);
        for (const std::int32_t i : order)
        {
            const std::int32_t p = par[i];
            if (p < 0)
                continue;
            sub[p] += sub[i];
            if (hgt[p] < hgt[i] + 1)
                hgt[p] = hgt[i] + 1;
        }

        auto biggest = [&](std::int32_t x, std::int32_t skip_a, std::int32_t skip_b)
        {
            std::int32_t best = -1;
            for (const std::int32_t k : kids[x])
            {
                if (k == skip_a || k == skip_b)
                    continue;
                if (best < 0 || hgt[k] > hgt[best] || (hgt[k] == hgt[best] && sub[k] > sub[best]))
                    best = k;
            }
            return best;
        };

        if (depth[head] < 0)
            return false;

        std::int32_t bi[20];
        for (auto& v : bi)
            v = -1;

        std::int32_t h = head, n = -1, c = -1, spine = -1, hip = -1;
        std::int32_t arm[2]{ -1, -1 }, leg[2]{ -1, -1 };
        bool found = false;

        for (int d = 0; d < 12 && h >= 0 && !found; ++d)
        {
            n = par[h];
            c = n >= 0 ? par[n] : -1;
            spine = c >= 0 ? par[c] : -1;
            hip = spine >= 0 ? par[spine] : -1;
            if (hip >= 0)
            {
                arm[0] = biggest(c, n, -1);
                arm[1] = biggest(c, n, arm[0]);
                leg[0] = biggest(hip, spine, -1);
                leg[1] = biggest(hip, spine, leg[0]);
                found = arm[1] >= 0 && leg[1] >= 0 && hgt[arm[1]] >= 4 && hgt[leg[1]] >= 3;
            }
            if (!found)
                h = par[h];
        }

        if (!found)
            return false;

        bi[1] = hip;
        bi[2] = spine;
        bi[3] = c;
        bi[4] = n;
        bi[5] = h;

        for (int side = 0; side < 2; ++side)
        {
            const std::int32_t sh = arm[side];
            const std::int32_t up = biggest(sh, -1, -1);
            const std::int32_t lo = up >= 0 ? biggest(up, -1, -1) : -1;
            const std::int32_t hand = lo >= 0 ? biggest(lo, -1, -1) : -1;
            const std::int32_t lu = leg[side];
            const std::int32_t ll = biggest(lu, -1, -1);
            const std::int32_t lf = ll >= 0 ? biggest(ll, -1, -1) : -1;

            bi[6 + side] = sh;
            bi[8 + side] = up;
            bi[10 + side] = lo;
            bi[12 + side] = hand;
            bi[14 + side] = lu;
            bi[16 + side] = ll;
            bi[18 + side] = lf;
        }

        std::uint32_t max_idx = 0;
        for (int b = 0; b < 19; ++b)
        {
            auto& out = ent.bones[b];
            out.len = 0;
            std::int32_t cur = bi[b + 1];
            if (cur < 0 || depth[cur] < 0)
                continue;
            for (int s = 0; s < (int)(sizeof(out.node) / sizeof(out.node[0])); ++s)
            {
                out.node[out.len++] = cur;
                if (static_cast<std::uint32_t>(cur) > max_idx)
                    max_idx = static_cast<std::uint32_t>(cur);
                cur = par[cur];
                if (cur < 0)
                    break;
            }
        }

        for (int b = 0; b < 19; ++b)
        {
            auto& out = ent.bones[b];
            out.parent = -1;
            if (out.len == 0)
                continue;

            for (int s = 1; s < out.len && out.parent < 0; ++s)
            {
                for (int other = 0; other < 19; ++other)
                {
                    if (other == b || ent.bones[other].len == 0)
                        continue;
                    if (ent.bones[other].node[0] == out.node[s])
                    {
                        out.parent = static_cast<std::int8_t>(other);
                        break;
                    }
                }
            }
        }

        ent.bone_max_idx = max_idx;
        ent.bones_resolved = true;
        return true;
    }

    bool read_frame_state(std::uint64_t camera, const std::vector<roster_ent>& roster,
                          std::size_t count, cache::snapshot& snap, bool apply_to_snap)
    {
        static thread_local std::vector<BASE_SCATTER_SPAN> spans;
        static thread_local std::vector<unsigned char> buf;
        static thread_local std::vector<std::uint32_t> trs_off;
        static thread_local std::vector<std::uint32_t> trs_limit;
        static thread_local std::vector<std::uint32_t> bone_off;

        constexpr std::size_t k_cam_bytes = 0x50;
        constexpr std::size_t k_mat_off = k_cam_bytes;
        constexpr std::size_t k_mat_bytes = (off::cmcore::native_proj - off::cmcore::native_view) + 0x40;
        constexpr std::size_t k_fov_off = k_mat_off + k_mat_bytes;
        constexpr std::size_t k_hdr_bytes = (k_fov_off + 15) & ~std::size_t(15);
        constexpr std::size_t k_rec = 40;

        const std::size_t base_bytes = k_hdr_bytes + count * k_rec;
        std::size_t total_trs_bytes = 0;
        trs_off.assign(count, 0);
        trs_limit.assign(count, 0);
        bone_off.assign(count, 0);

        static std::uint64_t bones_at = 0;
        const std::uint64_t bones_now = GetTickCount64();
        const bool bones_due = bones_now - bones_at >= 10;
        if (bones_due)
            bones_at = bones_now;

        for (std::size_t i = 0; i < count; ++i)
        {
            if (roster[i].head_chain.empty() || !valid_addr(roster[i].hier) || !valid_addr(roster[i].hier_trs))
                continue;
            trs_off[i] = static_cast<std::uint32_t>(base_bytes + total_trs_bytes);
            const std::uint32_t top = roster[i].head_max_idx;
            const bool contig = top <= 64;
            if (contig)
                trs_limit[i] = top + 1;
            const std::size_t nodes = contig
                ? static_cast<std::size_t>(top + 1)
                : roster[i].head_chain.size();
            total_trs_bytes += nodes * off::bone::trs_stride;

            if (bones_due && roster[i].bones_resolved)
            {
                bone_off[i] = static_cast<std::uint32_t>(base_bytes + total_trs_bytes);
                total_trs_bytes += (roster[i].bone_max_idx + 1u) * off::bone::trs_stride;
            }
        }

        const std::size_t total_bytes = base_bytes + total_trs_bytes;
        if (total_bytes > BASE_MAX_COPY)
            return false;

        spans.clear();
        buf.assign(total_bytes, 0);

        if (valid_addr(camera))
            spans.push_back({ camera + off::camera::position, k_cam_bytes, 0 });
        if (valid_addr(g_native_cam))
            spans.push_back({ g_native_cam + off::cmcore::native_view, static_cast<std::uint32_t>(k_mat_bytes), static_cast<std::uint32_t>(k_mat_off) });
        if (valid_addr(g_fov_obj))
            spans.push_back({ g_fov_obj, 4, static_cast<std::uint32_t>(k_fov_off) });

        for (std::size_t i = 0; i < count; ++i)
        {
            const std::uint32_t base = static_cast<std::uint32_t>(k_hdr_bytes + i * k_rec);
            if (valid_addr(roster[i].set_move))
                spans.push_back({ roster[i].set_move + off::set_move::x, 0x0C, base });

            std::uint64_t fb = 0;
            if (valid_addr(roster[i].prim))
                fb = roster[i].prim + off::primitive::value;
            else if (valid_addr(roster[i].transform))
                fb = roster[i].transform + off::transform::x;
            if (fb)
                spans.push_back({ fb, 0x0C, base + 12 });

            if (valid_addr(roster[i].crouch_prim))
                spans.push_back({ roster[i].crouch_prim + off::primitive::value, 1, base + 24 });

            if (valid_addr(roster[i].dead_prim))
                spans.push_back({ roster[i].dead_prim + off::primitive::value, 1, base + 25 });

            if (trs_off[i] != 0)
            {
                spans.push_back({ roster[i].hier + off::bone::hier_trs, 8, base + 32 });
                if (trs_limit[i] != 0)
                {
                    spans.push_back({
                        roster[i].hier_trs,
                        trs_limit[i] * off::bone::trs_stride,
                        trs_off[i]
                    });
                }
                else
                {
                    for (std::size_t k = 0; k < roster[i].head_chain.size(); ++k)
                    {
                        const std::uint64_t node_addr = roster[i].hier_trs +
                            static_cast<std::uint64_t>(roster[i].head_chain[k]) * off::bone::trs_stride;
                        spans.push_back({
                            node_addr,
                            off::bone::trs_stride,
                            trs_off[i] + static_cast<std::uint32_t>(k * off::bone::trs_stride)
                        });
                    }
                }
            }

            if (bone_off[i] != 0)
            {
                spans.push_back({
                    roster[i].hier_trs,
                    (roster[i].bone_max_idx + 1u) * off::bone::trs_stride,
                    bone_off[i]
                });
            }
        }

        if (spans.empty() || !scatter_chunked(spans, buf.data(), buf.size()))
            return false;

        if (valid_addr(camera))
            parse_camera_block(reinterpret_cast<const float*>(buf.data()), snap);

        if (valid_addr(g_fov_obj))
        {
            float f = 0.0f;
            std::memcpy(&f, buf.data() + k_fov_off, sizeof(f));
            if (std::isfinite(f) && f >= 5.0f && f <= 170.0f)
                snap.fov = f;
        }

        if (valid_addr(g_native_cam))
            parse_matrix_block(reinterpret_cast<const float*>(buf.data() + k_mat_off), snap);

        const vec3 eye{ snap.cam_pos[0], snap.cam_pos[1], snap.cam_pos[2] };

        for (std::size_t i = 0; i < count; ++i)
        {
            const unsigned char* rec = buf.data() + k_hdr_bytes + i * k_rec;
            const float* sm = reinterpret_cast<const float*>(rec);
            const float* fb = reinterpret_cast<const float*>(rec + 12);

            vec3 pos{};
            bool pos_ok = false;
            if (valid_addr(roster[i].set_move) && sane_pos(sm))
            {
                pos = { sm[0], sm[1], sm[2] };
                pos_ok = true;
            }
            else if (sane_pos(fb))
            {
                pos = { fb[0], fb[1], fb[2] };
                pos_ok = true;
            }

            if (!pos_ok)
                continue;

            const bool crouching = rec[24] != 0;
            const bool dead = valid_addr(roster[i].dead_prim) && rec[25] != 0;
            const float dyn_h = crouching ? roster[i].crouch_height : roster[i].stand_height;

            vec3 head{ pos.x, pos.y + dyn_h, pos.z };
            float height = dyn_h;
            bool head_ok = false;

            std::uint64_t live_trs = 0;
            std::memcpy(&live_trs, rec + 32, sizeof(live_trs));
            const bool trs_contig = trs_limit[i] != 0;
            const float* trs_flat = trs_off[i] != 0
                ? reinterpret_cast<const float*>(buf.data() + trs_off[i])
                : nullptr;

            vec3 bone_world[19]{};
            std::uint32_t bone_mask = 0;
            if (bones_due && live_trs == roster[i].hier_trs && roster[i].bones_resolved && bone_off[i] != 0)
            {
                const float* bone_trs = reinterpret_cast<const float*>(buf.data() + bone_off[i]);
                for (int b = 0; b < 19; ++b)
                {
                    const auto& chain = roster[i].bones[b];
                    if (chain.len == 0)
                        continue;
                    vec3 p{};
                    if (!compose_chain(bone_trs, chain.node, chain.len, true, p))
                        continue;
                    const float dx = p.x - pos.x;
                    const float dy = p.y - pos.y;
                    const float dz = p.z - pos.z;
                    if (dx * dx + dy * dy + dz * dz > 9.0f || dy < -0.35f)
                        continue;
                    bone_world[b] = p;
                    bone_mask |= 1u << b;
                }
            }

            vec3 head_world{};
            if (trs_flat && live_trs == roster[i].hier_trs &&
                compose_head_pos(trs_flat, roster[i], trs_contig, head_world))
            {
                const float dx = head_world.x - pos.x;
                const float dy = head_world.y - pos.y;
                const float dz = head_world.z - pos.z;
                if (dx * dx + dy * dy + dz * dz < 9.0f && dy >= -0.35f)
                {

                    head = { head_world.x, head_world.y, head_world.z };
                    head_ok = true;
                    height = std::clamp(head_world.y + 0.08f - pos.y, 0.35f, 2.50f);
                }
            }
            else if (trs_off[i] != 0 && live_trs != roster[i].hier_trs)
            {
                auto it = g_meta.find(roster[i].character);
                if (it != g_meta.end())
                {
                    it->second.head_chain.clear();
                    it->second.bones_resolved = false;
                }
            }

            if (apply_to_snap)
            {
                cache::entity& e = snap.players[i];
                e.position = { pos.x, pos.y, pos.z };
                e.height = height;
                e.pelvis = { pos.x, pos.y + height * 0.55f, pos.z };
                e.head = { head.x, head.y, head.z };
                e.has_position = true;
                e.has_head = head_ok;
                e.dead = dead;
                if (bones_due)
                {
                    e.bone_mask = bone_mask;
                    if (bone_mask != 0)
                    {
                        std::memcpy(e.bones, bone_world, sizeof(e.bones));
                        for (int b = 0; b < 19; ++b)
                            e.bone_parent[b] = roster[i].bones[b].parent;
                    }
                }

                {
                    std::uint64_t vel_model = 0;
                    std::memcpy(&vel_model,
                                rec + (off::chr::velocity - off::chr::id),
                                sizeof(vel_model));
                    e.velocity_model = vel_model;
                }

                roster_ent& meta = g_meta[roster[i].character];
                const std::uint64_t role_now = GetTickCount64();
                if (!meta.role_resolved || role_now - meta.role_at > 5000)
                {
                    read_role(roster[i].character, meta.role);
                    meta.role_resolved = true;
                    meta.role_at = role_now;
                }
                std::memcpy(e.role, meta.role, sizeof(e.role));
                e.role_known = e.role[0] != '\0';
                e.role_id = role_id_for(e.role);

                if (snap.has_camera)
                {
                    e.distance = length(sub(eye, pos));
                    e.distance_to_eye = e.distance;
                }
            }
        }

        return true;
    }

    void resolve_missing_names(std::uint64_t battle, std::uint64_t now_ms, cache::snapshot& snap) {
        if (!valid_addr(battle) || snap.players.empty() || now_ms - g_names_at < 450)
            return;

        std::vector<std::size_t> missing;
        for (std::size_t i = 0; i < g_roster.size() && i < snap.players.size(); ++i)
        {
            if (!g_roster[i].name_resolved && valid_addr(snap.players[i].address))
                missing.push_back(i);
        }
        if (missing.empty())
            return;

        g_names_at = now_ms;

        static thread_local std::vector<unsigned char> slot_buf;
        static thread_local std::unordered_map<std::int32_t, std::uint64_t> slot_map;
        const std::uint64_t slots_obj = mem.read<std::uint64_t>(battle + 0x248);
        const std::uint64_t dict = valid_addr(slots_obj) ? mem.read<std::uint64_t>(slots_obj + 0x18) : 0;
        read_int_dict(dict, slot_buf, slot_map);

        const std::size_t m = missing.size();
        static thread_local std::vector<BASE_SCATTER_SPAN> spans;
        static thread_local std::vector<std::uint64_t> slot_nodes;
        static thread_local std::vector<std::uint64_t> slot_nicks;
        static thread_local std::vector<std::uint64_t> src_data;
        static thread_local std::vector<std::uint64_t> src_nick;
        static thread_local std::vector<std::uint64_t> nm_ptrs;
        static thread_local std::vector<std::uint64_t> nd_ptrs;
        static thread_local std::vector<std::uint64_t> val_ptrs;
        static thread_local std::vector<std::uint64_t> pub_ptrs;

        slot_nodes.assign(m, 0);
        for (std::size_t j = 0; j < m; ++j)
        {
            const std::size_t idx = missing[j];
            const auto sit = slot_map.find(snap.players[idx].id);
            if (sit != slot_map.end() && valid_addr(sit->second))
                slot_nodes[j] = sit->second;
        }

        slot_nicks.assign(m, 0);
        src_data.assign(m, 0);
        spans.clear();
        for (std::size_t j = 0; j < m; ++j)
        {
            if (valid_addr(slot_nodes[j]))
                spans.push_back({ slot_nodes[j] + off::slot::data, 8, static_cast<std::uint32_t>(j * 8) });
        }
        if (spans.empty() || !scatter_chunked(spans, src_data.data(), src_data.size() * 8))
            src_data.assign(m, 0);

        src_nick.assign(m, 0);
        spans.clear();
        for (std::size_t j = 0; j < m; ++j)
        {
            if (valid_addr(src_data[j]))
                spans.push_back({ src_data[j] + off::slot::nick_prim, 8, static_cast<std::uint32_t>(j * 8) });
        }
        if (spans.empty() || !scatter_chunked(spans, src_nick.data(), src_nick.size() * 8))
            src_nick.assign(m, 0);

        spans.clear();
        for (std::size_t j = 0; j < m; ++j)
        {
            if (valid_addr(src_nick[j]))
                spans.push_back({ src_nick[j] + off::primitive::value, 8, static_cast<std::uint32_t>(j * 8) });
        }
        if (!spans.empty())
            scatter_chunked(spans, slot_nicks.data(), slot_nicks.size() * 8);

        spans.clear();
        for (std::size_t j = 0; j < m; ++j)
        {
            if (!valid_addr(slot_nicks[j]) && valid_addr(slot_nodes[j]))
                spans.push_back({ slot_nodes[j] + off::slot::nickname, 8, static_cast<std::uint32_t>(j * 8) });
        }
        if (!spans.empty())
            scatter_chunked(spans, slot_nicks.data(), slot_nicks.size() * 8);

        nm_ptrs.assign(m, 0);
        spans.clear();
        for (std::size_t j = 0; j < m; ++j)
        {
            if (!valid_addr(slot_nicks[j]))
                spans.push_back({ snap.players[missing[j]].address + off::chr::nickname, 8, static_cast<std::uint32_t>(j * 8) });
        }
        if (!spans.empty())
        {
            scatter_chunked(spans, nm_ptrs.data(), nm_ptrs.size() * 8);
            nd_ptrs.assign(m, 0);
            spans.clear();
            for (std::size_t j = 0; j < m; ++j)
            {
                if (valid_addr(nm_ptrs[j]))
                    spans.push_back({ nm_ptrs[j] + off::primitive::data, 8, static_cast<std::uint32_t>(j * 8) });
            }
            if (!spans.empty() && scatter_chunked(spans, nd_ptrs.data(), nd_ptrs.size() * 8))
            {
                val_ptrs.assign(m, 0);
                spans.clear();
                for (std::size_t j = 0; j < m; ++j)
                {
                    if (valid_addr(nd_ptrs[j]))
                        spans.push_back({ nd_ptrs[j] + off::primitive::value, 8, static_cast<std::uint32_t>(j * 8) });
                }
                if (!spans.empty() && scatter_chunked(spans, val_ptrs.data(), val_ptrs.size() * 8))
                {
                    for (std::size_t j = 0; j < m; ++j)
                    {
                        if (!valid_addr(slot_nicks[j]) && valid_addr(val_ptrs[j]))
                            slot_nicks[j] = val_ptrs[j];
                    }
                }
            }
        }

        pub_ptrs.assign(m, 0);
        spans.clear();
        for (std::size_t j = 0; j < m; ++j)
        {
            if (valid_addr(slot_nicks[j]))
                continue;
            const std::uint64_t data = mem.read<std::uint64_t>(snap.players[missing[j]].address + off::chr::data);
            const std::uint64_t pub = valid_addr(data) ? mem.read<std::uint64_t>(data + 0x30) : 0;
            const std::uint64_t prim = valid_addr(pub) ? mem.read<std::uint64_t>(pub + 0x50) : 0;
            if (valid_addr(prim))
                spans.push_back({ prim + off::primitive::value, 8, static_cast<std::uint32_t>(j * 8) });
        }
        if (!spans.empty() && scatter_chunked(spans, pub_ptrs.data(), pub_ptrs.size() * 8))
        {
            for (std::size_t j = 0; j < m; ++j)
            {
                if (!valid_addr(slot_nicks[j]) && valid_addr(pub_ptrs[j]))
                    slot_nicks[j] = pub_ptrs[j];
            }
        }

        static thread_local std::vector<unsigned char> strings;
        strings.assign(m * 64, 0);
        spans.clear();
        for (std::size_t j = 0; j < m; ++j)
        {
            if (valid_addr(slot_nicks[j]))
                spans.push_back({ slot_nicks[j] + off::str::length, 64, static_cast<std::uint32_t>(j * 64) });
        }
        if (spans.empty() || !scatter_chunked(spans, strings.data(), strings.size()))
            return;

        for (std::size_t j = 0; j < m; ++j)
        {
            const unsigned char* rec = strings.data() + j * 64;
            std::int32_t len = 0;
            std::memcpy(&len, rec, sizeof(len));
            if (len <= 0 || len > 128)
                continue;

            const std::int32_t copy_len = (len > 30) ? 30 : len;
            const wchar_t* wide = reinterpret_cast<const wchar_t*>(rec + 4);
            char out[32]{};
            int pos = 0;
            const int max_chars = (copy_len > 24) ? 21 : copy_len;
            for (int c = 0; c < max_chars; ++c)
            {
                const wchar_t ch = wide[c];
                out[pos++] = (ch >= 32 && ch < 127) ? static_cast<char>(ch) : '?';
            }
            if (copy_len > 24)
            {
                out[pos++] = '.';
                out[pos++] = '.';
                out[pos++] = '.';
            }
            out[pos] = '\0';

            const std::size_t idx = missing[j];
            std::memcpy(snap.players[idx].name, out, sizeof(out));
            std::memcpy(g_roster[idx].name, out, sizeof(out));
            g_roster[idx].name_resolved = true;

            auto mit = g_meta.find(g_roster[idx].character);
            if (mit != g_meta.end())
            {
                std::memcpy(mit->second.name, out, sizeof(out));
                mit->second.name_resolved = true;
            }
        }
    }

    void read_role(std::uint64_t character, char (&out)[16])
    {
        out[0] = '\0';
        const std::uint64_t prim = mem.read<std::uint64_t>(character + off::chr::role);
        const std::uint64_t data = valid_addr(prim) ? mem.read<std::uint64_t>(prim + 0x10) : 0;
        const std::uint64_t val = valid_addr(data) ? mem.read<std::uint64_t>(data + 0x18) : 0;
        const std::uint64_t id = valid_addr(val) ? mem.read<std::uint64_t>(val + off::role::id) : 0;
        if (!valid_addr(id))
            return;

        std::int32_t len = 0;
        if (!mem.read_raw(id + off::str::length, &len, sizeof(len)) || len <= 0 || len >= 16)
            return;

        wchar_t wb[16]{};
        if (!mem.read_raw(id + off::str::chars, wb, sizeof(wb) - 2))
            return;

        for (int c = 0; c < 15 && wb[c]; ++c)
            out[c] = (wb[c] >= 32 && wb[c] < 127) ? static_cast<char>(wb[c]) : '?';
    }

    void read_players(std::uint64_t game_obj, std::uint64_t battle, std::uint64_t entities,
                      std::uint64_t world, std::uint64_t camera, std::uint64_t local,
                      std::uint64_t now_ms, cache::snapshot& snap)
    {
        static thread_local std::vector<unsigned char> dict_buf;
        static thread_local std::vector<unsigned char> slice_buf;
        static thread_local std::vector<unsigned char> models_buf;
        static thread_local std::vector<unsigned char> views_buf;
        static thread_local std::unordered_map<std::int32_t, std::uint64_t> ent_models;
        static thread_local std::unordered_map<std::int32_t, std::uint64_t> ent_views;
        static thread_local std::vector<BASE_SCATTER_SPAN> spans;
        static thread_local std::vector<std::uint64_t> characters;

        snap.players.clear();
        g_roster.clear();

        const std::uint64_t dict = mem.read<std::uint64_t>(world + off::world::characters);
        if (!valid_addr(dict))
            return;

        struct { std::uint64_t entries; std::int32_t count; } dhdr{};
        if (!mem.read_raw(dict + off::dict::entries, &dhdr, 12) ||
            !valid_addr(dhdr.entries) || dhdr.count <= 0 || dhdr.count > 512)
        {
            return;
        }

        dict_buf.resize(static_cast<std::size_t>(dhdr.count) * off::dict::entry_stride);
        if (!mem.read_raw(dhdr.entries + off::dict::array_data, dict_buf.data(), dict_buf.size()))
            return;

        characters.clear();
        characters.reserve(static_cast<std::size_t>(dhdr.count));
        for (std::int32_t i = 0; i < dhdr.count; ++i)
        {
            const unsigned char* base = dict_buf.data() + static_cast<std::size_t>(i) * off::dict::entry_stride;
            std::int32_t hash = 0;
            std::uint64_t character = 0;
            std::memcpy(&hash, base, sizeof(hash));
            std::memcpy(&character, base + off::dict::entry_value, sizeof(character));
            if (hash != -1 && valid_addr(character) && character != local)
                characters.push_back(character);
        }

        const std::size_t n = characters.size();
        if (n == 0)
            return;

        constexpr std::uint32_t k_slice = 0x1E0;
        constexpr std::uint64_t k_cfg_off = off::chr::config - off::chr::id;
        constexpr std::uint64_t k_transform_off = off::chr::transform - off::chr::id;
        constexpr std::uint64_t k_repl_off = off::chr::replicated - off::chr::id;
        constexpr std::uint64_t k_dead_off = off::chr::is_dead - off::chr::id;
        constexpr std::uint64_t k_crouch_off = off::chr::crouch - off::chr::id;

        slice_buf.resize(n * k_slice);
        spans.resize(n);
        for (std::size_t i = 0; i < n; ++i)
            spans[i] = { characters[i] + off::chr::id, k_slice, static_cast<std::uint32_t>(i * k_slice) };
        if (!scatter_chunked(spans, slice_buf.data(), slice_buf.size()))
            return;

        ++g_epoch;
        std::vector<std::size_t> need_init;
        std::vector<std::size_t> need_move;
        std::vector<std::size_t> need_head;
        g_roster.reserve(n);

        for (std::size_t i = 0; i < n; ++i)
        {
            const unsigned char* sl = slice_buf.data() + i * k_slice;
            std::int32_t cid = 0;
            std::memcpy(&cid, sl, sizeof(cid));

            roster_ent& meta = g_meta[characters[i]];
            if (meta.character != characters[i] || meta.id != cid)
            {
                meta = roster_ent{};
                meta.character = characters[i];
                meta.id = cid;
                std::memcpy(&meta.transform, sl + k_transform_off, sizeof(meta.transform));
            }
            meta.last_seen = g_epoch;

            if (!meta.config_resolved)
                need_init.push_back(i);
            if (!valid_addr(meta.set_move))
                need_move.push_back(i);
            if (meta.head_chain.empty() || !meta.bones_resolved)
                need_head.push_back(i);
        }

        if (!need_init.empty())
        {
            struct init_ptrs { std::uint64_t prim; std::uint64_t crouch_prim; std::uint64_t dead_data; std::uint64_t phys; };
            std::vector<init_ptrs> ip(need_init.size());
            spans.clear();
            for (std::size_t j = 0; j < need_init.size(); ++j)
            {
                const unsigned char* sl = slice_buf.data() + need_init[j] * k_slice;
                std::uint64_t repl = 0, crouch = 0, is_dead = 0, cfg = 0;
                std::memcpy(&repl, sl + k_repl_off, 8);
                std::memcpy(&crouch, sl + k_crouch_off, 8);
                std::memcpy(&is_dead, sl + k_dead_off, 8);
                std::memcpy(&cfg, sl + k_cfg_off, 8);

                const std::uint32_t off0 = static_cast<std::uint32_t>(j * sizeof(init_ptrs));
                if (valid_addr(repl)) spans.push_back({ repl + off::chr::replicated_pos, 8, off0 });
                if (valid_addr(crouch)) spans.push_back({ crouch + off::chr::crouch_flag, 8, off0 + 8 });
                if (valid_addr(is_dead)) spans.push_back({ is_dead + off::primitive::data, 8, off0 + 16 });
                if (valid_addr(cfg)) spans.push_back({ cfg + off::chr::cfg_physics, 8, off0 + 24 });
            }
            if (!spans.empty())
                scatter_chunked(spans, ip.data(), ip.size() * sizeof(init_ptrs));

            struct phys_rsc { float radius; float stand; float crouch; };
            std::vector<phys_rsc> rscs(need_init.size());
            spans.clear();
            for (std::size_t j = 0; j < need_init.size(); ++j)
            {
                roster_ent& meta = g_meta[characters[need_init[j]]];
                meta.prim = ip[j].prim;
                meta.crouch_prim = ip[j].crouch_prim;
                meta.dead_prim = ip[j].dead_data;
                if (valid_addr(ip[j].phys))
                    spans.push_back({ ip[j].phys + off::chr::cfg_radius, sizeof(phys_rsc), static_cast<std::uint32_t>(j * sizeof(phys_rsc)) });
            }
            if (!spans.empty() && scatter_chunked(spans, rscs.data(), rscs.size() * sizeof(phys_rsc)))
            {
                for (std::size_t j = 0; j < need_init.size(); ++j)
                {
                    roster_ent& meta = g_meta[characters[need_init[j]]];
                    if (std::isfinite(rscs[j].stand) && rscs[j].stand > 0.5f && rscs[j].stand < 2.6f)
                        meta.stand_height = rscs[j].stand;
                    if (std::isfinite(rscs[j].crouch) && rscs[j].crouch > 0.3f && rscs[j].crouch < 2.2f)
                        meta.crouch_height = rscs[j].crouch;
                    else
                        meta.crouch_height = meta.stand_height * 0.71f;
                    meta.config_resolved = true;
                }
            }
            else
            {
                for (const std::size_t idx : need_init)
                    g_meta[characters[idx]].config_resolved = true;
            }
        }

        if (!need_move.empty() && valid_addr(entities) && now_ms - g_models_at >= 350)
        {
            g_models_at = now_ms;
            read_int_dict(mem.read<std::uint64_t>(entities + off::entities::models), models_buf, ent_models);
            if (!ent_models.empty())
            {
                std::vector<std::uint64_t> clients(need_move.size(), 0);
                std::vector<std::uint64_t> moves(need_move.size(), 0);
                spans.clear();
                for (std::size_t j = 0; j < need_move.size(); ++j)
                {
                    const auto& meta = g_meta[characters[need_move[j]]];
                    const auto it = ent_models.find(meta.id);
                    if (it != ent_models.end())
                        spans.push_back({ it->second + off::entity_model::client, 8, static_cast<std::uint32_t>(j * 8) });
                }
                if (!spans.empty() && scatter_chunked(spans, clients.data(), clients.size() * 8))
                {
                    spans.clear();
                    for (std::size_t j = 0; j < need_move.size(); ++j)
                    {
                        if (valid_addr(clients[j]))
                            spans.push_back({ clients[j] + off::client::set_move, 8, static_cast<std::uint32_t>(j * 8) });
                    }
                    if (!spans.empty() && scatter_chunked(spans, moves.data(), moves.size() * 8))
                    {
                        for (std::size_t j = 0; j < need_move.size(); ++j)
                        {
                            if (valid_addr(moves[j]))
                                g_meta[characters[need_move[j]]].set_move = moves[j];
                        }
                    }
                }
            }
        }

        if (!need_head.empty() && now_ms - g_views_at >= 350)
        {
            g_views_at = now_ms;
            const std::uint64_t beu = resolve_entities_updater(game_obj, battle);
            if (valid_addr(beu))
            {
                read_int_dict(mem.read<std::uint64_t>(beu + off::updater::char_views), views_buf, ent_views);
                std::vector<std::pair<std::uint64_t, roster_ent*>> work;
                work.reserve(need_head.size());
                for (const std::size_t idx : need_head)
                {
                    roster_ent& meta = g_meta[characters[idx]];
                    const auto vit = ent_views.find(meta.id);
                    if (vit != ent_views.end())
                        work.push_back({ vit->second, &meta });
                }
                resolve_head_chains_batched(work);
            }
        }

        if (g_meta.size() > 128)
        {
            for (auto it = g_meta.begin(); it != g_meta.end(); )
            {
                if (g_epoch - it->second.last_seen > 8)
                    it = g_meta.erase(it);
                else
                    ++it;
            }
        }

        snap.players.resize(n);
        for (std::size_t i = 0; i < n; ++i)
        {
            const roster_ent& meta = g_meta[characters[i]];
            g_roster.push_back(meta);
            cache::entity& p = snap.players[i];
            p.address = meta.character;
            p.id = meta.id;
            p.height = meta.stand_height;
            std::memcpy(p.name, meta.name, sizeof(p.name));
            std::memcpy(p.item, meta.item, sizeof(p.item));
        }

        read_frame_state(camera, g_roster, n, snap, true);

        std::size_t dst = 0;
        for (std::size_t i = 0; i < n; ++i)
        {
            if (!snap.players[i].has_position)
                continue;
            if (dst != i)
            {
                snap.players[dst] = snap.players[i];
                g_roster[dst] = std::move(g_roster[i]);
            }
            ++dst;
        }
        snap.players.resize(dst);
        g_roster.resize(dst);

        resolve_flags(snap);
        resolve_knockdowns(snap);
        resolve_items(snap, now_ms);
    }

    void clear_session_camera()
    {
        g_fov_obj = 0;
        g_fov_at = 0;
        g_native_cam = 0;
        g_entities_updater = 0;
        g_entities_updater_battle = 0;
        g_views_at = 0;
        g_names_at = 0;
        g_models_at = 0;
        g_roster.clear();
        g_meta.clear();
    }

    void publish(std::shared_ptr<cache::snapshot> snap)
    {
        {
            static std::string last_status;
            if (snap && snap->status != last_status && snap->status.rfind("ok", 0) != 0)
            {
                last_status = snap->status;
                rlog("cache: %s", snap->status.c_str());
            }
        }

        std::lock_guard lock(publish_mtx);
        published = std::move(snap);
    }

    void tick()
    {
        auto snap = std::make_shared<cache::snapshot>();
        snap->sequence = cache::get()->sequence + 1;
        snap->build = std::string(off::build);
        snap->time_ms = GetTickCount64();

        if (!mem.attached())
        {
            clear_session_camera();
            static std::uint64_t last_attempt = 0;
            const std::uint64_t now_ms = GetTickCount64();
            if (now_ms - last_attempt < 1000)
            {
                snap->status = "waiting for driver / process";
                publish(std::move(snap));
                return;
            }
            last_attempt = now_ms;

            if (!mem.attach(off::process_name))
            {
                snap->status = "waiting for ROB RUN.exe";
                publish(std::move(snap));
                return;
            }
        }

        if (!mem.game_assembly())
        {
            snap->status = "attached, GameAssembly.dll not resolved";
            publish(std::move(snap));
            return;
        }

        snap->game_assembly = mem.game_assembly();
        snap->battle = g_roots.battle;

        const std::uint64_t now = GetTickCount64();

        if (g_entry && now - g_entry_checked > 10000)
        {
            g_entry_checked = now;
            if (!game::object_valid(g_entry))
            {
                clear_session_camera();
                g_entry = 0;
                g_entry_checked = 0;
                g_roots = {};
                g_roots_at = 0;
            }
        }

        if (!g_entry)
        {
            if (now - g_entry_checked >= 500)
            {
                auto progress = std::make_shared<cache::snapshot>(*snap);
                progress->status = "searching for UnityEntry";
                publish(std::move(progress));

                g_entry = game::find_unity_entry(mem.module(off::unity_player));
                g_entry_checked = now;
            }

            if (!g_entry)
            {
                static std::uint64_t diag_at = 0;
                const std::uint64_t diag_now = GetTickCount64();
                if (diag_now - diag_at > 3000)
                {
                    diag_at = diag_now;
                    const std::uint64_t up = mem.module(off::unity_player);
                    rlog("diag: up=0x%llX gom=0x%llX ttbl=0x%llX",
                         (unsigned long long)up,
                         (unsigned long long)(up ? mem.read<std::uint64_t>(up + off::unity_gom_rva) : 0),
                         (unsigned long long)(up ? mem.read<std::uint64_t>(up + off::unity_type_table_rva) : 0));
                }
                snap->status = "GameAssembly up, UnityEntry not found";
                publish(std::move(snap));
                return;
            }
        }

        if (g_roots_at == 0 || now - g_roots_at > 1000)
        {
            game::roots fresh;
            if (!game::resolve_roots(fresh, g_entry))
            {
                g_roots = {};
                g_roots_at = 0;
                snap->status = "entry found, game chain not resolved";
                publish(std::move(snap));
                return;
            }
            if (fresh.battle != g_roots.battle)
                clear_session_camera();
            g_roots = fresh;
            g_roots_at = now;
        }

        if (!g_roots.in_session || !g_roots.battle)
        {
            clear_session_camera();
            snap->status = "in menu / no active session";
            publish(std::move(snap));
            return;
        }

        if (!valid_addr(g_fov_obj) || now - g_fov_at > 1500)
        {
            g_fov_at = now;
            g_fov_obj = resolve_fov_object();
        }

        if (valid_addr(g_roots.world))
        {
            read_players(g_roots.game, g_roots.battle, g_roots.entities, g_roots.world,
                         g_roots.camera, g_roots.local, now, *snap);
            read_hides(g_roots.world, *snap);
            read_party(g_roots.battle, *snap);
        }
        else
        {
            read_frame_state(g_roots.camera, g_roster, 0, *snap, false);
        }

        resolve_missing_names(g_roots.battle, now, *snap);

        {
            char line[64]{};
            std::snprintf(line, sizeof(line), "ok  players %zu", snap->players.size());
            snap->status = line;
        }

        snap->ready = true;
        publish(std::move(snap));
    }

    void fast_tick()
    {
        auto prev = cache::get();
        if (!prev || !prev->ready || !prev->has_camera || !valid_addr(g_roots.camera))
            return;

        auto snap = std::make_shared<cache::snapshot>(*prev);
        snap->sequence = prev->sequence + 1;
        snap->time_ms = GetTickCount64();

        const std::size_t cnt = g_roster.size() < snap->players.size()
            ? g_roster.size() : snap->players.size();

        read_frame_state(g_roots.camera, g_roster, cnt, *snap, cnt > 0);

        static std::uint64_t last_log = 0;
        const std::uint64_t now_log = GetTickCount64();
        if (now_log - last_log > 2000)
        {
            last_log = now_log;
            rlog("cam: matrix=%d fov=%.1f fov_obj=0x%llX native=0x%llX players=%zu",
                 snap->has_matrix ? 1 : 0, snap->fov,
                 static_cast<unsigned long long>(g_fov_obj),
                 static_cast<unsigned long long>(g_native_cam), snap->players.size());
        }

        publish(std::move(snap));
    }

    bool read_view_impl(float (&view)[16], float aspect)
    {
        const auto snap = cache::get();
        if (!snap || !snap->has_camera || aspect <= 0.0f)
            return false;

        float fov = (snap->fov >= 5.0f && snap->fov <= 170.0f) ? snap->fov : 65.0f;
        const float tan_half = std::tan(fov * 3.14159265f / 360.0f);
        if (tan_half <= 0.0001f)
            return false;

        const float sy = 1.0f / tan_half;
        const float sx = sy / aspect;

        const float* e = snap->cam_pos;
        const float* r = snap->cam_right;
        const float* u = snap->cam_up;
        const float* f = snap->cam_fwd;

        view[0] = r[0] * sx; view[1] = u[0] * sy; view[2] = 0.0f; view[3] = f[0];
        view[4] = r[1] * sx; view[5] = u[1] * sy; view[6] = 0.0f; view[7] = f[1];
        view[8] = r[2] * sx; view[9] = u[2] * sy; view[10] = 0.0f; view[11] = f[2];
        view[12] = -(e[0] * r[0] + e[1] * r[1] + e[2] * r[2]) * sx;
        view[13] = -(e[0] * u[0] + e[1] * u[1] + e[2] * u[2]) * sy;
        view[14] = 0.0f;
        view[15] = -(e[0] * f[0] + e[1] * f[1] + e[2] * f[2]);

        return true;
    }

    void run()
    {
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);

        std::uint64_t last_full = 0;

        while (running.load(std::memory_order_relaxed))
        {
            const auto start = std::chrono::steady_clock::now();
            const std::uint64_t now = GetTickCount64();

            if (now - last_full >= static_cast<std::uint64_t>(tick_ms))
            {
                last_full = now;
                tick();
            }
            else
            {
                fast_tick();
            }

            const auto elapsed_us = std::chrono::duration_cast<std::chrono::microseconds>(
                std::chrono::steady_clock::now() - start).count();
            if (elapsed_us < fast_ms * 1000LL)
                precise_wait_us(fast_ms * 1000LL - elapsed_us);
        }

        mem.detach();
    }
}

namespace cache
{

    std::shared_ptr<const snapshot> get()
    {
        std::lock_guard lock(publish_mtx);
        return published;
    }

    bool read_velocity(std::uint64_t model, vector3& out)
    {
        if (!valid_addr(model))
            return false;

        float v[3]{};
        if (!mem.read_raw(model + 0x10, v, sizeof(v)))
            return false;
        if (!std::isfinite(v[0]) || !std::isfinite(v[1]) || !std::isfinite(v[2]))
            return false;

        out = { v[0], v[1], v[2] };
        return true;
    }

    bool read_view(float (&view)[16], float aspect)
    {
        return read_view_impl(view, aspect);
    }

    bool capture_ui_foreground()
    {
        const HWND foreground = GetForegroundWindow();
        if (!foreground)
            return false;

        static HWND s_last_hwnd = nullptr;
        static std::uint64_t s_last_ms = 0;
        static bool s_last_capture = false;

        const std::uint64_t now = GetTickCount64();
        if (foreground == s_last_hwnd && now - s_last_ms < 250)
            return s_last_capture;

        bool is_cap = false;
        DWORD pid = 0;
        GetWindowThreadProcessId(foreground, &pid);
        if (pid)
        {
            HANDLE proc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
            if (proc)
            {
                wchar_t path[MAX_PATH]{};
                DWORD size = MAX_PATH;
                if (QueryFullProcessImageNameW(proc, 0, path, &size) != 0)
                {
                    std::wstring exe(path);
                    const std::size_t cut = exe.find_last_of(L"\\/");
                    if (cut != std::wstring::npos)
                        exe.erase(0, cut + 1);
                    for (wchar_t& c : exe)
                        if (c >= L'A' && c <= L'Z')
                            c = static_cast<wchar_t>(c - L'A' + L'a');
                    is_cap = (exe == L"snippingtool.exe"
                        || exe == L"screensketch.exe"
                        || exe == L"screenclippinghost.exe"
                        || exe == L"gamebar.exe");
                }
                CloseHandle(proc);
            }
        }

        s_last_hwnd = foreground;
        s_last_ms = now;
        s_last_capture = is_cap;
        return is_cap;
    }

    std::uint32_t target_pid()
    {
        return mem.pid();
    }

    bool game_focused()
    {
        const std::uint32_t game_pid = mem.pid();
        if (!game_pid)
            return false;

        const HWND foreground = GetForegroundWindow();
        if (!foreground)
            return false;

        DWORD foreground_pid = 0;
        GetWindowThreadProcessId(foreground, &foreground_pid);

        if (foreground_pid == game_pid || foreground_pid == GetCurrentProcessId())
            return true;

        return capture_ui_foreground();
    }

    void start()
    {
        if (running.exchange(true))
            return;

        worker = std::thread(run);
    }

    void stop()
    {
        if (!running.exchange(false))
            return;

        if (worker.joinable())
            worker.join();
    }
}

