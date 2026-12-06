#pragma once

#include <windows.h>
#include <d3d11.h>
#include <shlobj.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <thread>
#include <filesystem>
#include <fstream>
#include <string>

#include "imgui/imgui.h"
#include "resources/font.h"
#include "../features/cache.h"
#include "item_icons.h"
#include "../core/memory.h"
#include "../core/log.h"
#include "../sdk/offsets.h"

extern bool g_vsync;
extern int g_fpsCap;
extern bool g_streamProof;
extern bool g_menuOpen;

namespace Menu
{
    ID3D11ShaderResourceView* LoadIconTexture(const unsigned char* png, int len);

    inline bool g_vs = false;
    inline bool g_notif = true;
    inline bool g_auto = true;
    inline bool g_sp = false;
    inline float g_fps = 144.0f;
    inline bool g_boxEsp = true;
    inline int g_boxMode = 0;
    inline ImU32 g_boxColor = IM_COL32(255, 255, 255, 255);
    inline bool g_skelEsp = true;
    inline ImU32 g_skelColor = IM_COL32(255, 255, 255, 255);
    inline bool g_nameEsp = true;
    inline ImU32 g_nameColor = IM_COL32(235, 235, 242, 255);
    inline bool g_boxFill = false;
    inline ImU32 g_boxFillTop = IM_COL32(255, 255, 255, 60);
    inline ImU32 g_boxFillBottom = IM_COL32(255, 255, 255, 15);
    inline bool g_arrowEsp = true;
    inline bool g_arrowDist = true;
    inline float g_arrowSize = 12.0f;
    inline float g_arrowMargin = 28.0f;
    inline ImU32 g_arrowColor = IM_COL32(255, 255, 255, 230);
    inline bool g_hideEsp = true;
    inline ImU32 g_hideColor = IM_COL32(120, 200, 255, 255);
    inline ImU32 g_hideUsedColor = IM_COL32(255, 110, 110, 255);
    inline bool g_weaponEsp = true;
    inline ImU32 g_weaponColor = IM_COL32(255, 255, 255, 255);
    inline bool g_distEsp = true;
    inline ImU32 g_distColor = IM_COL32(235, 235, 242, 255);
    inline bool g_teamCheck = true;
    inline bool g_aimEnabled = false;
    inline int g_aimKeyVk = VK_RBUTTON;
    inline int g_aimTarget = 0;
    inline int g_aimMode = 0;
    inline int g_aimMethod = 0;
    inline float g_aimSmooth = 10.0f;
    inline bool g_aimShowFov = true;
    inline float g_aimFov = 180.0f;

    inline bool project_point(const cache::snapshot& s, const rust::vector3& p, float w, float h, ImVec2& out)
    {
        if (s.has_matrix)
        {
            const float* v = s.view;
            const float* m = s.proj;
            const float vx = p.x * v[0] + p.y * v[4] + p.z * v[8] + v[12];
            const float vy = p.x * v[1] + p.y * v[5] + p.z * v[9] + v[13];
            const float vz = p.x * v[2] + p.y * v[6] + p.z * v[10] + v[14];
            const float cw = vx * m[3] + vy * m[7] + vz * m[11] + m[15];
            if (cw <= 0.0001f)
                return false;
            const float cx = vx * m[0] + vy * m[4] + vz * m[8] + m[12];
            const float cy = vx * m[1] + vy * m[5] + vz * m[9] + m[13];
            out.x = (cx / cw * 0.5f + 0.5f) * w;
            out.y = (0.5f - cy / cw * 0.5f) * h;
            return true;
        }

        const float dx = p.x - s.cam_pos[0];
        const float dy = p.y - s.cam_pos[1];
        const float dz = p.z - s.cam_pos[2];
        const float cz = dx * s.cam_fwd[0] + dy * s.cam_fwd[1] + dz * s.cam_fwd[2];
        if (cz <= 0.05f)
            return false;
        const float cx = dx * s.cam_right[0] + dy * s.cam_right[1] + dz * s.cam_right[2];
        const float cy = dx * s.cam_up[0] + dy * s.cam_up[1] + dz * s.cam_up[2];
        const float fov = (s.fov >= 5.0f && s.fov <= 170.0f) ? s.fov : 65.0f;
        const float tan_half = tanf(fov * 3.14159265f / 360.0f);
        const float aspect = w / h;
        out.x = w * 0.5f + (cx / (cz * tan_half * aspect)) * w * 0.5f;
        out.y = h * 0.5f - (cy / (cz * tan_half)) * h * 0.5f;
        return true;
    }

