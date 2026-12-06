#pragma once

#include <d3d11.h>

#include <cstdint>
#include <cstring>

#include "item_icon_bytes.h"

namespace Menu
{
    ID3D11ShaderResourceView* LoadIconTexture(const unsigned char* png, int len);
}

namespace weapon_icons
{
    struct entry final
    {
        char fam[24]{};
        ID3D11ShaderResourceView* tex{ nullptr };
        int w{ 0 };
        int h{ 0 };
    };

    inline void family_of(const char* s, char (&o)[24])
    {
        char b[40]{};
        int n = 0;
        for (int i = 0; s[i] && n < 39; ++i)
        {
            char c = s[i];
            if (c == '_' || c == '-')
                continue;
            if (c >= 'A' && c <= 'Z')
                c = static_cast<char>(c + 32);
            b[n++] = c;
        }
        int cut = n;
        int i = n - 1;
        while (i >= 0 && b[i] >= '0' && b[i] <= '9')
            --i;
        if (i >= 0 && i < n - 1 && (b[i] == 'm' || b[i] == 's'))
            cut = (b[i] == 'm' && i > 0 && b[i - 1] == 'l') ? i - 1 : i;
        if (cut <= 0)
            cut = n;
        if (cut > 23)
            cut = 23;
        std::memcpy(o, b, static_cast<std::size_t>(cut));
        o[cut] = '\0';
    }

    inline void png_size(const unsigned char* p, int& w, int& h)
    {
        w = (p[16] << 24) | (p[17] << 16) | (p[18] << 8) | p[19];
        h = (p[20] << 24) | (p[21] << 16) | (p[22] << 8) | p[23];
        if (w <= 0 || w > 512) w = 32;
        if (h <= 0 || h > 512) h = 32;
    }

    inline entry* table()
    {
        static entry items[k_item_png_n];
        static bool loaded = false;
        if (loaded)
            return items;

        bool any = false;
        for (int i = 0; i < k_item_png_n; ++i)
        {
            if (items[i].tex == nullptr)
                items[i].tex = Menu::LoadIconTexture(k_item_png[i].p, k_item_png[i].n);
            if (items[i].tex == nullptr)
                continue;
            if (items[i].fam[0] == '\0')
            {
                family_of(k_item_png[i].name, items[i].fam);
                png_size(k_item_png[i].p, items[i].w, items[i].h);
            }
            any = true;
        }
        if (any)
            loaded = true;
        return items;
    }

    inline ID3D11ShaderResourceView* texture(const char* id, int* out_w = nullptr, int* out_h = nullptr)
    {
        if (id == nullptr || id[0] == '\0')
            return nullptr;

        char fam[24]{};
        family_of(id, fam);
        if (fam[0] == '\0')
            return nullptr;

        entry* items = table();
        for (int i = 0; i < k_item_png_n; ++i)
        {
            if (items[i].tex == nullptr || items[i].fam[0] == '\0')
                continue;
            if (std::strcmp(items[i].fam, fam) != 0)
                continue;
            if (out_w) *out_w = items[i].w;
            if (out_h) *out_h = items[i].h;
            return items[i].tex;
        }
        return nullptr;
    }
}
