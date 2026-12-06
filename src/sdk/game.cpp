#include "game.h"

#include "memory.h"
#include "offsets.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

namespace
{

std::uint64_t class_by_index(std::uint32_t index);
std::uint64_t class_of(std::uint64_t object);

std::uint64_t qword(const std::uint8_t* p)
{
    std::uint64_t v = 0;
    std::memcpy(&v, p, sizeof(v));
    return v;
}

std::int32_t dword(const std::uint8_t* p)
{
    std::int32_t v = 0;
    std::memcpy(&v, p, sizeof(v));
    return v;
}

bool text_at(std::uint64_t address, char* out, std::size_t cap, std::size_t max_chars)
{
    if (address < 0x10000 || address >= 0x7FFFFFFFFFFFull || cap == 0 || max_chars == 0)
        return false;

    char buf[96] = {};
    if (max_chars > sizeof(buf) - 1)
        max_chars = sizeof(buf) - 1;

    if (!mem.read_raw(address, buf, max_chars))
        return false;

    std::size_t n = 0;
    while (n < max_chars && buf[n])
    {
        const unsigned char c = static_cast<unsigned char>(buf[n]);
        if (c < 32 || c > 126)
            return false;
        ++n;
    }

    if (n == 0)
        return false;

    buf[n] = '\0';
    std::memcpy(out, buf, n + 1);
    (void)cap;
    return true;
}

std::uint64_t entry_component(std::uint64_t object)
{
    const std::uint64_t array = mem.read<std::uint64_t>(object + 0x20);
    const std::int32_t count = mem.read<std::int32_t>(object + 0x30);
    if (!valid_addr(array) || count < 1 || count > 256)
        return 0;

    auto is_entry = [](std::uint64_t managed)
    {
        if (!valid_addr(managed))
            return false;
        if (game::class_named(managed, "UnityEntry"))
            return true;

        const std::uint64_t game = mem.read<std::uint64_t>(managed + 0x28);
        if (!valid_addr(game))
            return false;

        bool ok = false;
        for (const std::uint64_t gm_off : { off::game::game_model, off::game::game_model_alt })
        {
            const std::uint64_t gm = mem.read<std::uint64_t>(game + gm_off);
            const bool named = game::class_named(gm, "GameModel");
            if (game::debug_chain)
                std::printf("    is_entry managed=0x%016llX game=0x%016llX gm(0x%llX)=0x%016llX name='%s' -> %d\n",
                            static_cast<unsigned long long>(managed),
                            static_cast<unsigned long long>(game),
                            static_cast<unsigned long long>(gm_off),
                            static_cast<unsigned long long>(gm),
                            game::class_name_of(gm).c_str(), named ? 1 : 0);
            if (named)
                ok = true;
        }
        return ok;
    };

    for (std::int32_t i = 0; i < count; ++i)
    {
        const std::uint64_t native = mem.read<std::uint64_t>(array + (std::uint64_t)i * 0x10 + 8);
        if (!valid_addr(native))
            continue;

        const std::uint64_t cell = mem.read<std::uint64_t>(native + 0x18) & ~7ull;
        const std::uint64_t managed = valid_addr(cell) ? mem.read<std::uint64_t>(cell) : 0;
        if (is_entry(managed))
            return managed;

        const std::uint64_t direct = mem.read<std::uint64_t>(native + 0x28);
        if (is_entry(direct))
            return direct;
    }

    return 0;
}

std::uint64_t scan_gom(std::uint64_t gom)
{
    if (!valid_addr(gom))
        return 0;

    const std::uint64_t lists[] = { 0x18, 0x28, 0x08 };

    for (const std::uint64_t list : lists)
    {
        std::uint64_t node = mem.read<std::uint64_t>(gom + list);
        const std::uint64_t end = mem.read<std::uint64_t>(gom + list - 8);

        for (int n = 0; n < 256 && valid_addr(node) && node != end; ++n)
        {
            const std::uint64_t object = mem.read<std::uint64_t>(node + 0x10);
            char name[64] = {};

            if (valid_addr(object) &&
                text_at(mem.read<std::uint64_t>(object + 0x50), name, sizeof(name), 48) &&
                std::strcmp(name, "UnityEntry") == 0)
            {
                return entry_component(object);
            }

            const std::uint64_t next = mem.read<std::uint64_t>(node + 8);
            if (!valid_addr(next) || next == node)
                break;
            node = next;
        }
    }

    return 0;
}

std::uint64_t scan_type_table(std::uint64_t root){
    if (!valid_addr(root))
        return 0;

    const std::uint64_t entries = mem.read<std::uint64_t>(root);
    const std::uint32_t mask = mem.read<std::uint32_t>(root + 8);
    if (!valid_addr(entries) || mask == 0 || mask > 0x40000)
        return 0;

    const std::uint64_t cap = (std::uint64_t)mask + 1;
    const std::uint64_t bytes = cap * 0x18ull;
    constexpr std::size_t chunk = 0x10000;

    std::vector<std::uint8_t> buffer(chunk);

    for (std::uint64_t off = 0; off < bytes; off += chunk)
    {
        std::size_t n = static_cast<std::size_t>(std::min<std::uint64_t>(bytes - off, chunk));
        n -= n % 0x18;
        if (n < 0x18)
            break;
        if (!mem.read_raw(entries + off, buffer.data(), n))
            continue;

        for (std::size_t i = 0; i + 0x18 <= n; i += 0x18)
        {
            const std::uint32_t key = static_cast<std::uint32_t>(dword(buffer.data() + i + 8));
            if (key == 0xFFFFFFFFu)
                continue;

            const std::uint64_t value = qword(buffer.data() + i + 0x10);
            if (!valid_addr(value))
                continue;

            std::uint64_t node = mem.read<std::uint64_t>(value + 8);
            for (int step = 0; step < 64 && valid_addr(node) && node != value; ++step)
            {
                const std::uint64_t payload = mem.read<std::uint64_t>(node + 0x10);
                char name[64] = {};
                if (valid_addr(payload) &&
                    text_at(mem.read<std::uint64_t>(payload + 0x50), name, sizeof(name), 48) &&
                    std::strcmp(name, "UnityEntry") == 0)
                {
                    return payload;
                }

                const std::uint64_t next = mem.read<std::uint64_t>(node + 8);
                if (!valid_addr(next) || next == node)
                    break;
                node = next;
            }
        }
    }

    return 0;
}

struct pe_text
{
    std::uint64_t base{ 0 };
    std::uint32_t text_rva{ 0 };
    std::uint32_t text_size{ 0 };
    std::uint32_t image_size{ 0 };
    bool ok{ false };
};

pe_text read_pe_text(std::uint64_t base)
{
    pe_text out;
    out.base = base;

    std::uint8_t dos[0x40] = {};
    if (!mem.read_raw(base, dos, sizeof(dos)) || dos[0] != 'M' || dos[1] != 'Z')
        return out;

    std::int32_t lfanew = 0;
    std::memcpy(&lfanew, dos + 0x3C, sizeof(lfanew));
    if (lfanew <= 0 || lfanew > 0x1000)
        return out;

    std::uint8_t nt[0x108] = {};
    if (!mem.read_raw(base + static_cast<std::uint64_t>(lfanew), nt, sizeof(nt)))
        return out;
    if (std::memcmp(nt, "PE\0\0", 4) != 0)
        return out;

    const std::uint16_t sections = *reinterpret_cast<std::uint16_t*>(nt + 6);
    const std::uint16_t opt_size = *reinterpret_cast<std::uint16_t*>(nt + 0x14);
    std::memcpy(&out.image_size, nt + 24 + 56, 4);

    const std::uint64_t table = base + static_cast<std::uint64_t>(lfanew) + 24 + opt_size;
    for (std::uint16_t i = 0; i < sections && i < 96; ++i)
    {
        std::uint8_t sh[40] = {};
        if (!mem.read_raw(table + static_cast<std::uint64_t>(i) * 40, sh, sizeof(sh)))
            break;

        char name[9] = {};
        std::memcpy(name, sh, 8);

        std::uint32_t vsize = 0;
        std::uint32_t vaddr = 0;
        std::uint32_t chars = 0;
        std::memcpy(&vsize, sh + 8, 4);
        std::memcpy(&vaddr, sh + 12, 4);
        std::memcpy(&chars, sh + 36, 4);

        if (!(chars & 0x20000000u) || vsize == 0)
            continue;

        if (std::strncmp(name, ".text", 5) == 0 || out.text_size == 0)
        {
            out.text_rva = vaddr;
            out.text_size = vsize;
        }
        if (std::strncmp(name, ".text", 5) == 0)
            break;
    }

    out.ok = out.text_rva != 0 && out.text_size != 0 && out.image_size != 0;
    return out;
}

std::uint64_t g_class_table = 0;
bool g_class_tried = false;

std::uint64_t find_class_table()
{
    if (g_class_tried)
        return g_class_table;

    g_class_tried = true;

    const pe_text pe = read_pe_text(mem.game_assembly());
    if (game::debug_chain)
        std::printf("pe: ok=%d base=0x%016llX text=0x%X size=0x%X image=0x%X\n",
                    pe.ok ? 1 : 0,
                    static_cast<unsigned long long>(pe.base),
                    pe.text_rva, pe.text_size, pe.image_size);
    if (!pe.ok)
        return 0;

    constexpr std::size_t chunk = 0x100000;
    std::vector<std::uint8_t> buffer(chunk + 16);
    const std::uint64_t text_base = pe.base + pe.text_rva;
    int pattern_hits = 0;
    int candidate_tables = 0;

    for (std::size_t off = 0; off < pe.text_size; off += chunk)
    {
        const std::size_t n = std::min<std::size_t>(chunk + 16,
                                                    static_cast<std::size_t>(pe.text_size) - off);
        if (n < 10 || !mem.read_raw(text_base + off, buffer.data(), n))
            continue;

        for (std::size_t i = 0; i + 10 <= n; ++i)
        {
            if (buffer[i] != 0x48 || buffer[i + 1] != 0x63 || buffer[i + 2] != 0xC8 ||
                buffer[i + 3] != 0x48 || buffer[i + 4] != 0x8B || buffer[i + 5] != 0x05)
            {
                continue;
            }

            std::int32_t disp = 0;
            std::memcpy(&disp, buffer.data() + i + 6, 4);
            ++pattern_hits;
            const std::uint64_t next = text_base + off + i + 10;
            const std::uint64_t slot = next + static_cast<std::int64_t>(disp);
            if (slot < pe.base || slot >= pe.base + pe.image_size)
                continue;

            const std::uint64_t table = mem.read<std::uint64_t>(slot);
            if (!valid_addr(table))
                continue;
            ++candidate_tables;
            if (game::debug_chain && candidate_tables <= 5)
                std::printf("  table candidate slot=0x%016llX table=0x%016llX\n",
                            static_cast<unsigned long long>(slot),
                            static_cast<unsigned long long>(table));

            int good = 0;
            for (int k = 0; k < 64; ++k)
            {
                const std::uint64_t klass = mem.read<std::uint64_t>(table + static_cast<std::uint64_t>(k) * 8);
                if (!valid_addr(klass))
                    continue;
                const std::uint64_t fields = mem.read<std::uint64_t>(klass + 0x80);
                if (valid_addr(fields))
                    ++good;
            }

            if (good < 3)
                continue;

            g_class_table = table;
            if (game::debug_chain)
                std::printf("class_table=0x%016llX slot=0x%016llX good=%d\n",
                            static_cast<unsigned long long>(table),
                            static_cast<unsigned long long>(slot), good);
            return table;
        }
    }

    if (game::debug_chain)
        std::printf("class table scan: pattern_hits=%d candidates=%d\n", pattern_hits, candidate_tables);

    return 0;
}

std::uint64_t class_by_index(std::uint32_t index)
{
    const std::uint64_t table = find_class_table();
    if (!table)
        return 0;

    return mem.read<std::uint64_t>(table + static_cast<std::uint64_t>(index) * 8);
}

std::uint64_t class_of(std::uint64_t object)
{
    return valid_addr(object) ? mem.read<std::uint64_t>(object) : 0;
}

}