    inline void draw_corner_box(ImDrawList* dl, float x0, float y0, float x1, float y1, ImU32 col)
    {
        x0 = std::floor(x0);
        y0 = std::floor(y0);
        x1 = std::floor(x1);
        y1 = std::floor(y1);

        const float w = x1 - x0;
        const float h = y1 - y0;
        if (w < 4.0f || h < 4.0f)
            return;

        float lineW = std::floor(w * 0.25f);
        float lineH = std::floor(h * 0.25f);
        if (lineW < 3.0f) lineW = 3.0f;
        if (lineH < 3.0f) lineH = 3.0f;
        if (lineW > w * 0.45f) lineW = std::floor(w * 0.45f);
        if (lineH > h * 0.45f) lineH = std::floor(h * 0.45f);

        const ImU32 outline = IM_COL32(0, 0, 0, 255);
        dl->AddRectFilled(ImVec2(x0 - 1.0f, y0 - 1.0f), ImVec2(x0 + lineW + 1.0f, y0 + 2.0f), outline);
        dl->AddRectFilled(ImVec2(x0 - 1.0f, y0 - 1.0f), ImVec2(x0 + 2.0f, y0 + lineH + 1.0f), outline);
        dl->AddRectFilled(ImVec2(x1 - lineW - 1.0f, y0 - 1.0f), ImVec2(x1 + 1.0f, y0 + 2.0f), outline);
        dl->AddRectFilled(ImVec2(x1 - 2.0f, y0 - 1.0f), ImVec2(x1 + 1.0f, y0 + lineH + 1.0f), outline);
        dl->AddRectFilled(ImVec2(x0 - 1.0f, y1 - 2.0f), ImVec2(x0 + lineW + 1.0f, y1 + 1.0f), outline);
        dl->AddRectFilled(ImVec2(x0 - 1.0f, y1 - lineH - 1.0f), ImVec2(x0 + 2.0f, y1 + 1.0f), outline);
        dl->AddRectFilled(ImVec2(x1 - lineW - 1.0f, y1 - 2.0f), ImVec2(x1 + 1.0f, y1 + 1.0f), outline);
        dl->AddRectFilled(ImVec2(x1 - 2.0f, y1 - lineH - 1.0f), ImVec2(x1 + 1.0f, y1 + 1.0f), outline);

        dl->AddRectFilled(ImVec2(x0, y0), ImVec2(x0 + lineW, y0 + 1.0f), col);
        dl->AddRectFilled(ImVec2(x0, y0), ImVec2(x0 + 1.0f, y0 + lineH), col);
        dl->AddRectFilled(ImVec2(x1 - lineW, y0), ImVec2(x1, y0 + 1.0f), col);
        dl->AddRectFilled(ImVec2(x1 - 1.0f, y0), ImVec2(x1, y0 + lineH), col);
        dl->AddRectFilled(ImVec2(x0, y1 - 1.0f), ImVec2(x0 + lineW, y1), col);
        dl->AddRectFilled(ImVec2(x0, y1 - lineH), ImVec2(x0 + 1.0f, y1), col);
        dl->AddRectFilled(ImVec2(x1 - lineW, y1 - 1.0f), ImVec2(x1, y1), col);
        dl->AddRectFilled(ImVec2(x1 - 1.0f, y1 - lineH), ImVec2(x1, y1), col);
    }

    inline void rounded_tri(ImDrawList* dl, const ImVec2& a, const ImVec2& b, const ImVec2& c,
                            float radius, ImU32 col, bool outline = true)
    {
        auto edge = [](const ImVec2& p, const ImVec2& q)
        {
            const float dx = q.x - p.x, dy = q.y - p.y;
            return sqrtf(dx * dx + dy * dy);
        };

        const float limit = std::fmin(edge(a, b), std::fmin(edge(b, c), edge(c, a))) * 0.33f;
        float r = std::fmin(radius, limit);
        if (r < 1.5f)
            r = 1.5f;

        ImVec2 pts[48]{};
        int n = 0;

        auto arc = [&](const ImVec2& v, const ImVec2& prev, const ImVec2& next)
        {
            const ImVec2 d1(prev.x - v.x, prev.y - v.y);
            const ImVec2 d2(next.x - v.x, next.y - v.y);
            float a1 = atan2f(d1.y, d1.x);
            float a2 = atan2f(d2.y, d2.x);
            float da = a2 - a1;
            while (da > 3.14159265f) da -= 6.2831853f;
            while (da < -3.14159265f) da += 6.2831853f;
            constexpr int steps = 7;
            for (int i = 0; i <= steps && n < 48; ++i)
            {
                const float ang = a1 + da * (float)i / (float)steps;
                pts[n++] = ImVec2(v.x + cosf(ang) * r, v.y + sinf(ang) * r);
            }
        };

        arc(a, c, b);
        arc(b, a, c);
        arc(c, b, a);

        dl->AddConvexPolyFilled(pts, n, col);
        if (outline)
            dl->AddPolyline(pts, n, IM_COL32(0, 0, 0, 220), ImDrawFlags_Closed, 1.0f);
    }

    inline bool code_patch(std::uint64_t rva, const void* want, const void* other, int n)
    {
        const std::uint64_t ga = mem.game_assembly();
        if (!ga)
            return false;
        unsigned char cur[8]{};
        if (!mem.read_raw(ga + rva, cur, n))
            return false;
        if (std::memcmp(cur, want, n) == 0)
            return true;
        if (std::memcmp(cur, other, n) != 0)
            return false;
        if (!mem.write_raw(ga + rva, want, n))
            return false;
        unsigned char check[8]{};
        if (!mem.read_raw(ga + rva, check, n))
            return false;
        return std::memcmp(check, want, n) == 0;
    }

    inline bool memaim_lock(bool on)
    {
        static const unsigned char skip_off[2] = { 0x74, 0x21 };
        static const unsigned char skip_on[2] = { 0xEB, 0x21 };
        static const unsigned char store_off[3] = { 0x89, 0x47, 0x38 };
        static const unsigned char cur_xy_off[5] = { 0xF2, 0x0F, 0x10, 0x43, 0x58 };
        static const unsigned char prev_xy_off[5] = { 0xF2, 0x0F, 0x10, 0x43, 0x70 };
        static const unsigned char cur_z_off[3] = { 0x8B, 0x43, 0x60 };
        static const unsigned char prev_z_off[3] = { 0x8B, 0x43, 0x78 };
        static const unsigned char nop5[5] = { 0x90, 0x90, 0x90, 0x90, 0x90 };
        static const unsigned char nop3[3] = { 0x90, 0x90, 0x90 };

        bool ok = code_patch(off::code::look_skip, on ? skip_on : skip_off, on ? skip_off : skip_on, 2);

        const std::uint64_t store[2] = { off::code::store_manual, off::code::store_auto };
        const std::uint64_t cxy[2] = { off::code::cur_xy_manual, off::code::cur_xy_auto };
        const std::uint64_t pxy[2] = { off::code::prev_xy_manual, off::code::prev_xy_auto };
        const std::uint64_t cz[2] = { off::code::cur_z_manual, off::code::cur_z_auto };
        const std::uint64_t pz[2] = { off::code::prev_z_manual, off::code::prev_z_auto };
        for (int i = 0; i < 2; ++i)
        {
            ok &= code_patch(store[i], on ? nop3 : store_off, on ? store_off : nop3, 3);
            ok &= code_patch(cxy[i], on ? nop5 : cur_xy_off, on ? cur_xy_off : nop5, 5);
            ok &= code_patch(pxy[i], on ? nop5 : prev_xy_off, on ? prev_xy_off : nop5, 5);
            ok &= code_patch(cz[i], on ? nop3 : cur_z_off, on ? cur_z_off : nop3, 3);
            ok &= code_patch(pz[i], on ? nop3 : prev_z_off, on ? prev_z_off : nop3, 3);
        }
        return ok;
    }

    inline void outlined_text(ImDrawList* dl, ImFont* font, float size, const ImVec2& pos, ImU32 color, const char* text)
    {
        const ImU32 shadow = IM_COL32(0, 0, 0, (color >> IM_COL32_A_SHIFT) & 0xFFu);
        dl->AddText(font, size, ImVec2(pos.x - 1.0f, pos.y), shadow, text);
        dl->AddText(font, size, ImVec2(pos.x + 1.0f, pos.y), shadow, text);
        dl->AddText(font, size, ImVec2(pos.x, pos.y - 1.0f), shadow, text);
        dl->AddText(font, size, ImVec2(pos.x, pos.y + 1.0f), shadow, text);
        dl->AddText(font, size, pos, color, text);
    }