namespace game
{

bool debug_chain = false;

bool object_valid(std::uint64_t object)
{
    if (!valid_addr(object))
        return false;

    const std::uint64_t klass = mem.read<std::uint64_t>(object);
    if (!valid_addr(klass))
        return false;

    const std::uint64_t fields = mem.read<std::uint64_t>(klass + 0x80);
    return valid_addr(fields);
}

std::string class_name_of(std::uint64_t object)
{
    if (!valid_addr(object))
        return {};

    const std::uint64_t klass = mem.read<std::uint64_t>(object);
    if (!valid_addr(klass))
        return {};

    const std::uint64_t name = mem.read<std::uint64_t>(klass + off::klass_name);
    char buf[96] = {};
    if (!text_at(name, buf, sizeof(buf), 80))
        return {};

    return buf;
}

bool class_named(std::uint64_t object, const char* want)
{
    const std::string name = class_name_of(object);
    return !name.empty() && name == want;
}

std::uint64_t find_unity_entry(std::uint64_t unity_player_base)
{
    if (!unity_player_base)
        return 0;

    const std::uint64_t gom = mem.read<std::uint64_t>(unity_player_base + off::unity_gom_rva);
    if (valid_addr(gom))
    {
        if (const std::uint64_t entry = scan_gom(gom))
            return entry;
    }

    const std::uint64_t root =
        mem.read<std::uint64_t>(unity_player_base + off::unity_type_table_rva);
    return scan_type_table(root);
}

void debug_probe()
{
    const std::uint64_t up = mem.module(off::unity_player);
    const std::uint64_t ga = mem.game_assembly();
    std::printf("probe: pid=%u ga=0x%016llX up=0x%016llX\n", mem.pid(),
                static_cast<unsigned long long>(ga),
                static_cast<unsigned long long>(up));
    if (!up)
        return;

    const std::uint64_t rvas[] = { off::unity_gom_rva, off::unity_type_table_rva };
    for (const std::uint64_t rva : rvas)
    {
        const std::uint64_t slot = up + rva;
        const std::uint64_t value = mem.read<std::uint64_t>(slot);
        std::printf("slot up+0x%llX = 0x%016llX -> 0x%016llX\n",
                    static_cast<unsigned long long>(rva),
                    static_cast<unsigned long long>(slot),
                    static_cast<unsigned long long>(value));
        if (!valid_addr(value))
            continue;

        std::printf("  head bytes:");
        for (int i = 0; i < 8; ++i)
        {
            const std::uint64_t q = mem.read<std::uint64_t>(value + static_cast<std::uint64_t>(i) * 8);
            std::printf(" %016llX", static_cast<unsigned long long>(q));
        }
        std::printf("\n");

        const std::uint64_t lists[] = { 0x08, 0x18, 0x28 };
        for (const std::uint64_t list : lists)
        {
            std::uint64_t node = mem.read<std::uint64_t>(value + list);
            const std::uint64_t end = mem.read<std::uint64_t>(value + list - 8);
            std::printf("  list +0x%02llX head=0x%016llX end=0x%016llX\n",
                        static_cast<unsigned long long>(list),
                        static_cast<unsigned long long>(node),
                        static_cast<unsigned long long>(end));

            for (int n = 0; n < 64 && valid_addr(node) && node != end; ++n)
            {
                const std::uint64_t object = mem.read<std::uint64_t>(node + 0x10);
                char name[64] = {};
                const bool named = valid_addr(object) &&
                    text_at(mem.read<std::uint64_t>(object + 0x50), name, sizeof(name), 48);
                if (n < 8)
                {
                    std::printf("    node=0x%016llX obj=0x%016llX name='%s'\n",
                                static_cast<unsigned long long>(node),
                                static_cast<unsigned long long>(object),
                                named ? name : "?");
                }

                if (named && std::strcmp(name, "UnityEntry") == 0)
                {
                    std::printf("  UnityEntry object=0x%016llX\n",
                                static_cast<unsigned long long>(object));
                    std::printf("  qwords:");
                    for (int q = 0; q < 12; ++q)
                        std::printf(" %016llX",
                            static_cast<unsigned long long>(
                                mem.read<std::uint64_t>(object + static_cast<std::uint64_t>(q) * 8)));
                    std::printf("\n");

                    const std::uint64_t array = mem.read<std::uint64_t>(object + 0x20);
                    const std::int32_t count = mem.read<std::int32_t>(object + 0x30);
                    std::printf("  +0x20=0x%016llX +0x30 count=%d\n",
                                static_cast<unsigned long long>(array), count);

                    if (valid_addr(array) && count > 0 && count < 32)
                    {
                        for (int c = 0; c < count && c < 6; ++c)
                        {
                            const std::uint64_t entry = array + static_cast<std::uint64_t>(c) * 0x10;
                            const std::uint64_t q0 = mem.read<std::uint64_t>(entry);
                            const std::uint64_t native = mem.read<std::uint64_t>(entry + 8);
                            std::printf("    comp[%d] ent=0x%016llX q0=0x%016llX native=0x%016llX\n",
                                        c, static_cast<unsigned long long>(entry),
                                        static_cast<unsigned long long>(q0),
                                        static_cast<unsigned long long>(native));
                            if (!valid_addr(native))
                                continue;

                            std::printf("      native qwords:");
                            for (int q = 0; q < 8; ++q)
                                std::printf(" %016llX",
                                    static_cast<unsigned long long>(
                                        mem.read<std::uint64_t>(native + static_cast<std::uint64_t>(q) * 8)));
                            std::printf("\n");

                            const std::uint64_t handle = mem.read<std::uint64_t>(native + 0x18) & ~7ull;
                            if (valid_addr(handle))
                            {
                                const std::uint64_t managed = mem.read<std::uint64_t>(handle);
                                std::printf("      handle=0x%016llX managed=0x%016llX class='%s'\n",
                                            static_cast<unsigned long long>(handle),
                                            static_cast<unsigned long long>(managed),
                                            class_name_of(managed).c_str());

                                std::printf("      cell qwords:");
                                for (int q = 0; q < 8; ++q)
                                    std::printf(" %016llX",
                                        static_cast<unsigned long long>(
                                            mem.read<std::uint64_t>(handle + static_cast<std::uint64_t>(q) * 8)));
                                std::printf("\n");

                                if (valid_addr(managed))
                                {
                                    for (int delta = -0x20; delta <= 0x20; delta += 8)
                                    {
                                        const std::uint64_t a = managed + static_cast<std::uint64_t>(static_cast<std::int64_t>(delta));
                                        std::printf("      managed%+d [0x%016llX]=0x%016llX\n", delta,
                                                    static_cast<unsigned long long>(a),
                                                    static_cast<unsigned long long>(mem.read<std::uint64_t>(a)));
                                    }

                                    const std::uint64_t klass = mem.read<std::uint64_t>(managed);
                                    if (valid_addr(klass))
                                    {
                                        const std::uint64_t fields = mem.read<std::uint64_t>(klass + 0x80);
                                        std::printf("      klass=0x%016llX fields=0x%016llX\n",
                                                    static_cast<unsigned long long>(klass),
                                                    static_cast<unsigned long long>(fields));
                                        if (valid_addr(fields))
                                        {
                                            for (int fi = 0; fi < 12; ++fi)
                                            {
                                                const std::uint64_t entry = mem.read<std::uint64_t>(fields + static_cast<std::uint64_t>(fi) * 8);
                                                if (!valid_addr(entry))
                                                    break;
                                                const std::uint64_t namep = mem.read<std::uint64_t>(entry);
                                                char fn[64] = {};
                                                std::printf("        field[%d] info=0x%016llX name='%s'\n",
                                                            fi, static_cast<unsigned long long>(entry),
                                                            text_at(namep, fn, sizeof(fn), 48) ? fn : "?");
                                            }
                                        }
                                    }
                                }
                            }

                            const std::uint64_t cands[4] = {
                                mem.read<std::uint64_t>(native + 0x10),
                                mem.read<std::uint64_t>(native + 0x18) & ~7ull,
                                mem.read<std::uint64_t>(native + 0x20),
                                mem.read<std::uint64_t>(native + 0x28) };
                            for (int ci = 0; ci < 4; ++ci)
                            {
                                const std::uint64_t cand = cands[ci];
                                if (!valid_addr(cand))
                                    continue;
                                const std::uint64_t managed = mem.read<std::uint64_t>(cand);
                                if (!valid_addr(managed))
                                    continue;
                                const std::uint64_t klass = mem.read<std::uint64_t>(managed);
                                std::printf("      cand%d=0x%016llX [cand]=0x%016llX klass=0x%016llX\n",
                                            ci, static_cast<unsigned long long>(cand),
                                            static_cast<unsigned long long>(managed),
                                            static_cast<unsigned long long>(klass));
                                if (!valid_addr(klass))
                                    continue;
                                std::printf("        klass qwords:");
                                for (int q = 0; q < 6; ++q)
                                    std::printf(" %016llX",
                                        static_cast<unsigned long long>(
                                            mem.read<std::uint64_t>(klass + static_cast<std::uint64_t>(q) * 8)));
                                std::printf("\n");
                                char kname[64] = {};
                                const bool ko = text_at(mem.read<std::uint64_t>(klass + 0x10), kname, sizeof(kname), 48);
                                std::printf("        klass+0x10 name='%s'\n", ko ? kname : "?");
                            }

                            for (int off = 0; off <= 0x80; off += 8)
                            {
                                const std::uint64_t v = mem.read<std::uint64_t>(native + static_cast<std::uint64_t>(off));
                                if (!valid_addr(v))
                                    continue;

                                const std::uint64_t candidates[2] = {
                                    v, mem.read<std::uint64_t>(v) };
                                for (int cm = 0; cm < 2; ++cm)
                                {
                                    const std::uint64_t managed = candidates[cm];
                                    if (!valid_addr(managed))
                                        continue;
                                    const std::uint64_t klass = mem.read<std::uint64_t>(managed);
                                    if (klass < 0x7FF000000000ull)
                                        continue;
                                    char kname[64] = {};
                                    if (!text_at(mem.read<std::uint64_t>(klass + 0x10), kname, sizeof(kname), 48))
                                        continue;
                                    std::printf("      HIT off=+0x%02X mode=%d managed=0x%016llX klass=0x%016llX name='%s'\n",
                                                off, cm, static_cast<unsigned long long>(managed),
                                                static_cast<unsigned long long>(klass), kname);
                                }
                            }
                            const std::uint64_t alt = mem.read<std::uint64_t>(native + 0x28);
                            std::printf("      +0x28=0x%016llX class='%s'\n",
                                        static_cast<unsigned long long>(alt),
                                        class_name_of(alt).c_str());
                        }
                    }
                }

                const std::uint64_t next = mem.read<std::uint64_t>(node + 8);
                if (!valid_addr(next) || next == node)
                    break;
                node = next;
            }
        }

        std::printf("  scan_gom -> 0x%016llX\n",
                    static_cast<unsigned long long>(scan_gom(value)));
        std::printf("  scan_table -> 0x%016llX\n",
                    static_cast<unsigned long long>(scan_type_table(value)));
    }
}

bool resolve_roots(roots& out, std::uint64_t unity_entry)
{
    out = {};

    if (!mem.attached() || !mem.game_assembly())
        return false;

    const std::uint64_t entry = unity_entry ? unity_entry
        : find_unity_entry(mem.module(off::unity_player));
    if (!entry)
        return false;

    out.unity_entry = entry;
    out.game = mem.read<std::uint64_t>(entry + off::entry::game);
    if (!valid_addr(out.game))
        return false;

    if (debug_chain)
        std::printf("  Game obj=0x%016llX class='%s'\n",
                    static_cast<unsigned long long>(out.game), class_name_of(out.game).c_str());

    auto probe = [](std::uint64_t gm, std::uint64_t& battle, std::uint64_t& entities,
                    std::uint64_t& world) -> bool
    {
        battle = 0;
        entities = 0;
        world = 0;

        if (!valid_addr(gm))
            return false;

        const std::uint64_t raw = mem.read<std::uint64_t>(gm + off::game_model::battle);
        if (debug_chain)
            std::printf("  probe gm=0x%016llX raw+0x10=0x%016llX valid=%d\n",
                        static_cast<unsigned long long>(gm),
                        static_cast<unsigned long long>(raw),
                        valid_addr(raw) ? 1 : 0);
        battle = raw;
        if (!valid_addr(battle))
            return true;

        entities = mem.read<std::uint64_t>(battle + off::battle::entities);
        if (debug_chain)
            std::printf("    battle=0x%016llX +0x90 entities=0x%016llX valid=%d\n",
                        static_cast<unsigned long long>(battle),
                        static_cast<unsigned long long>(entities),
                        valid_addr(entities) ? 1 : 0);
        if (!valid_addr(entities))
            return false;

        world = mem.read<std::uint64_t>(entities + off::entities::world);
        if (!valid_addr(world))
            world = mem.read<std::uint64_t>(battle + off::battle::world_alt);
        if (debug_chain)
            std::printf("    entities=0x%016llX +0x60 world=0x%016llX valid=%d\n",
                        static_cast<unsigned long long>(entities),
                        static_cast<unsigned long long>(world),
                        valid_addr(world) ? 1 : 0);
        if (!valid_addr(world))
            return false;

        const std::uint64_t dict = mem.read<std::uint64_t>(world + off::world::characters);
        const std::uint64_t entries = mem.read<std::uint64_t>(dict + off::dict::entries);
        const std::int32_t count = mem.read<std::int32_t>(dict + off::dict::count);

        bool any = false;
        if (valid_addr(entries) && count > 0 && count <= 2048)
        {
            std::uint8_t probe_entries[8 * off::dict::entry_stride] = {};
            const std::size_t probe_count = std::min<std::int32_t>(count, 8);
            if (mem.read_raw(entries + off::dict::array_data, probe_entries,
                             probe_count * off::dict::entry_stride))
            {
                for (std::size_t i = 0; i < probe_count; ++i)
                {
                    if (valid_addr(qword(probe_entries + i * off::dict::entry_stride +
                                         off::dict::entry_value)))
                    {
                        any = true;
                        break;
                    }
                }
            }
        }

        if (debug_chain)
            std::printf("    world=0x%016llX dict=0x%016llX entries=0x%016llX count=%d any_entry=%d\n",
                        static_cast<unsigned long long>(world),
                        static_cast<unsigned long long>(dict),
                        static_cast<unsigned long long>(entries), count, any ? 1 : 0);

        return valid_addr(dict) && any;
    };

    const std::uint64_t candidates[2] = {
        mem.read<std::uint64_t>(out.game + off::game::game_model),
        mem.read<std::uint64_t>(out.game + off::game::game_model_alt) };

    std::uint64_t chosen = 0;
    std::uint64_t battle = 0;
    std::uint64_t entities = 0;
    std::uint64_t world = 0;

    for (const std::uint64_t gm : candidates)
    {
        std::uint64_t b = 0;
        std::uint64_t e = 0;
        std::uint64_t w = 0;
        if (!probe(gm, b, e, w))
            continue;
        chosen = gm;
        battle = b;
        entities = e;
        world = w;
        break;
    }

    if (!chosen)
    {

        for (const std::uint64_t gm : candidates)
        {
            if (class_named(gm, "GameModel"))
            {
                chosen = gm;
                break;
            }
        }
        if (!chosen)
        {
            for (const std::uint64_t gm : candidates)
            {
                if (valid_addr(gm))
                {
                    chosen = gm;
                    break;
                }
            }
        }
        if (!chosen)
            return false;
    }

    out.game_model = chosen;
    out.battle = battle;
    out.entities = entities;
    out.world = world;
    out.in_session = valid_addr(battle);

    if (debug_chain)
        std::printf("  GameModel obj=0x%016llX class='%s' battle=0x%016llX entities=0x%016llX world=0x%016llX\n",
                    static_cast<unsigned long long>(out.game_model),
                    class_name_of(out.game_model).c_str(),
                    static_cast<unsigned long long>(out.battle),
                    static_cast<unsigned long long>(out.entities),
                    static_cast<unsigned long long>(out.world));

    if (!out.in_session)
    {
        if (debug_chain)
        {
            std::printf("  no session; scanning GameModel for a BattleModel pointer\n");
            for (std::uint64_t o = 0x08; o <= 0x300; o += 8)
            {
                const std::uint64_t p = mem.read<std::uint64_t>(out.game_model + o);
                if (!valid_addr(p))
                    continue;
                const std::string cls = class_name_of(p);
                if (!cls.empty())
                    std::printf("    gm+0x%03llX -> 0x%016llX class='%s'\n",
                                static_cast<unsigned long long>(o),
                                static_cast<unsigned long long>(p), cls.c_str());
            }
        }
        return true;
    }

    out.camera = mem.read<std::uint64_t>(out.battle + off::battle::camera);

    const std::uint64_t player = mem.read<std::uint64_t>(out.entities + off::entities::player);
    if (valid_addr(player))
        out.local = mem.read<std::uint64_t>(player + 0x20);

    return true;
}

}