    inline void RenderOverlays(ImDrawList* dl, int w, int h)
    {
        g_vsync = g_vs;
        g_streamProof = g_sp;
        g_fpsCap = (int)(g_fps + 0.5f);

        static bool memaim_locked = false;
        if (memaim_locked && (!g_aimEnabled || g_aimMethod != 1 || g_menuOpen))
        {
            memaim_lock(false);
            memaim_locked = false;
        }

        if ((!g_boxEsp && !g_nameEsp && !g_skelEsp && !g_arrowEsp && !g_aimEnabled && !g_hideEsp && !g_weaponEsp && !g_distEsp) || !dl || w <= 0 || h <= 0 || !cache::game_focused())
            return;

        const auto snap = cache::get();
        if (!snap || !snap->ready || !snap->has_camera || snap->players.empty())
            return;

        const float W = (float)w;
        const float H = (float)h;

        float dt = ImGui::GetIO().DeltaTime;
        if (dt <= 0.0f || dt > 0.05f)
            dt = 0.016f;
        const float hblend = 1.0f - expf(-dt * 45.0f);

        struct height_state final { std::uint64_t key; float h; };
        static height_state heights[96]{};
        static int next_slot = 0;

        const ImDrawListFlags saved_flags = dl->Flags;
        dl->Flags |= ImDrawListFlags_AntiAliasedLines | ImDrawListFlags_AntiAliasedLinesUseTex | ImDrawListFlags_AntiAliasedFill;

        if (g_aimShowFov && g_aimFov > 0.0f)
        {
            const ImVec2 c(W * 0.5f, H * 0.5f);
            dl->AddCircle(c, g_aimFov + 1.0f, IM_COL32(0, 0, 0, 255), 64, 1.0f);
            dl->AddCircle(c, g_aimFov, IM_COL32(255, 255, 255, 255), 64, 1.0f);
            dl->AddCircle(c, g_aimFov - 1.0f, IM_COL32(0, 0, 0, 255), 64, 1.0f);
        }

        for (const cache::entity& e : snap->players)
        {
            if (e.is_local || e.dead || !e.has_position)
                continue;
            if (g_teamCheck && snap->is_teammate(e.id))
                continue;

            const rust::vector3 feet = e.position;
            const rust::vector3 head = e.has_head
                ? e.head
                : rust::vector3{ e.position.x, e.position.y + e.height, e.position.z };

            ImVec2 f{}, t{};
            if (!project_point(*snap, feet, W, H, f) || !project_point(*snap, head, W, H, t))
                continue;

            const float target_h = std::fabs(f.y - t.y);
            if (target_h < 4.0f || target_h > H * 1.5f)
                continue;

            height_state* st = nullptr;
            for (height_state& s : heights)
            {
                if (s.key == e.address)
                {
                    st = &s;
                    break;
                }
            }
            if (st == nullptr)
            {
                st = &heights[next_slot];
                next_slot = (next_slot + 1) % 96;
                st->key = e.address;
                st->h = target_h;
            }
            st->h += (target_h - st->h) * hblend;

            const float bh = st->h;
            const float bw = bh * 0.63f;
            const float tx = f.x - bw * 0.5f;
            const float ty = f.y - bh;

            if (tx > W || ty > H || tx + bw < 0.0f || ty + bh < 0.0f)
                continue;

            const ImVec2 a(tx + 0.5f, ty + 0.5f), b(tx + bw + 0.5f, ty + bh + 0.5f);
            if (g_boxEsp)
            {
                if (g_boxFill)
                {
                    dl->AddRectFilledMultiColor(ImVec2(tx, ty), ImVec2(tx + bw, ty + bh),
                        g_boxFillTop, g_boxFillTop, g_boxFillBottom, g_boxFillBottom);
                }
                if (g_boxMode == 0)
                {
                    dl->AddRect(a, b, IM_COL32(0, 0, 0, 255), 0.0f, 0, 1.0f);
                    dl->AddRect(ImVec2(a.x + 1.0f, a.y + 1.0f), ImVec2(b.x - 1.0f, b.y - 1.0f),
                                g_boxColor, 0.0f, 0, 1.0f);
                    dl->AddRect(ImVec2(a.x + 2.0f, a.y + 2.0f), ImVec2(b.x - 2.0f, b.y - 2.0f),
                                IM_COL32(0, 0, 0, 255), 0.0f, 0, 1.0f);
                }
                else
                {
                    draw_corner_box(dl, tx, ty, tx + bw, ty + bh, g_boxColor);
                }
            }

            if (g_skelEsp && e.bone_mask != 0 && bh >= 24.0f)
            {
                ImVec2 bp[19]{};
                bool ok[19]{};
                for (int k = 0; k < 19; ++k)
                {
                    if (((e.bone_mask >> k) & 1u) == 0)
                        continue;
                    ok[k] = project_point(*snap, rust::vector3{ e.bones[k][0], e.bones[k][1], e.bones[k][2] }, W, H, bp[k]);
                }
                for (int k = 1; k < 19; ++k)
                {
                    const int parent = e.bone_parent[k];
                    if (parent < 0 || parent >= 19 || !ok[k] || !ok[parent])
                        continue;
                    dl->AddLine(bp[parent], bp[k], IM_COL32(0, 0, 0, 210), 2.5f);
                    dl->AddLine(bp[parent], bp[k], g_skelColor, 1.5f);
                }
            }

            if (g_nameEsp && e.name[0])
            {
                ImFont* nfont = g_pixelFonts[1] ? g_pixelFonts[1] : g_uiFont;
                const float nsize = g_pixelFonts[1] ? 10.0f : 13.0f;
                if (nfont)
                {
                    const ImVec2 ts = nfont->CalcTextSizeA(nsize, FLT_MAX, 0.0f, e.name);
                    outlined_text(dl, nfont, nsize,
                                  ImVec2(f.x - ts.x * 0.5f, ty - ts.y - 3.0f), g_nameColor, e.name);
                }
            }

            float below = ty + bh + 3.0f;
            if (g_distEsp)
            {
                ImFont* df = g_pixelFonts[1] ? g_pixelFonts[1] : g_uiFont;
                const float ds = g_pixelFonts[1] ? 10.0f : 13.0f;
                if (df)
                {
                    char dbuf[16];
                    snprintf(dbuf, sizeof(dbuf), "%dm", (int)(e.distance + 0.5f));
                    const ImVec2 ts = df->CalcTextSizeA(ds, FLT_MAX, 0.0f, dbuf);
                    outlined_text(dl, df, ds, ImVec2(std::floor(f.x - ts.x * 0.5f), below), g_distColor, dbuf);
                    below += ts.y + 1.0f;
                }
            }

            if (g_weaponEsp && e.item[0])
            {
                char label[40]{};
                std::memcpy(label, e.item, sizeof(label) - 1);
                std::size_t len = std::strlen(label);
                if (len > 4 && std::strcmp(label + len - 4, "_s_0") == 0)
                    label[len - 4] = '\0';
                for (char* c = label; *c; ++c)
                    if (*c == '_')
                        *c = ' ';

                ImFont* wf = g_pixelFonts[1] ? g_pixelFonts[1] : g_uiFont;
                const float ws = g_pixelFonts[1] ? 10.0f : 13.0f;

                int iw = 0, ih = 0;
                ID3D11ShaderResourceView* tex = weapon_icons::texture(e.item, &iw, &ih);
                float icon_w = 0.0f, icon_h = 0.0f;
                if (tex && ih > 0)
                {
                    icon_h = 13.0f;
                    icon_w = std::floor(13.0f * (float)iw / (float)ih + 0.5f);
                    if (icon_w < 6.0f) icon_w = 6.0f;
                    if (icon_w > 48.0f) icon_w = 48.0f;
                }

                float y = below;

                if (tex)
                {
                    const float ix = std::floor(f.x - icon_w * 0.5f);
                    dl->AddImage(static_cast<ImTextureID>(reinterpret_cast<std::uintptr_t>(tex)),
                                 ImVec2(ix, y), ImVec2(ix + icon_w, y + icon_h),
                                 ImVec2(0.0f, 0.0f), ImVec2(1.0f, 1.0f), g_weaponColor);
                    y += icon_h + 1.0f;
                }

                if (wf)
                {
                    const ImVec2 ts = wf->CalcTextSizeA(ws, FLT_MAX, 0.0f, label);
                    outlined_text(dl, wf, ws, ImVec2(std::floor(f.x - ts.x * 0.5f), y),
                                  g_weaponColor, label);
                }
            }
        }

        if (g_hideEsp && !snap->hides.empty())
        {
            ImFont* hf = g_pixelFonts[1] ? g_pixelFonts[1] : g_uiFont;
            const float hs = g_pixelFonts[1] ? 10.0f : 13.0f;

            for (const cache::hide_spot& h : snap->hides)
            {
                if (!h.occupied)
                    continue;
                const rust::vector3 wp{ h.position.x, h.position.y + 0.9f, h.position.z };
                ImVec2 s{};
                if (!project_point(*snap, wp, W, H, s))
                    continue;
                if (s.x < -32.0f || s.x > W + 32.0f || s.y < -32.0f || s.y > H + 32.0f)
                    continue;

                const ImU32 col = g_hideUsedColor;
                const float r = 6.0f;
                const ImVec2 pts[4] = {
                    ImVec2(s.x, s.y - r), ImVec2(s.x + r, s.y),
                    ImVec2(s.x, s.y + r), ImVec2(s.x - r, s.y)
                };
                dl->AddConvexPolyFilled(pts, 4, col);
                dl->AddPolyline(pts, 4, IM_COL32(0, 0, 0, 220), ImDrawFlags_Closed, 1.0f);

                if (hf)
                {
                    const char* label = "HIDE";
                    const ImVec2 ts = hf->CalcTextSizeA(hs, FLT_MAX, 0.0f, label);
                    outlined_text(dl, hf, hs, ImVec2(s.x - ts.x * 0.5f, s.y - r - ts.y - 2.0f), col, label);

                    char buf[16];
                    const float dx = h.position.x - snap->cam_pos[0];
                    const float dy = h.position.y - snap->cam_pos[1];
                    const float dz = h.position.z - snap->cam_pos[2];
                    snprintf(buf, sizeof(buf), "%dm", (int)(sqrtf(dx * dx + dy * dy + dz * dz) + 0.5f));
                    const ImVec2 ds = hf->CalcTextSizeA(hs, FLT_MAX, 0.0f, buf);
                    outlined_text(dl, hf, hs, ImVec2(s.x - ds.x * 0.5f, s.y + r + 1.0f), col, buf);
                }
            }
        }
        if (g_arrowEsp)
        {
            const float cx = W * 0.5f;
            const float cy = H * 0.5f;
            float radius = std::fmin(W, H) * 0.5f - g_arrowMargin;
            if (radius < 16.0f)
                radius = 16.0f;

            for (const cache::entity& e : snap->players)
            {
                if (e.is_local || e.dead || !e.has_position)
                    continue;

                if (g_teamCheck && snap->is_teammate(e.id))
                    continue;

                const rust::vector3 head = e.has_head
                    ? e.head
                    : rust::vector3{ e.position.x, e.position.y + e.height, e.position.z };

                ImVec2 sp{};
                if (project_point(*snap, head, W, H, sp) &&
                    sp.x >= 0.0f && sp.x <= W && sp.y >= 0.0f && sp.y <= H)
                    continue;

                const float dx = head.x - snap->cam_pos[0];
                const float dy = head.y - snap->cam_pos[1];
                const float dz = head.z - snap->cam_pos[2];
                float x = dx * snap->cam_right[0] + dy * snap->cam_right[1] + dz * snap->cam_right[2];
                float z = dx * snap->cam_fwd[0] + dy * snap->cam_fwd[1] + dz * snap->cam_fwd[2];

                const float ang = std::atan2(x, z);
                const float sx = std::sin(ang);
                const float sy = -std::cos(ang);
                const float ax = cx + sx * radius;
                const float ay = cy + sy * radius;

                const float sz = g_arrowSize;
                const ImVec2 u(sx, sy);
                const ImVec2 v(-sy, sx);
                const float L = sz * 2.0f;
                const float H = sz * 1.7f;
                const float notch = L * 0.30f;

                const ImVec2 tip(ax + u.x * (L * 0.5f), ay + u.y * (L * 0.5f));
                const ImVec2 bt(tip.x - u.x * L - v.x * (H * 0.5f), tip.y - u.y * L - v.y * (H * 0.5f));
                const ImVec2 bb(tip.x - u.x * L + v.x * (H * 0.5f), tip.y - u.y * L + v.y * (H * 0.5f));
                const ImVec2 nt(tip.x - u.x * (L - notch), tip.y - u.y * (L - notch));

                ImVec2 t1[3] = { tip, bt, nt };
                ImVec2 t2[3] = { tip, nt, bb };
                dl->AddConvexPolyFilled(t1, 3, g_arrowColor);
                dl->AddConvexPolyFilled(t2, 3, g_arrowColor);

                ImVec2 outline[4] = { tip, bt, nt, bb };
                dl->AddPolyline(outline, 4, IM_COL32(0, 0, 0, 220), ImDrawFlags_Closed, 1.0f);

                if (g_arrowDist)
                {
                    ImFont* af = g_pixelFonts[1] ? g_pixelFonts[1] : g_uiFont;
                    const float as = g_pixelFonts[1] ? 10.0f : 13.0f;
                    if (af)
                    {
                        char buf[16];
                        snprintf(buf, sizeof(buf), "%dm", (int)(e.distance + 0.5f));
                        const ImVec2 ts = af->CalcTextSizeA(as, FLT_MAX, 0.0f, buf);
                        float text_x = ax - ts.x * 0.5f;
                        float text_y = ay + sz * 1.2f + 3.0f;
                        if (text_y + ts.y > H - 2.0f)
                            text_y = ay - sz * 1.2f - 3.0f - ts.y;
                        if (text_x < 2.0f)
                            text_x = 2.0f;
                        if (text_x + ts.x > W - 2.0f)
                            text_x = W - 2.0f - ts.x;
                        outlined_text(dl, af, as, ImVec2(text_x, text_y), g_arrowColor, buf);
                    }
                }
            }
        }

        bool aim_active = false;
        if (!g_menuOpen && g_aimEnabled)
        {
            static bool aim_toggle = false;
            static bool aim_prev = false;
            if (g_aimMode == 2)
            {
                aim_active = true;
            }
            else if (g_aimKeyVk)
            {
                const bool down = (GetAsyncKeyState(g_aimKeyVk) & 0x8000) != 0;
                if (g_aimMode == 1)
                {
                    if (down && !aim_prev)
                        aim_toggle = !aim_toggle;
                    aim_prev = down;
                    aim_active = aim_toggle;
                }
                else
                {
                    aim_active = down;
                }
            }
        }

        if (aim_active)
        {
            const float cx = W * 0.5f;
            const float cy = H * 0.5f;
            const float fov2 = g_aimFov * g_aimFov;
            bool found = false;
            float best = fov2;
            ImVec2 target{};
            rust::vector3 aimWorld{};
            const cache::entity* bestEnt = nullptr;
            float bestDist = 0.0f;

            for (const cache::entity& e : snap->players)
            {
                if (e.is_local || e.dead || !e.has_position)
                    continue;

                int idx = g_aimTarget == 0 ? 4 : (g_aimTarget == 1 ? 2 : (g_aimTarget == 2 ? 7 : 11));
                rust::vector3 p{};
                if ((e.bone_mask & (1u << idx)) != 0)
                    p = rust::vector3{ e.bones[idx][0], e.bones[idx][1], e.bones[idx][2] };
                else if (e.has_head)
                    p = e.head;
                else
                    p = rust::vector3{ e.position.x, e.position.y + e.height * 0.6f, e.position.z };

                ImVec2 s{};
                if (!project_point(*snap, p, W, H, s))
                    continue;

                const float dx = s.x - cx;
                const float dy = s.y - cy;
                const float d2 = dx * dx + dy * dy;
                if (d2 < best)
                {
                    best = d2;
                    target = s;
                    aimWorld = p;
                    bestEnt = &e;
                    bestDist = e.distance;
                    found = true;
                }
            }

            if (found && bestEnt != nullptr)
            {
                const float lead = std::clamp(bestDist / 900.0f, 0.03f, 0.30f);
                rust::vector3 vel{};
                if (cache::read_velocity(bestEnt->velocity_model, vel))
                {
                    aimWorld.x += vel.x * lead;
                    aimWorld.y += vel.y * lead;
                    aimWorld.z += vel.z * lead;
                }

                ImVec2 projected{};
                if (project_point(*snap, aimWorld, W, H, projected))
                    target = projected;

                if (g_aimMethod == 0)
                {
                    static float acc_x = 0.0f;
                    static float acc_y = 0.0f;
                    const float step = 1.0f / (1.0f + g_aimSmooth);
                    acc_x += (target.x - cx) * step;
                    acc_y += (target.y - cy) * step;
                    const int mx = (int)acc_x;
                    const int my = (int)acc_y;
                    acc_x -= (float)mx;
                    acc_y -= (float)my;
                    if (mx != 0 || my != 0)
                        mouse_event(MOUSEEVENTF_MOVE, mx, my, 0, 0);
                }
                else
                {
                    const float dx = aimWorld.x - snap->cam_pos[0];
                    const float dy = aimWorld.y - snap->cam_pos[1];
                    const float dz = aimWorld.z - snap->cam_pos[2];
                    const float len = sqrtf(dx * dx + dy * dy + dz * dz);
                    const float horiz = sqrtf(dx * dx + dz * dz);
                    if (len > 0.01f && horiz > 0.001f)
                    {
                        const float look[2] = { atan2f(dx, dz), -atan2f(dy, horiz) };
                        const std::uint64_t battle = snap->battle;
                        if (valid_addr(battle))
                        {
                            if (!memaim_locked)
                            {
                                const bool lock_ok = memaim_lock(true);
                                rlog("memaim: lock %s", lock_ok ? "ok" : "failed");
                                memaim_locked = true;
                            }

                            const std::uint64_t input = mem.read<std::uint64_t>(battle + off::battle::input);
                            if (valid_addr(input))
                            {
                                mem.write_raw(input + off::input::look, look, sizeof(look));
                                const unsigned char one = 1;
                                mem.write_raw(input + off::input::look_changed, &one, sizeof(one));
                                const int zero = 0;
                                mem.write_raw(input + off::input::shot_look, &zero, sizeof(zero));
                            }

                            const float dir[3] = { dx / len, dy / len, dz / len };
                            const std::uint64_t shots[2] = {
                                mem.read<std::uint64_t>(battle + off::battle::shot_auto),
                                mem.read<std::uint64_t>(battle + off::battle::shot_single)
                            };
                            for (const std::uint64_t shot : shots)
                            {
                                if (valid_addr(shot))
                                    mem.write_raw(shot + off::shot::look, dir, sizeof(dir));
                            }

                            const std::uint64_t ents = mem.read<std::uint64_t>(battle + off::battle::entities);
                            const std::uint64_t player = valid_addr(ents)
                                ? mem.read<std::uint64_t>(ents + off::entities::player) : 0;
                            const std::uint64_t local = valid_addr(player)
                                ? mem.read<std::uint64_t>(player + off::entities::player_server) : 0;
                            const std::uint64_t look_obj = valid_addr(local)
                                ? mem.read<std::uint64_t>(local + off::chr::look) : 0;
                            if (valid_addr(look_obj))
                            {
                                mem.write_raw(look_obj + 0x1C, &look[0], sizeof(float));
                                mem.write_raw(look_obj + 0x20, &look[1], sizeof(float));
                                mem.write_raw(look_obj + 0x10, dir, sizeof(dir));
                            }
                        }
                    }
                }
            }
        }

        if (!aim_active && memaim_locked)
        {
            memaim_lock(false);
            memaim_locked = false;
        }

        dl->Flags = saved_flags;
    }

    inline std::string ConfigDir()
    {
        char p[MAX_PATH] = { 0 };
        SHGetFolderPathA(nullptr, CSIDL_DESKTOPDIRECTORY, nullptr, 0, p);
        return std::string(p) + "\\configs";
    }

    inline std::string ConfigPath(const char* file)
    {
        return (file && *file) ? std::string(file) : ConfigDir() + "\\Monarch.ini";
    }

    inline void SaveConfig(const char* file = nullptr)
    {
        std::error_code ec;
        const std::filesystem::path path(ConfigPath(file));
        std::filesystem::create_directories(path.parent_path(), ec);
        std::ofstream f(path, std::ios::trunc);
        if (!f) return;
        f << "vsync " << (g_vs ? 1 : 0) << "\n";
        f << "notifications " << (g_notif ? 1 : 0) << "\n";
        f << "autosave " << (g_auto ? 1 : 0) << "\n";
        f << "streamproof " << (g_sp ? 1 : 0) << "\n";
        f << "fps " << g_fps << "\n";
        f << "box " << (g_boxEsp ? 1 : 0) << "\n";
        f << "box_col " << (unsigned)g_boxColor << "\n";
        f << "box_mode " << g_boxMode << "\n";
        f << "skel " << (g_skelEsp ? 1 : 0) << "\n";
        f << "skel_col " << (unsigned)g_skelColor << "\n";
        f << "box_fill " << (g_boxFill ? 1 : 0) << "\n";
        f << "box_fill_top " << (unsigned)g_boxFillTop << "\n";
        f << "box_fill_bot " << (unsigned)g_boxFillBottom << "\n";
        f << "name " << (g_nameEsp ? 1 : 0) << "\n";
        f << "name_col " << (unsigned)g_nameColor << "\n";
        f << "arrows " << (g_arrowEsp ? 1 : 0) << "\n";
        f << "arrow_col " << (unsigned)g_arrowColor << "\n";
        f << "arrow_size " << g_arrowSize << "\n";
        f << "arrow_margin " << g_arrowMargin << "\n";
        f << "arrow_dist " << (g_arrowDist ? 1 : 0) << "\n";
        f << "hides " << (g_hideEsp ? 1 : 0) << "\n";
        f << "hide_col " << (unsigned)g_hideColor << "\n";
        f << "hide_used_col " << (unsigned)g_hideUsedColor << "\n";
        f << "weapon " << (g_weaponEsp ? 1 : 0) << "\n";
        f << "weapon_col " << (unsigned)g_weaponColor << "\n";
        f << "dist " << (g_distEsp ? 1 : 0) << "\n";
        f << "dist_col " << (unsigned)g_distColor << "\n";
        f << "team " << (g_teamCheck ? 1 : 0) << "\n";
        f << "aim " << (g_aimEnabled ? 1 : 0) << "\n";
        f << "aim_key " << g_aimKeyVk << "\n";
        f << "aim_target " << g_aimTarget << "\n";
        f << "aim_mode " << g_aimMode << "\n";
        f << "aim_method " << g_aimMethod << "\n";
        f << "aim_smooth " << g_aimSmooth << "\n";
        f << "aim_fov " << g_aimFov << "\n";
        f << "aim_showfov " << (g_aimShowFov ? 1 : 0) << "\n";
    }

    inline void LoadConfig(const char* file = nullptr)
    {
        std::ifstream f(ConfigPath(file));
        if (!f) return;
        std::string k;
        while (f >> k)
        {
            if (k == "vsync") { int v; f >> v; g_vs = v != 0; }
            else if (k == "notifications") { int v; f >> v; g_notif = v != 0; }
            else if (k == "autosave") { int v; f >> v; g_auto = v != 0; }
            else if (k == "streamproof") { int v; f >> v; g_sp = v != 0; }
            else if (k == "box") { int v; f >> v; g_boxEsp = v != 0; }
            else if (k == "box_col") { unsigned v = 0; f >> v; g_boxColor = IM_COL32((v >> 16) & 0xFF, (v >> 8) & 0xFF, v & 0xFF, (v >> 24) & 0xFF); }
            else if (k == "box_mode") { int v = 0; f >> v; g_boxMode = (v == 1) ? 1 : 0; }
            else if (k == "skel") { int v; f >> v; g_skelEsp = v != 0; }
            else if (k == "skel_col") { unsigned v = 0; f >> v; g_skelColor = IM_COL32((v >> 16) & 0xFF, (v >> 8) & 0xFF, v & 0xFF, (v >> 24) & 0xFF); }
            else if (k == "box_fill") { int v; f >> v; g_boxFill = v != 0; }
            else if (k == "box_fill_top") { unsigned v = 0; f >> v; g_boxFillTop = IM_COL32((v >> 16) & 0xFF, (v >> 8) & 0xFF, v & 0xFF, (v >> 24) & 0xFF); }
            else if (k == "box_fill_bot") { unsigned v = 0; f >> v; g_boxFillBottom = IM_COL32((v >> 16) & 0xFF, (v >> 8) & 0xFF, v & 0xFF, (v >> 24) & 0xFF); }
            else if (k == "name") { int v; f >> v; g_nameEsp = v != 0; }
            else if (k == "name_col") { unsigned v = 0; f >> v; g_nameColor = IM_COL32((v >> 16) & 0xFF, (v >> 8) & 0xFF, v & 0xFF, (v >> 24) & 0xFF); }
            else if (k == "arrows") { int v; f >> v; g_arrowEsp = v != 0; }
            else if (k == "arrow_col") { unsigned v = 0; f >> v; g_arrowColor = IM_COL32((v >> 16) & 0xFF, (v >> 8) & 0xFF, v & 0xFF, (v >> 24) & 0xFF); }
            else if (k == "arrow_size") { float v = 12.0f; f >> v; g_arrowSize = std::clamp(v, 6.0f, 28.0f); }
            else if (k == "arrow_margin") { float v = 28.0f; f >> v; g_arrowMargin = std::clamp(v, 8.0f, 160.0f); }
            else if (k == "arrow_dist") { int v; f >> v; g_arrowDist = v != 0; }
            else if (k == "hides") { int v; f >> v; g_hideEsp = v != 0; }
            else if (k == "hide_col") { unsigned v = 0; f >> v; g_hideColor = IM_COL32((v >> 16) & 0xFF, (v >> 8) & 0xFF, v & 0xFF, (v >> 24) & 0xFF); }
            else if (k == "hide_used_col") { unsigned v = 0; f >> v; g_hideUsedColor = IM_COL32((v >> 16) & 0xFF, (v >> 8) & 0xFF, v & 0xFF, (v >> 24) & 0xFF); }
            else if (k == "weapon") { int v; f >> v; g_weaponEsp = v != 0; }
            else if (k == "weapon_col") { unsigned v = 0; f >> v; g_weaponColor = IM_COL32((v >> 16) & 0xFF, (v >> 8) & 0xFF, v & 0xFF, (v >> 24) & 0xFF); }
            else if (k == "dist") { int v; f >> v; g_distEsp = v != 0; }
            else if (k == "dist_col") { unsigned v = 0; f >> v; g_distColor = IM_COL32((v >> 16) & 0xFF, (v >> 8) & 0xFF, v & 0xFF, (v >> 24) & 0xFF); }
            else if (k == "team") { int v; f >> v; g_teamCheck = v != 0; }
            else if (k == "aim") { int v; f >> v; g_aimEnabled = v != 0; }
            else if (k == "aim_key") { int v = VK_RBUTTON; f >> v; g_aimKeyVk = v; }
            else if (k == "aim_target") { int v = 0; f >> v; g_aimTarget = std::clamp(v, 0, 3); }
            else if (k == "aim_mode") { int v = 0; f >> v; g_aimMode = std::clamp(v, 0, 2); }
            else if (k == "aim_method") { int v = 0; f >> v; g_aimMethod = std::clamp(v, 0, 1); }
            else if (k == "aim_smooth") { float v = 10.0f; f >> v; g_aimSmooth = std::clamp(v, 0.0f, 50.0f); }
            else if (k == "aim_fov") { float v = 180.0f; f >> v; g_aimFov = std::clamp(v, 20.0f, 400.0f); }
            else if (k == "aim_showfov") { int v; f >> v; g_aimShowFov = v != 0; }
            else if (k == "fps")
            {
                float v; f >> v;
                g_fps = std::clamp(v, 30.0f, 240.0f);
            }
            else
            {
                std::string skip;
                std::getline(f, skip);
            }
        }
    }

    inline void ConfigTick()
    {
        static bool loaded = false;
        if (!loaded)
        {
            loaded = true;
            LoadConfig();
        }
        static auto last = std::chrono::steady_clock::now();
        const auto now = std::chrono::steady_clock::now();
        if (now - last >= std::chrono::seconds(5))
        {
            last = now;
            SaveConfig();
        }
    }
}
