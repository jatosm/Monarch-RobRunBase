#pragma once

#include <d3d11.h>

#include "imgui/imgui.h"
#include "resources/font.h"
#include "resources/logo_monarch.h"
#include "components.h"
#include "theme.h"
#include "overlay_draw.h"
#include "../features/cache.h"
#include <cstdio>
#include <cstdlib>
#include <cfloat>
#include <cctype>
#include <string>
#include <vector>
#include <fstream>
#include <filesystem>
#include <algorithm>
#include <Windows.h>
#include <shlobj.h>
#include <cstring>

namespace Menu {

    inline constexpr int MENU_WIDTH = 760;
    inline constexpr int MENU_HEIGHT = 650;
    inline constexpr float MENU_RADIUS = 2.0f;

    inline void RenderMenu(bool open)
    {
        ConfigTick();

        if (!open || !cache::game_focused())
            return;

        static ImVec2 s_pos(60.0f, 50.0f), s_target(60.0f, 50.0f);
        static bool s_drag = false;
        ImGuiIO& io = ImGui::GetIO();
        float dk = io.DeltaTime * 20.0f;
        if (dk > 1.0f) dk = 1.0f;
        if (s_drag)
        {
            s_target.x += io.MouseDelta.x;
            s_target.y += io.MouseDelta.y;
        }

        s_pos.x += (s_target.x - s_pos.x) * dk;
        s_pos.y += (s_target.y - s_pos.y) * dk;
        ImGui::SetNextWindowPos(s_pos, ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2((float)MENU_WIDTH, (float)MENU_HEIGHT), ImGuiCond_Always);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, MENU_RADIUS);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
        ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(45.0f / 255.0f, 45.0f / 255.0f, 45.0f / 255.0f, 1.0f));
        ImGui::Begin("##menu", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoCollapse);
        {
            const ImVec2 wp = ImGui::GetWindowPos();
            const ImVec2 ws = ImGui::GetWindowSize();
            ImDrawList* dl = ImGui::GetWindowDrawList();

            static float ch = 0.92f, cs = 0.55f, cv = 1.0f, calpha = 1.0f;
            static bool cOpen = false;
            static int s_sel = 0;
            static bool bmOpen = false;
            static int bmFrame = -1;
            static ImVec2 bmF0(0.0f, 0.0f), bmF1(0.0f, 0.0f);
            static bool atOpen = false;
            static int atFrame = -1;
            static ImVec2 atF0(0.0f, 0.0f), atF1(0.0f, 0.0f);
            static bool kcOpen = false;
            static int kcFrame = -1;
            static ImVec2 kcF0(0.0f, 0.0f), kcF1(0.0f, 0.0f);
            static bool mmOpen = false;
            static int mmFrame = -1;
            static ImVec2 mmF0(0.0f, 0.0f), mmF1(0.0f, 0.0f);
            static ImU32* cPtr = nullptr;
            static ImVec2 cAnchor(400.0f, 200.0f);
            static int cOpenFrame = -1;
            static ImU32* const thCols[7] = { &kPink, &kCardBg, &kPanelBg, &kText, &kLine, &kHover, &kTrack };
            static const ImU32 thDefaults[7] = {
                IM_COL32(255, 139, 179, 255), IM_COL32(51, 51, 51, 255), IM_COL32(51, 51, 51, 255), IM_COL32(226, 226, 233, 255),
                IM_COL32(255, 255, 255, 20), IM_COL32(255, 255, 255, 14), IM_COL32(255, 255, 255, 40)
            };
            static bool ctxOpen = false;
            static ImU32* ctxPtr = nullptr;
            static ImU32 ctxDefault = 0;
            static ImVec2 ctxPos;
            static int ctxFrame = -1;

            static float gA[4] = { 0.0f, 1.0f, 1.0f, 0.0f };
            static float g_fpsA = 144.0f;

            static char cfgName[48] = "";
            static char cfgSearch[32] = "";
            static std::vector<std::string> cfgList;
            static bool cfgRefresh = true;
            static std::string cfgSel;
            static float cfgToastT = 0.0f;
            static char cfgToastBody[64] = "";
            static const std::string cfgDir = []
            {
                char p[MAX_PATH] = { 0 };
                SHGetFolderPathA(nullptr, CSIDL_DESKTOPDIRECTORY, nullptr, 0, p);
                return std::string(p) + "\\configs";
            }();

            auto cfgClean = [](const char* buf)
            {
                std::string out;
                for (const char* c = buf; c && *c && out.size() < 40; ++c)
                {
                    if (std::strchr("\\/:*?\"<>|", *c)) continue;
                    out.push_back(*c);
                }
                size_t a = out.find_first_not_of(" \t");
                size_t b = out.find_last_not_of(" \t");
                out = (a == std::string::npos) ? std::string() : out.substr(a, b - a + 1);
                if (out.size() > 4 && out.substr(out.size() - 4) == ".ini") out = out.substr(0, out.size() - 4);
                return out;
            };
            auto saveCfg = [](const std::string& n)
            {
                std::error_code ec;
                std::filesystem::create_directories(cfgDir, ec);
                SaveConfig((cfgDir + "\\" + n + ".ini").c_str());
                snprintf(cfgToastBody, sizeof(cfgToastBody), "%s.ini", n.c_str());
                cfgToastT = 2.2f;
            };

            auto loadPick = [&](ImU32* p, ImVec2 anchor)
            {
                cPtr = p;
                cOpen = true;
                cOpenFrame = ImGui::GetFrameCount();
                cAnchor = anchor;
                if (cAnchor.x + 20.0f > wp.x + ws.x - 8.0f)
                    cAnchor.x = wp.x + ws.x - 28.0f;
                if (cAnchor.y + 168.0f > wp.y + ws.y - 6.0f)
                    cAnchor.y = wp.y + ws.y - 174.0f;
                const float r = ((*p >> IM_COL32_R_SHIFT) & 0xFF) / 255.0f;
                const float g = ((*p >> IM_COL32_G_SHIFT) & 0xFF) / 255.0f;
                const float b = ((*p >> IM_COL32_B_SHIFT) & 0xFF) / 255.0f;
                calpha = ((*p >> IM_COL32_A_SHIFT) & 0xFF) / 255.0f;
                ImGui::ColorConvertRGBtoHSV(r, g, b, ch, cs, cv);
            };

            const ImVec2 cp0(cAnchor.x - 150.0f, cAnchor.y + 26.0f), cp1(cp0.x + 170.0f, cp0.y + 142.0f);
            const ImVec2 ca(cp0.x + 8.0f, cp0.y + 8.0f), cbb(cp1.x - 8.0f, cp0.y + 94.0f);
            const ImVec2 ch0(ca.x, cp0.y + 102.0f), ch1(cbb.x, cp0.y + 114.0f);
            const ImVec2 ct0(ca.x, cp0.y + 122.0f), ct1(cbb.x, cp0.y + 134.0f);
            if (cOpen)
            {
                ImGui::SetCursorScreenPos(ca);
                ImGui::PushID(560);
                ImGui::InvisibleButton("##svE", ImVec2(cbb.x - ca.x, cbb.y - ca.y));
                if (ImGui::IsItemActive())
                {
                    cs = (io.MousePos.x - ca.x) / (cbb.x - ca.x);
                    cv = 1.0f - (io.MousePos.y - ca.y) / (cbb.y - ca.y);
                    if (cs < 0.0f) cs = 0.0f;
                    if (cs > 1.0f) cs = 1.0f;
                    if (cv < 0.0f) cv = 0.0f;
                    if (cv > 1.0f) cv = 1.0f;
                }
                ImGui::PopID();
                ImGui::SetCursorScreenPos(ch0);
                ImGui::PushID(561);
                ImGui::InvisibleButton("##hueE", ImVec2(ch1.x - ch0.x, ch1.y - ch0.y));
                if (ImGui::IsItemActive())
                {
                    ch = (io.MousePos.x - ch0.x) / (ch1.x - ch0.x);
                    if (ch < 0.0f) ch = 0.0f;
                    if (ch > 1.0f) ch = 1.0f;
                }
                ImGui::PopID();
                ImGui::SetCursorScreenPos(ct0);
                ImGui::PushID(562);
                ImGui::InvisibleButton("##alpE", ImVec2(ct1.x - ct0.x, ct1.y - ct0.y));
                if (ImGui::IsItemActive())
                {
                    calpha = (io.MousePos.x - ct0.x) / (ct1.x - ct0.x);
                    if (calpha < 0.0f) calpha = 0.0f;
                    if (calpha > 1.0f) calpha = 1.0f;
                }
                ImGui::PopID();
            }

            if (ImGui::IsMouseClicked(0) && !ImGui::IsAnyItemHovered()
                && io.MousePos.y >= s_pos.y && io.MousePos.y < s_pos.y + 56.0f
                && io.MousePos.x >= s_pos.x && io.MousePos.x < s_pos.x + (float)MENU_WIDTH)
                s_drag = true;
            if (!ImGui::IsMouseDown(0))
                s_drag = false;

            dl->AddLine(ImVec2(wp.x + 190.0f, wp.y), ImVec2(wp.x + 190.0f, wp.y + ws.y), IM_COL32(255, 255, 255, 20));

            static ID3D11ShaderResourceView* s_logo = nullptr;
            if (!s_logo)
                s_logo = LoadIconTexture(LOGO_MONARCH_PNG, (int)LOGO_MONARCH_PNG_SIZE);
            if (s_logo)
            {
                const float LW = 174.0f, LH = 58.0f;
                ImVec2 l0(wp.x + 8.0f, wp.y + 12.0f);
                dl->AddImage((ImTextureID)s_logo, l0, ImVec2(l0.x + LW, l0.y + LH));
            }

            {
                const float topH = 56.0f;
                const float cx = wp.x + 190.0f;
                dl->AddLine(ImVec2(cx, wp.y + topH), ImVec2(wp.x + ws.x, wp.y + topH), IM_COL32(255, 255, 255, 20));

                const ImVec2 s0(cx + 20.0f, wp.y + 12.0f), s1(cx + 110.0f, wp.y + 44.0f);
                ImGui::SetCursorScreenPos(s0);
                ImGui::PushID(1100);
                const bool svClicked = ImGui::InvisibleButton("##save", ImVec2(90.0f, 32.0f));
                const bool svHot = ImGui::IsItemHovered();
                ImGui::PopID();
                dl->AddRectFilled(s0, s1, IM_COL32(255, 255, 255, svHot ? 18 : 8), 4.0f);
                dl->AddRect(s0, s1, IM_COL32(255, 255, 255, svHot ? 55 : 34), 4.0f);
                dl->AddText(g_iconFont, 14.0f, ImVec2(s0.x + 12.0f, s0.y + 9.0f), IM_COL32(226, 226, 233, 255), ICON_FA_SAVE);
                dl->AddText(g_uiFont, 15.0f, ImVec2(s0.x + 34.0f, s0.y + 8.0f), svHot ? IM_COL32(255, 255, 255, 255) : IM_COL32(226, 226, 233, 255), "Save");
                if (svClicked)
                {
                    std::string nm = cfgSel;
                    if (nm.empty()) nm = cfgClean(cfgName);
                    if (!nm.empty())
                    {
                        saveCfg(nm);
                        cfgSel = nm;
                        cfgName[0] = '\0';
                        cfgRefresh = true;
                    }
                }
            }

            {
                const float x0 = wp.x + 200.0f;
                const float x1 = wp.x + ws.x - 10.0f;
                const float colW = (x1 - x0 - 12.0f) * 0.5f;
                const float cL = x0, cR = x0 + colW + 12.0f;
                const float y0 = wp.y + 70.0f;
                const float H = (wp.y + ws.y - 10.0f) - y0;
                const float gap = 12.0f;

                const ImU32 cardBg = kCardBg;

                auto card = [&](float x, float y, float w, float h, const char* title)
                {
                    dl->AddRectFilled(ImVec2(x, y), ImVec2(x + w, y + h), cardBg, 4.0f);
                    dl->AddRect(ImVec2(x + 0.5f, y + 0.5f), ImVec2(x + w - 0.5f, y + h - 0.5f), IM_COL32(255, 255, 255, 20), 4.0f, 0, 1.0f);
                    dl->AddText(g_uiFont, 13.0f, ImVec2(x + 10.0f, y + 8.0f), IM_COL32(236, 236, 242, 255), title);
                };

                const float themeH = 252.0f;
                const float setH = H - themeH - gap;

                if (s_sel == 0)
                {
                    card(cL, y0, colW, H, "Aim");

                    const float lx = cL + 12.0f;
                    const float rx = cL + colW - 12.0f;
                    float cy = y0 + 46.0f;

                    static bool aimCap = false;
                    static float aimAnim = 0.0f;

                    auto vk_name = [](int vk) -> const char*
                    {
                        static char buf[16];
                        switch (vk)
                        {
                        case 0: return "None";
                        case VK_LBUTTON: return "MouseLeft";
                        case VK_RBUTTON: return "MouseRight";
                        case VK_MBUTTON: return "MouseMiddle";
                        case VK_XBUTTON1: return "Mouse4";
                        case VK_XBUTTON2: return "Mouse5";
                        case VK_SHIFT: case VK_LSHIFT: case VK_RSHIFT: return "Shift";
                        case VK_CONTROL: case VK_LCONTROL: case VK_RCONTROL: return "Ctrl";
                        case VK_MENU: case VK_LMENU: case VK_RMENU: return "Alt";
                        case VK_TAB: return "Tab";
                        case VK_SPACE: return "Space";
                        case VK_CAPITAL: return "Caps";
                        case VK_INSERT: return "Insert";
                        case VK_DELETE: return "Delete";
                        case VK_HOME: return "Home";
                        case VK_END: return "End";
                        case VK_PRIOR: return "PageUp";
                        case VK_NEXT: return "PageDown";
                        default: break;
                        }
                        if (vk >= 'A' && vk <= 'Z') { snprintf(buf, sizeof(buf), "%c", vk); return buf; }
                        if (vk >= '0' && vk <= '9') { snprintf(buf, sizeof(buf), "%c", vk); return buf; }
                        if (vk >= VK_F1 && vk <= VK_F12) { snprintf(buf, sizeof(buf), "F%d", vk - VK_F1 + 1); return buf; }
                        snprintf(buf, sizeof(buf), "VK %d", vk);
                        return buf;
                    };

                    auto key_to_vk = [](ImGuiKey k) -> int
                    {
                        if (k >= ImGuiKey_A && k <= ImGuiKey_Z) return 'A' + (int)(k - ImGuiKey_A);
                        if (k >= ImGuiKey_0 && k <= ImGuiKey_9) return '0' + (int)(k - ImGuiKey_0);
                        if (k >= ImGuiKey_F1 && k <= ImGuiKey_F12) return VK_F1 + (int)(k - ImGuiKey_F1);
                        switch (k)
                        {
                        case ImGuiKey_Tab: return VK_TAB;
                        case ImGuiKey_Space: return VK_SPACE;
                        case ImGuiKey_Insert: return VK_INSERT;
                        case ImGuiKey_Delete: return VK_DELETE;
                        case ImGuiKey_Home: return VK_HOME;
                        case ImGuiKey_End: return VK_END;
                        case ImGuiKey_PageUp: return VK_PRIOR;
                        case ImGuiKey_PageDown: return VK_NEXT;
                        case ImGuiKey_LeftShift: case ImGuiKey_RightShift: return VK_SHIFT;
                        case ImGuiKey_LeftCtrl: case ImGuiKey_RightCtrl: return VK_CONTROL;
                        case ImGuiKey_LeftAlt: case ImGuiKey_RightAlt: return VK_MENU;
                        case ImGuiKey_CapsLock: return VK_CAPITAL;
                        case ImGuiKey_MouseLeft: return VK_LBUTTON;
                        case ImGuiKey_MouseRight: return VK_RBUTTON;
                        case ImGuiKey_MouseMiddle: return VK_MBUTTON;
                        case ImGuiKey_MouseX1: return VK_XBUTTON1;
                        case ImGuiKey_MouseX2: return VK_XBUTTON2;
                        default: return 0;
                        }
                    };

                    dl->AddText(g_uiFont, 14.0f, ImVec2(lx, cy), kText, "Aim");

                    const ImVec2 ka(rx - 156.0f, cy - 1.0f), kb(rx - 44.0f, cy + 19.0f);
                    ImGui::SetCursorScreenPos(ka);
                    ImGui::PushID(830);
                    if (ImGui::InvisibleButton("##aimkey", ImVec2(kb.x - ka.x, 20.0f)))
                        aimCap = !aimCap;
                    if (ImGui::IsItemClicked(ImGuiMouseButton_Right))
                    {
                        kcOpen = !kcOpen;
                        kcFrame = ImGui::GetFrameCount();
                        kcF0 = ka;
                        kcF1 = kb;
                    }
                    ImGui::PopID();
                    if (aimCap)
                    {
                        for (int k = ImGuiKey_NamedKey_BEGIN; k < ImGuiKey_NamedKey_END; ++k)
                        {
                            if (!ImGui::IsKeyPressed((ImGuiKey)k, false))
                                continue;
                            if (k == ImGuiKey_Escape)
                            {
                                aimCap = false;
                                break;
                            }
                            const int vk = key_to_vk((ImGuiKey)k);
                            if (vk)
                            {
                                g_aimKeyVk = vk;
                                aimCap = false;
                            }
                            break;
                        }
                    }
                    DrawKeycap(dl, ka, kb, aimCap ? "press a key" : vk_name(g_aimKeyVk), g_uiFont, 12.0f, aimCap);

                    ImGui::SetCursorScreenPos(ImVec2(rx - 34.0f, cy - 1.0f));
                    ImGui::PushID(831);
                    if (ImGui::InvisibleButton("##aimsw", ImVec2(34.0f, 18.0f)))
                        g_aimEnabled = !g_aimEnabled;
                    ImGui::PopID();
                    aimAnim += ((g_aimEnabled ? 1.0f : 0.0f) - aimAnim) * 0.3f;
                    DrawSwitch(dl, ImVec2(rx - 34.0f, cy + 1.0f), aimAnim, false, 34.0f, 18.0f);
                    cy += 40.0f;

                    static const char* aimNames[4] = { "Head", "Torso", "Left arm", "Right arm" };
                    dl->AddText(g_uiFont, 14.0f, ImVec2(lx, cy), kText, "Aim target");
                    {
                        const ImVec2 f0(rx - 150.0f, cy - 1.0f), f1(rx, cy + 19.0f);
                        ImGui::SetCursorScreenPos(f0);
                        ImGui::PushID(832);
                        if (ImGui::InvisibleButton("##atf", ImVec2(150.0f, 20.0f)))
                        {
                            atOpen = !atOpen;
                            atFrame = ImGui::GetFrameCount();
                            atF0 = f0;
                            atF1 = f1;
                        }
                        ImGui::PopID();
                        dl->AddRectFilled(f0, f1, kField, 4.0f);
                        dl->AddRect(ImVec2(f0.x + 0.5f, f0.y + 0.5f), ImVec2(f1.x - 0.5f, f1.y - 0.5f),
                                    atOpen ? kPink : kLine, 4.0f);
                        dl->AddText(g_uiFont, 13.0f, ImVec2(f0.x + 8.0f, f0.y + 3.0f), kText,
                                    aimNames[std::clamp(g_aimTarget, 0, 3)]);
                        if (g_iconFont)
                            dl->AddText(g_iconFont, 10.0f, ImVec2(f1.x - 17.0f, f0.y + 5.0f), kDim, ICON_FA_CHEVRON_DOWN);
                    }
                    cy += 40.0f;

                    static const char* methodNames[2] = { "Mouse", "Memory" };
                    dl->AddText(g_uiFont, 14.0f, ImVec2(lx, cy), kText, "Aim method");
                    {
                        const ImVec2 f0(rx - 150.0f, cy - 1.0f), f1(rx, cy + 19.0f);
                        ImGui::SetCursorScreenPos(f0);
                        ImGui::PushID(836);
                        if (ImGui::InvisibleButton("##mmf", ImVec2(150.0f, 20.0f)))
                        {
                            mmOpen = !mmOpen;
                            mmFrame = ImGui::GetFrameCount();
                            mmF0 = f0;
                            mmF1 = f1;
                        }
                        ImGui::PopID();
                        dl->AddRectFilled(f0, f1, kField, 4.0f);
                        dl->AddRect(ImVec2(f0.x + 0.5f, f0.y + 0.5f), ImVec2(f1.x - 0.5f, f1.y - 0.5f),
                                    mmOpen ? kPink : kLine, 4.0f);
                        dl->AddText(g_uiFont, 13.0f, ImVec2(f0.x + 8.0f, f0.y + 3.0f), kText,
                                    methodNames[std::clamp(g_aimMethod, 0, 1)]);
                        if (g_iconFont)
                            dl->AddText(g_iconFont, 10.0f, ImVec2(f1.x - 17.0f, f0.y + 5.0f), kDim, ICON_FA_CHEVRON_DOWN);
                    }
                    cy += 40.0f;

                    auto aslide = [&](int id, const char* label, float& v, float mn, float mx)
                    {
                        char buf[16];
                        snprintf(buf, sizeof(buf), "%.0f", v);
                        dl->AddText(g_uiFont, 14.0f, ImVec2(lx, cy), kText, label);
                        dl->AddText(g_uiFont, 13.0f, ImVec2(lx + 84.0f, cy + 1.0f), kDim, buf);
                        const float tx0 = lx + 130.0f, tx1 = rx;
                        ImGui::SetCursorScreenPos(ImVec2(tx0, cy - 4.0f));
                        ImGui::PushID(7300 + id);
                        ImGui::InvisibleButton("##asld", ImVec2(tx1 - tx0, 24.0f));
                        const bool act = ImGui::IsItemActive();
                        ImGui::PopID();
                        if (act)
                        {
                            float t = (io.MousePos.x - tx0) / (tx1 - tx0);
                            t = std::clamp(t, 0.0f, 1.0f);
                            v = mn + t * (mx - mn);
                        }
                        v = std::clamp(v, mn, mx);
                        const float t = (mx > mn) ? std::clamp((v - mn) / (mx - mn), 0.0f, 1.0f) : 0.0f;
                        const ImVec2 s0(tx0, cy + 2.0f), s1(tx1, cy + 16.0f);
                        dl->AddRectFilled(s0, s1, kField, 4.0f);
                        dl->AddRect(ImVec2(s0.x + 0.5f, s0.y + 0.5f), ImVec2(s1.x - 0.5f, s1.y - 0.5f),
                                    IM_COL32(255, 255, 255, 55), 4.0f);
                        if (t > 0.0f)
                            dl->AddRectFilled(ImVec2(s0.x + 2.0f, s0.y + 2.0f),
                                              ImVec2(s0.x + 2.0f + (s1.x - s0.x - 4.0f) * t, s1.y - 2.0f), kPink, 3.0f);
                        cy += 40.0f;
                    };

                    aslide(833, "Smoothness", g_aimSmooth, 0.0f, 50.0f);

                    dl->AddText(g_uiFont, 14.0f, ImVec2(lx, cy), kText, "Show FOV");
                    ImGui::SetCursorScreenPos(ImVec2(rx - 34.0f, cy - 1.0f));
                    ImGui::PushID(834);
                    if (ImGui::InvisibleButton("##fovsw", ImVec2(34.0f, 18.0f)))
                        g_aimShowFov = !g_aimShowFov;
                    ImGui::PopID();
                    DrawSwitch(dl, ImVec2(rx - 34.0f, cy + 1.0f), g_aimShowFov ? 1.0f : 0.0f, false, 34.0f, 18.0f);
                    cy += 40.0f;

                    if (g_aimShowFov)
                        aslide(835, "FOV", g_aimFov, 20.0f, 400.0f);
                }

                if (s_sel == 1)
                {
                    card(cL, y0, colW, H, "Visuals");
                    card(cR, y0, colW, H, "Visual misc");

                    const float lx = cL + 12.0f;
                    const float rx = cL + colW - 12.0f;
                    const float yy0 = y0 + 46.0f;

                    auto vswatch = [&](int id, float sx, float sy, ImU32* p)
                    {
                        const ImVec2 sp(sx, sy);
                        ImGui::SetCursorScreenPos(sp);
                        ImGui::PushID(7000 + id);
                        const bool clicked = ImGui::InvisibleButton("##csw", ImVec2(18.0f, 18.0f));
                        const bool hot = ImGui::IsItemHovered();
                        ImGui::PopID();
                        if (clicked)
                        {
                            if (cOpen && cPtr == p)
                                cOpen = false;
                            else
                                loadPick(p, sp);
                        }
                        const ImVec2 se(sp.x + 18.0f, sp.y + 18.0f);
                        dl->AddRectFilled(sp, se, *p, 3.0f);
                        dl->AddRect(ImVec2(sp.x + 2.5f, sp.y + 2.5f), ImVec2(se.x - 2.5f, se.y - 2.5f),
                                    IM_COL32(0, 0, 0, 45), 3.0f);
                        dl->AddRect(ImVec2(sp.x + 0.5f, sp.y + 0.5f), ImVec2(se.x - 0.5f, se.y - 0.5f),
                                    hot ? IM_COL32(255, 255, 255, 140) : kLine, 3.0f);
                    };

                    auto vswitch = [&](int id, float sx, float sy, bool& v)
                    {
                        ImGui::SetCursorScreenPos(ImVec2(sx, sy));
                        ImGui::PushID(7100 + id);
                        const bool clicked = ImGui::InvisibleButton("##sw", ImVec2(34.0f, 18.0f));
                        ImGui::PopID();
                        if (clicked)
                            v = !v;
                        static float anims[256] = {};
                        float& a = anims[id & 255];
                        float dtb = ImGui::GetIO().DeltaTime;
                        if (dtb <= 0.0f || dtb > 0.05f) dtb = 0.016f;
                        a += ((v ? 1.0f : 0.0f) - a) * std::min(1.0f, dtb * 16.0f);
                        DrawSwitch(dl, ImVec2(sx, sy), a, false, 34.0f, 18.0f);
                    };

                    float cy = yy0;
                    dl->AddText(g_uiFont, 14.0f, ImVec2(lx, cy), kText, "Box");
                    vswatch(201, rx - 60.0f, cy + 1.0f, &g_boxColor);
                    vswitch(202, rx - 34.0f, cy + 1.0f, g_boxEsp);
                    cy += 34.0f;

                    if (g_boxEsp)
                    {
                        dl->AddText(g_uiFont, 14.0f, ImVec2(lx, cy), kText, "Style");

                        const ImVec2 f0(rx - 90.0f, cy - 1.0f), f1(rx, cy + 19.0f);
                        ImGui::SetCursorScreenPos(f0);
                        ImGui::PushID(810);
                        const bool fclicked = ImGui::InvisibleButton("##bmf", ImVec2(90.0f, 20.0f));
                        const bool fhot = ImGui::IsItemHovered();
                        ImGui::PopID();
                        if (fclicked)
                        {
                            bmOpen = !bmOpen;
                            bmFrame = ImGui::GetFrameCount();
                            bmF0 = f0;
                            bmF1 = f1;
                        }

                        dl->AddRectFilled(f0, f1, fhot ? IM_COL32(255, 255, 255, 18) : kField, 4.0f);
                        dl->AddRect(ImVec2(f0.x + 0.5f, f0.y + 0.5f), ImVec2(f1.x - 0.5f, f1.y - 0.5f),
                            bmOpen ? kPink : kLine, 4.0f);
                        dl->AddText(g_uiFont, 13.0f, ImVec2(f0.x + 8.0f, f0.y + 3.0f),
                            fhot ? IM_COL32(255, 255, 255, 255) : kText, g_boxMode == 0 ? "Full" : "Corner");
                        if (g_iconFont)
                            dl->AddText(g_iconFont, 10.0f, ImVec2(f1.x - 17.0f, f0.y + 5.0f), kDim, ICON_FA_CHEVRON_DOWN);
                        cy += 34.0f;

                        dl->AddText(g_uiFont, 14.0f, ImVec2(lx, cy), kText, "Fill");
                        vswatch(204, rx - 84.0f, cy + 1.0f, &g_boxFillTop);
                        vswatch(205, rx - 60.0f, cy + 1.0f, &g_boxFillBottom);
                        vswitch(203, rx - 34.0f, cy + 1.0f, g_boxFill);
                        cy += 34.0f;
                    }

                    dl->AddText(g_uiFont, 14.0f, ImVec2(lx, cy), kText, "Skeleton");
                    vswatch(208, rx - 60.0f, cy + 1.0f, &g_skelColor);
                    vswitch(209, rx - 34.0f, cy + 1.0f, g_skelEsp);
                    cy += 34.0f;

                    dl->AddText(g_uiFont, 14.0f, ImVec2(lx, cy), kText, "Name");
                    vswatch(207, rx - 60.0f, cy + 1.0f, &g_nameColor);
                    vswitch(206, rx - 34.0f, cy + 1.0f, g_nameEsp);
                    cy += 34.0f;

                    dl->AddText(g_uiFont, 14.0f, ImVec2(lx, cy), kText, "Distance");
                    vswatch(221, rx - 60.0f, cy + 1.0f, &g_distColor);
                    vswitch(222, rx - 34.0f, cy + 1.0f, g_distEsp);
                    cy += 34.0f;

                    dl->AddText(g_uiFont, 14.0f, ImVec2(lx, cy), kText, "Team check");
                    vswitch(224, rx - 34.0f, cy + 1.0f, g_teamCheck);

                    const float lx2 = cR + 12.0f;
                    const float rx2 = cR + colW - 12.0f;
                    float cy2 = yy0;

                    dl->AddText(g_uiFont, 14.0f, ImVec2(lx2, cy2), kText, "Off-screen arrows");
                    vswatch(210, rx2 - 60.0f, cy2 + 1.0f, &g_arrowColor);
                    vswitch(211, rx2 - 34.0f, cy2 + 1.0f, g_arrowEsp);
                    cy2 += 34.0f;

                    if (g_arrowEsp)
                    {
                        auto vslide = [&](int id, const char* label, float& v, float mn, float mx)
                        {
                            char buf[16];
                            snprintf(buf, sizeof(buf), "%.0f", v);
                            dl->AddText(g_uiFont, 14.0f, ImVec2(lx2, cy2), kText, label);
                            dl->AddText(g_uiFont, 13.0f, ImVec2(lx2 + 84.0f, cy2 + 1.0f), kDim, buf);
                            const float tx0 = lx2 + 130.0f, tx1 = rx2;
                            ImGui::SetCursorScreenPos(ImVec2(tx0, cy2 - 4.0f));
                            ImGui::PushID(7200 + id);
                            ImGui::InvisibleButton("##sld", ImVec2(tx1 - tx0, 24.0f));
                            const bool act = ImGui::IsItemActive();
                            ImGui::PopID();
                            if (act)
                            {
                                float t = (io.MousePos.x - tx0) / (tx1 - tx0);
                                t = std::clamp(t, 0.0f, 1.0f);
                                v = mn + t * (mx - mn);
                            }
                            v = std::clamp(v, mn, mx);
                            const float t = (mx > mn) ? std::clamp((v - mn) / (mx - mn), 0.0f, 1.0f) : 0.0f;
                            const ImVec2 s0(tx0, cy2 + 2.0f), s1(tx1, cy2 + 16.0f);
                            dl->AddRectFilled(s0, s1, kField, 4.0f);
                            dl->AddRect(ImVec2(s0.x + 0.5f, s0.y + 0.5f), ImVec2(s1.x - 0.5f, s1.y - 0.5f),
                                        IM_COL32(255, 255, 255, 55), 4.0f);
                            if (t > 0.0f)
                                dl->AddRectFilled(ImVec2(s0.x + 2.0f, s0.y + 2.0f),
                                                  ImVec2(s0.x + 2.0f + (s1.x - s0.x - 4.0f) * t, s1.y - 2.0f), kPink, 3.0f);
                            cy2 += 34.0f;
                        };

                        vslide(212, "Size", g_arrowSize, 6.0f, 28.0f);
                        vslide(213, "Margin", g_arrowMargin, 8.0f, 160.0f);

                        dl->AddText(g_uiFont, 14.0f, ImVec2(lx2, cy2), kText, "Distance");
                        vswitch(214, rx2 - 34.0f, cy2 + 1.0f, g_arrowDist);
                        cy2 += 34.0f;
                    }

                    dl->AddText(g_uiFont, 14.0f, ImVec2(lx2, cy2), kText, "Hide spots");
                    vswatch(215, rx2 - 60.0f, cy2 + 1.0f, &g_hideUsedColor);
                    vswitch(217, rx2 - 34.0f, cy2 + 1.0f, g_hideEsp);

                    cy2 += 34.0f;
                    dl->AddText(g_uiFont, 14.0f, ImVec2(lx2, cy2), kText, "Weapon");
                    vswatch(218, rx2 - 60.0f, cy2 + 1.0f, &g_weaponColor);
                    vswitch(219, rx2 - 34.0f, cy2 + 1.0f, g_weaponEsp);

                }

                if (s_sel == 2)
                {
                    card(cL, y0, colW, H, "Misc");

                    dl->AddText(g_uiFont, 13.0f, ImVec2(cL + 12.0f, y0 + 46.0f), kDim, "Nothing here yet");
                }

                if (s_sel == 3)
                {
                card(cL, y0, colW, setH, "Settings");
                card(cR, y0, colW, H, "Configs");
                card(cL, y0 + setH + gap, colW, themeH, "Theme");

                {
                    static const char* sLabels[5] = { "Vsync", "FPS overlay", "Notifications", "Auto-save", "Stream-proof" };

                    float dtg = ImGui::GetIO().DeltaTime;
                    if (dtg <= 0.0f || dtg > 0.05f) dtg = 0.016f;
                    float kg = dtg * 16.0f;
                    if (kg > 1.0f) kg = 1.0f;

                    const float rx = cL + colW - 12.0f;
                    for (int i = 0; i < 5; ++i)
                    {
                        const float yy = y0 + 46.0f + 34.0f * (float)i;

                        if (i == 1)
                        {
                            const float tx0 = cL + 150.0f, tx1 = rx;
                            ImGui::SetCursorScreenPos(ImVec2(tx0, yy - 6.0f));
                            ImGui::PushID(900 + i);
                            ImGui::InvisibleButton("##fps", ImVec2(tx1 - tx0, 26.0f));
                            if (ImGui::IsItemActive())
                            {
                                g_fps = ((ImGui::GetIO().MousePos.x - tx0) / (tx1 - tx0)) * 240.0f;
                                if (g_fps < 30.0f) g_fps = 30.0f;
                                if (g_fps > 240.0f) g_fps = 240.0f;
                            }
                            ImGui::PopID();
                            g_fpsA += (g_fps - g_fpsA) * (dtg * 18.0f);
                            const float t = g_fpsA / 240.0f;
                            dl->AddText(g_uiFont, 14.0f, ImVec2(cL + 12.0f, yy), kText, sLabels[i]);

                            static bool g_fpsEdit = false;
                            static char g_fpsBuf[8] = "";
                            const float vx = cL + 112.0f;
                            if (!g_fpsEdit)
                            {
                                char fb[8];
                                snprintf(fb, sizeof(fb), "%d", (int)(g_fps + 0.5f));
                                dl->AddText(g_uiFont, 13.0f, ImVec2(vx + 4.0f, yy), kDim, fb);
                                ImGui::SetCursorScreenPos(ImVec2(vx, yy - 3.0f));
                                ImGui::PushID(960);
                                if (ImGui::InvisibleButton("##fv", ImVec2(46.0f, 20.0f)))
                                {
                                    snprintf(g_fpsBuf, sizeof(g_fpsBuf), "%d", (int)(g_fps + 0.5f));
                                    g_fpsEdit = true;
                                }
                                ImGui::PopID();
                            }
                            else
                            {
                                ImGui::PushID(961);
                                dl->AddRectFilled(ImVec2(vx - 4.0f, yy - 3.0f), ImVec2(vx + 52.0f, yy + 17.0f), kField, 4.0f);
                                dl->AddRect(ImVec2(vx - 3.5f, yy - 2.5f), ImVec2(vx + 51.5f, yy + 16.5f), kPink, 4.0f);
                                ImGui::SetCursorScreenPos(ImVec2(vx + 2.0f, yy + 1.0f));
                                ImGui::SetNextItemWidth(46.0f);
                                ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0, 0, 0, 0));
                                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(238 / 255.0f, 238 / 255.0f, 243 / 255.0f, 1.0f));
                                ImGui::PushStyleColor(ImGuiCol_TextSelectedBg, ImVec4(255 / 255.0f, 139 / 255.0f, 179 / 255.0f, 0.35f));
                                ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(0.0f, 0.0f));
                                ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.0f);
                                if (!ImGui::IsAnyItemActive())
                                    ImGui::SetKeyboardFocusHere();
                                const bool done = ImGui::InputText("##fpsIn", g_fpsBuf, sizeof(g_fpsBuf), ImGuiInputTextFlags_CharsDecimal | ImGuiInputTextFlags_EnterReturnsTrue);
                                const bool left = ImGui::IsItemDeactivated();
                                ImGui::PopStyleVar(2);
                                ImGui::PopStyleColor(3);
                                if (done || left)
                                {
                                    float v = (float)atof(g_fpsBuf);
                                    if (v < 30.0f) v = 30.0f;
                                    if (v > 240.0f) v = 240.0f;
                                    g_fps = v;
                                    g_fpsA = v;
                                    g_fpsEdit = false;
                                }
                                ImGui::PopID();
                            }

                            const ImVec2 s0(tx0, yy + 2.0f), s1(tx1, yy + 16.0f);
                            dl->AddRectFilled(s0, s1, kField, 4.0f);
                            dl->AddRect(ImVec2(s0.x + 0.5f, s0.y + 0.5f), ImVec2(s1.x - 0.5f, s1.y - 0.5f), IM_COL32(255, 255, 255, 55), 4.0f);
                            if (t > 0.0f)
                                dl->AddRectFilled(ImVec2(s0.x + 2.0f, s0.y + 2.0f), ImVec2(s0.x + 2.0f + (s1.x - s0.x - 4.0f) * t, s1.y - 2.0f), kPink, 3.0f);

                            continue;
                        }

                        bool* vals[4] = { &g_vs, &g_notif, &g_auto, &g_sp };
                        const int si = (i == 0) ? 0 : (i - 1);
                        ImGui::SetCursorScreenPos(ImVec2(rx - 34.0f, yy - 1.0f));
                        ImGui::PushID(900 + i);
                        if (ImGui::InvisibleButton("##sw", ImVec2(34.0f, 18.0f)))
                            *vals[si] = !*vals[si];
                        const bool hot = ImGui::IsItemHovered();
                        ImGui::PopID();
                        gA[si] += ((*vals[si] ? 1.0f : 0.0f) - gA[si]) * kg;
                        dl->AddText(g_uiFont, 14.0f, ImVec2(cL + 12.0f, yy), hot ? IM_COL32(255, 255, 255, 255) : kText, sLabels[i]);
                        DrawSwitch(dl, ImVec2(rx - 34.0f, yy + 1.0f), gA[si], hot, 34.0f, 18.0f);
                    }
                }

                {
                    static const char* thNames[7] = { "Accent", "Card", "Panel", "Text", "Outline", "Hover", "Track" };
                    const float rx2 = cL + colW - 12.0f;
                    const float gy = y0 + setH + gap + 32.0f;
                    for (int i = 0; i < 7; ++i)
                    {
                        const float ty = gy + 30.0f * (float)i;
                        const ImVec2 sw(rx2 - 30.0f, ty - 1.0f), se(sw.x + 20.0f, sw.y + 20.0f);
                        ImGui::SetCursorScreenPos(sw);
                        ImGui::PushID(600 + i);
                        if (ImGui::InvisibleButton("##thsw", ImVec2(20.0f, 20.0f)))
                        {
                            if (cOpen && cPtr == thCols[i])
                                cOpen = false;
                            else
                                loadPick(thCols[i], sw);
                        }
                        const bool hot = ImGui::IsItemHovered();
                        if (ImGui::IsItemClicked(ImGuiMouseButton_Right))
                        {
                            ctxOpen = true;
                            ctxPtr = thCols[i];
                            ctxDefault = thDefaults[i];
                            ctxPos = io.MousePos;
                            ctxFrame = ImGui::GetFrameCount();
                        }
                        ImGui::PopID();
                        dl->AddRectFilled(sw, se, *thCols[i], 4.0f);
                        dl->AddRect(ImVec2(sw.x + 0.5f, sw.y + 0.5f), ImVec2(se.x - 0.5f, se.y - 0.5f), kLine, 4.0f);
                        dl->AddText(g_uiFont, 14.0f, ImVec2(cL + 12.0f, ty), hot ? IM_COL32(255, 255, 255, 255) : kText, thNames[i]);
                    }
                }

                {
                    auto loadCfg = [](const std::string& n)
                    {
                        LoadConfig((cfgDir + "\\" + n + ".ini").c_str());
                        g_fpsA = g_fps;
                    };

                    if (cfgRefresh)
                    {
                        cfgRefresh = false;
                        cfgList.clear();
                        std::error_code ec;
                        std::filesystem::create_directories(cfgDir, ec);
                        for (auto& e : std::filesystem::directory_iterator(cfgDir, ec))
                        {
                            if (!e.is_regular_file(ec)) continue;
                            auto p = e.path();
                            if (p.extension() != ".ini") continue;
                            cfgList.push_back(p.stem().string());
                        }
                        std::sort(cfgList.begin(), cfgList.end());
                        if (!cfgSel.empty())
                        {
                            bool there = false;
                            for (auto& n : cfgList) if (n == cfgSel) { there = true; break; }
                            if (!there) cfgSel.clear();
                        }
                    }

                    auto lower = [](std::string s) { for (auto& c : s) c = (char)std::tolower((unsigned char)c); return s; };
                    const std::string sl = lower(std::string(cfgSearch));
                    std::vector<std::string> view;
                    for (auto& n : cfgList)
                        if (sl.empty() || lower(n).find(sl) != std::string::npos)
                            view.push_back(n);

                    const float cx0 = cR + 12.0f, cw = colW - 24.0f;
                    const float fh = 20.0f, bh = 22.0f, bgap = 6.0f;
                    const float top = y0 + 46.0f;
                    const float listTop = top + fh + 8.0f;
                    const float btnStack = 4.0f * bh + 3.0f * bgap;
                    const float nameTop = (y0 + H - 12.0f) - btnStack - 8.0f - fh;
                    const float listH = nameTop - 8.0f - listTop;
                    const float btnTop = nameTop + fh + 8.0f;

                    auto field = [&](float x, float y, float w, float h)
                    {
                        dl->AddRectFilled(ImVec2(x, y), ImVec2(x + w, y + h), kField, 4.0f);
                        dl->AddRect(ImVec2(x + 0.5f, y + 0.5f), ImVec2(x + w - 0.5f, y + h - 0.5f), kLine, 4.0f);
                    };

                    field(cx0, top, cw, fh);
                    ImGui::SetCursorScreenPos(ImVec2(cx0 + 6.0f, top + 2.0f));
                    ImGui::PushID(1200);
                    ImGui::SetNextItemWidth(cw - 12.0f);
                    ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0, 0, 0, 0));
                    ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, ImVec4(0, 0, 0, 0));
                    ImGui::PushStyleColor(ImGuiCol_FrameBgActive, ImVec4(0, 0, 0, 0));
                    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(238 / 255.0f, 238 / 255.0f, 243 / 255.0f, 1.0f));
                    ImGui::PushStyleColor(ImGuiCol_TextSelectedBg, ImVec4(255 / 255.0f, 139 / 255.0f, 179 / 255.0f, 0.35f));
                    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(0.0f, 0.0f));
                    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.0f);
                    ImGui::InputTextWithHint("##cfgSearch", "Search..", cfgSearch, sizeof(cfgSearch));
                    ImGui::PopStyleVar(2);
                    ImGui::PopStyleColor(5);
                    ImGui::PopID();

                    ImGui::SetCursorScreenPos(ImVec2(cx0, listTop));
                    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0, 0, 0, 0));
                    ImGui::PushStyleColor(ImGuiCol_ScrollbarBg, ImVec4(0, 0, 0, 0));
                    ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize, 6.0f);
                    ImGui::BeginChild("##cfgList", ImVec2(cw, listH), false, ImGuiWindowFlags_NoBackground);
                    const float scY = ImGui::GetScrollY();
                    for (size_t i = 0; i < view.size(); ++i)
                    {
                        const std::string& nm = view[i];
                        const bool on = (nm == cfgSel);
                        const float ry = listTop + 4.0f + 22.0f * (float)i - scY;
                        ImGui::PushID((int)i + 1300);
                        ImGui::SetCursorScreenPos(ImVec2(cx0 + 4.0f, ry));
                        ImGui::InvisibleButton("##cfg", ImVec2(cw - 8.0f, 22.0f));
                        const bool chot = ImGui::IsItemHovered();
                        if (ImGui::IsItemClicked()) cfgSel = nm;
                        ImGui::PopID();
                        if (chot && !on)
                            dl->AddRectFilled(ImVec2(cx0 + 4.0f, ry), ImVec2(cx0 + cw - 4.0f, ry + 22.0f), kHover, 3.0f);
                        dl->AddText(g_uiFont, 13.0f, ImVec2(cx0 + 12.0f, ry + 4.0f), (on || chot) ? kPink : kText, nm.c_str());
                    }
                    ImGui::EndChild();
                    ImGui::PopStyleVar();
                    ImGui::PopStyleColor(2);
                    dl->AddRect(ImVec2(cx0 + 0.5f, listTop + 0.5f), ImVec2(cx0 + cw - 0.5f, listTop + listH - 0.5f), kLine, 4.0f);

                    field(cx0, nameTop, cw, fh);
                    ImGui::SetCursorScreenPos(ImVec2(cx0 + 6.0f, nameTop + 2.0f));
                    ImGui::PushID(1201);
                    ImGui::SetNextItemWidth(cw - 12.0f);
                    ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0, 0, 0, 0));
                    ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, ImVec4(0, 0, 0, 0));
                    ImGui::PushStyleColor(ImGuiCol_FrameBgActive, ImVec4(0, 0, 0, 0));
                    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(238 / 255.0f, 238 / 255.0f, 243 / 255.0f, 1.0f));
                    ImGui::PushStyleColor(ImGuiCol_TextSelectedBg, ImVec4(255 / 255.0f, 139 / 255.0f, 179 / 255.0f, 0.35f));
                    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(0.0f, 0.0f));
                    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.0f);
                    ImGui::InputTextWithHint("##cfgName", "Config name", cfgName, sizeof(cfgName));
                    ImGui::PopStyleVar(2);
                    ImGui::PopStyleColor(5);
                    ImGui::PopID();

                    static const char* cfgBtns[4] = { "Create", "Delete", "Load", "Save" };
                    for (int b = 0; b < 4; ++b)
                    {
                        const float by = btnTop + (bh + bgap) * (float)b;
                        ImGui::SetCursorScreenPos(ImVec2(cx0, by));
                        ImGui::PushID(1250 + b);
                        const bool bclicked = ImGui::InvisibleButton("##cfgbtn", ImVec2(cw, bh));
                        const bool bhot = ImGui::IsItemHovered();
                        ImGui::PopID();
                        dl->AddRectFilled(ImVec2(cx0, by), ImVec2(cx0 + cw, by + bh), bhot ? IM_COL32(255, 255, 255, 30) : kField, 4.0f);
                        dl->AddRect(ImVec2(cx0 + 0.5f, by + 0.5f), ImVec2(cx0 + cw - 0.5f, by + bh - 0.5f), kLine, 4.0f);
                        const ImVec2 ts = g_uiFont->CalcTextSizeA(13.0f, FLT_MAX, 0.0f, cfgBtns[b]);
                        dl->AddText(g_uiFont, 13.0f, ImVec2(cx0 + (cw - ts.x) * 0.5f, by + (bh - ts.y) * 0.5f), bhot ? kPink : kText, cfgBtns[b]);
                        if (!bclicked) continue;

                        const std::string clean = cfgClean(cfgName);
                        const int cn = (int)clean.size();
                        if (b == 0)
                        {
                            if (cn > 0) { saveCfg(clean); cfgSel = clean; cfgName[0] = '\0'; cfgRefresh = true; }
                        }
                        else if (b == 1)
                        {
                            if (!cfgSel.empty())
                            {
                                std::error_code ec;
                                std::filesystem::remove(cfgDir + "\\" + cfgSel + ".ini", ec);
                                cfgSel.clear();
                                cfgRefresh = true;
                            }
                        }
                        else if (b == 2)
                        {
                            if (!cfgSel.empty()) loadCfg(cfgSel);
                        }
                        else
                        {
                            if (!cfgSel.empty()) saveCfg(cfgSel);
                            else if (cn > 0) { saveCfg(clean); cfgSel = clean; cfgName[0] = '\0'; cfgRefresh = true; }
                        }
                    }
                }

                g_vsync = g_vs;
                g_streamProof = g_sp;
                g_fpsCap = (int)(g_fps + 0.5f);
            }

            if (cOpen && cPtr)
                {
                    const ImVec2 p0(cAnchor.x - 150.0f, cAnchor.y + 26.0f), p1(p0.x + 170.0f, p0.y + 142.0f);
                    const ImVec2 a(p0.x + 8.0f, p0.y + 8.0f), b(p1.x - 8.0f, p0.y + 94.0f);
                    const ImVec2 h0(a.x, p0.y + 102.0f), h1(b.x, p0.y + 114.0f);
                    const ImVec2 t0(a.x, p0.y + 122.0f), t1(b.x, p0.y + 134.0f);

                    if (p0.y > wp.y)
                    {
                        ImGui::SetCursorScreenPos(ImVec2(wp.x, wp.y));
                        if (ImGui::InvisibleButton("##bdT", ImVec2(ws.x, p0.y - wp.y)))
                            cOpen = false;
                    }
                    if (p1.y < wp.y + ws.y)
                    {
                        ImGui::SetCursorScreenPos(ImVec2(wp.x, p1.y));
                        if (ImGui::InvisibleButton("##bdB", ImVec2(ws.x, wp.y + ws.y - p1.y)))
                            cOpen = false;
                    }
                    if (p0.x > wp.x)
                    {
                        ImGui::SetCursorScreenPos(ImVec2(wp.x, p0.y));
                        if (ImGui::InvisibleButton("##bdL", ImVec2(p0.x - wp.x, p1.y - p0.y)))
                            cOpen = false;
                    }
                    if (p1.x < wp.x + ws.x)
                    {
                        ImGui::SetCursorScreenPos(ImVec2(p1.x, p0.y));
                        if (ImGui::InvisibleButton("##bdR", ImVec2(wp.x + ws.x - p1.x, p1.y - p0.y)))
                            cOpen = false;
                    }

                    dl->AddRectFilled(p0, p1, kPanelBg, 6.0f);
                    dl->AddRect(p0, p1, kLine, 6.0f);
                    dl->AddRectFilledMultiColor(a, b, IM_COL32_WHITE, HueOf(ch), IM_COL32_BLACK, IM_COL32_BLACK);
                    DrawHue(dl, h0, h1);
                    DrawChecker(dl, t0, t1);
                    float rr = 0.0f, gg = 0.0f, bb = 0.0f;
                    ImGui::ColorConvertHSVtoRGB(ch, cs, cv, rr, gg, bb);
                    const ImU32 cc = IM_COL32((int)(rr * 255.0f), (int)(gg * 255.0f), (int)(bb * 255.0f), 255);
                    if (cPtr)
                        *cPtr = (cc & 0x00FFFFFFu) | ((ImU32)(calpha * 255.0f + 0.5f) << IM_COL32_A_SHIFT);
                    dl->AddRectFilledMultiColor(t0, t1, cc, IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 0), cc);
                    RoundCorners(dl, h0, h1, 3.0f, IM_COL32(20, 20, 22, 255));
                    RoundCorners(dl, t0, t1, 3.0f, IM_COL32(20, 20, 22, 255));
                    const ImVec2 sv(a.x + (b.x - a.x) * cs, a.y + (b.y - a.y) * (1.0f - cv));
                    dl->AddCircleFilled(sv, 6.0f, cc);
                    dl->AddCircle(sv, 6.0f, IM_COL32(255, 255, 255, 255), 0, 2.0f);
                    const ImVec2 hc(h0.x + (h1.x - h0.x) * ch, (h0.y + h1.y) * 0.5f);
                    dl->AddCircleFilled(hc, 6.0f, HueOf(ch));
                    dl->AddCircle(hc, 6.0f, IM_COL32(255, 255, 255, 255), 0, 2.0f);
                    const ImVec2 ac(t0.x + (t1.x - t0.x) * calpha, (t0.y + t1.y) * 0.5f);
                    dl->AddCircleFilled(ac, 6.0f, Fade(cc, calpha));
                    dl->AddCircle(ac, 6.0f, IM_COL32(255, 255, 255, 255), 0, 2.0f);
                    if (cOpen && ImGui::GetFrameCount() != cOpenFrame && ImGui::IsMouseClicked(0)
                        && !ImGui::IsMouseHoveringRect(p0, p1))
                        cOpen = false;
                }

            if (mmOpen)
            {
                if (s_sel != 0)
                {
                    mmOpen = false;
                }
                else
                {
                    const float ih = 20.0f;
                    const float ph = ih * 2.0f + 8.0f;
                    ImVec2 p0(mmF0.x, mmF1.y + 2.0f);
                    if (p0.y + ph > wp.y + ws.y - 6.0f)
                        p0.y = mmF0.y - ph - 2.0f;
                    const ImVec2 p1(mmF0.x + (mmF1.x - mmF0.x), p0.y + ph);

                    dl->AddRectFilled(p0, p1, IM_COL32(51, 51, 51, 255), 4.0f);
                    dl->AddRect(ImVec2(p0.x + 0.5f, p0.y + 0.5f), ImVec2(p1.x - 0.5f, p1.y - 0.5f), kLine, 4.0f);

                    static const char* mmNames[2] = { "Mouse", "Memory" };
                    for (int i = 0; i < 2; ++i)
                    {
                        const ImVec2 i0(p0.x + 4.0f, p0.y + 4.0f + ih * (float)i), i1(p1.x - 4.0f, i0.y + ih - 2.0f);
                        ImGui::SetCursorScreenPos(i0);
                        ImGui::PushID(4980 + i);
                        const bool picked = ImGui::InvisibleButton("##mmi", ImVec2(i1.x - i0.x, i1.y - i0.y));
                        const bool hot = ImGui::IsItemHovered();
                        ImGui::PopID();
                        if (hot)
                            dl->AddRectFilled(i0, i1, kHover, 3.0f);
                        dl->AddText(g_uiFont, 13.0f, ImVec2(i0.x + 6.0f, i0.y + 3.0f),
                            (i == g_aimMethod) ? kPink : (hot ? IM_COL32(255, 255, 255, 255) : kText), mmNames[i]);
                        if (picked)
                        {
                            g_aimMethod = i;
                            mmOpen = false;
                        }
                    }

                    if (mmOpen && mmFrame != ImGui::GetFrameCount() && ImGui::IsMouseClicked(0))
                    {
                        const ImVec2 m = io.MousePos;
                        if (m.x < p0.x || m.x > p1.x || m.y < p0.y || m.y > p1.y)
                            mmOpen = false;
                    }
                }
            }

            if (kcOpen)
            {
                if (s_sel != 0)
                {
                    kcOpen = false;
                }
                else
                {
                    const float ih = 20.0f;
                    const float ph = ih * 3.0f + 8.0f;
                    ImVec2 p0(kcF0.x, kcF1.y + 2.0f);
                    if (p0.y + ph > wp.y + ws.y - 6.0f)
                        p0.y = kcF0.y - ph - 2.0f;
                    const ImVec2 p1(kcF0.x + (kcF1.x - kcF0.x), p0.y + ph);

                    dl->AddRectFilled(p0, p1, IM_COL32(51, 51, 51, 255), 4.0f);
                    dl->AddRect(ImVec2(p0.x + 0.5f, p0.y + 0.5f), ImVec2(p1.x - 0.5f, p1.y - 0.5f), kLine, 4.0f);

                    static const char* kcNames[3] = { "Hold", "Toggle", "Always" };
                    for (int i = 0; i < 3; ++i)
                    {
                        const ImVec2 i0(p0.x + 4.0f, p0.y + 4.0f + ih * (float)i), i1(p1.x - 4.0f, i0.y + ih - 2.0f);
                        ImGui::SetCursorScreenPos(i0);
                        ImGui::PushID(4960 + i);
                        const bool picked = ImGui::InvisibleButton("##kci", ImVec2(i1.x - i0.x, i1.y - i0.y));
                        const bool hot = ImGui::IsItemHovered();
                        ImGui::PopID();
                        if (hot)
                            dl->AddRectFilled(i0, i1, kHover, 3.0f);
                        dl->AddText(g_uiFont, 13.0f, ImVec2(i0.x + 6.0f, i0.y + 3.0f),
                            (i == g_aimMode) ? kPink : (hot ? IM_COL32(255, 255, 255, 255) : kText), kcNames[i]);
                        if (picked)
                        {
                            g_aimMode = i;
                            kcOpen = false;
                        }
                    }

                    if (kcOpen && kcFrame != ImGui::GetFrameCount() && ImGui::IsMouseClicked(0))
                    {
                        const ImVec2 m = io.MousePos;
                        if (m.x < p0.x || m.x > p1.x || m.y < p0.y || m.y > p1.y)
                            kcOpen = false;
                    }
                }
            }

            if (atOpen)
            {
                if (s_sel != 0)
                {
                    atOpen = false;
                }
                else
                {
                    const float ih = 20.0f;
                    const float ph = ih * 4.0f + 8.0f;
                    ImVec2 p0(atF0.x, atF1.y + 2.0f);
                    if (p0.y + ph > wp.y + ws.y - 6.0f)
                        p0.y = atF0.y - ph - 2.0f;
                    const ImVec2 p1(atF0.x + (atF1.x - atF0.x), p0.y + ph);

                    dl->AddRectFilled(p0, p1, IM_COL32(51, 51, 51, 255), 4.0f);
                    dl->AddRect(ImVec2(p0.x + 0.5f, p0.y + 0.5f), ImVec2(p1.x - 0.5f, p1.y - 0.5f), kLine, 4.0f);

                    static const char* aimNames[4] = { "Head", "Torso", "Left arm", "Right arm" };
                    for (int i = 0; i < 4; ++i)
                    {
                        const ImVec2 i0(p0.x + 4.0f, p0.y + 4.0f + ih * (float)i), i1(p1.x - 4.0f, i0.y + ih - 2.0f);
                        ImGui::SetCursorScreenPos(i0);
                        ImGui::PushID(4940 + i);
                        const bool picked = ImGui::InvisibleButton("##ati", ImVec2(i1.x - i0.x, i1.y - i0.y));
                        const bool hot = ImGui::IsItemHovered();
                        ImGui::PopID();
                        if (hot)
                            dl->AddRectFilled(i0, i1, kHover, 3.0f);
                        dl->AddText(g_uiFont, 13.0f, ImVec2(i0.x + 6.0f, i0.y + 3.0f),
                            (i == g_aimTarget) ? kPink : (hot ? IM_COL32(255, 255, 255, 255) : kText), aimNames[i]);
                        if (picked)
                        {
                            g_aimTarget = i;
                            atOpen = false;
                        }
                    }

                    if (atOpen && atFrame != ImGui::GetFrameCount() && ImGui::IsMouseClicked(0))
                    {
                        const ImVec2 m = io.MousePos;
                        if (m.x < p0.x || m.x > p1.x || m.y < p0.y || m.y > p1.y)
                            atOpen = false;
                    }
                }
            }

            if (bmOpen)
            {
                if (s_sel != 1)
                {
                    bmOpen = false;
                }
                else
                {
                    const float ih = 20.0f;
                    const float ph = ih * 2.0f + 8.0f;
                    ImVec2 p0(bmF0.x, bmF1.y + 2.0f);
                    if (p0.y + ph > wp.y + ws.y - 6.0f)
                        p0.y = bmF0.y - ph - 2.0f;
                    const ImVec2 p1(bmF0.x + (bmF1.x - bmF0.x), p0.y + ph);

                    dl->AddRectFilled(p0, p1, IM_COL32(51, 51, 51, 255), 4.0f);
                    dl->AddRect(ImVec2(p0.x + 0.5f, p0.y + 0.5f), ImVec2(p1.x - 0.5f, p1.y - 0.5f), kLine, 4.0f);

                    static const char* bmNames[2] = { "Full", "Corner" };
                    for (int i = 0; i < 2; ++i)
                    {
                        const ImVec2 i0(p0.x + 4.0f, p0.y + 4.0f + ih * (float)i), i1(p1.x - 4.0f, i0.y + ih - 2.0f);
                        ImGui::SetCursorScreenPos(i0);
                        ImGui::PushID(4900 + i);
                        const bool picked = ImGui::InvisibleButton("##bmi", ImVec2(i1.x - i0.x, i1.y - i0.y));
                        const bool hot = ImGui::IsItemHovered();
                        ImGui::PopID();
                        if (hot)
                            dl->AddRectFilled(i0, i1, kHover, 3.0f);
                        dl->AddText(g_uiFont, 13.0f, ImVec2(i0.x + 6.0f, i0.y + 3.0f),
                            (i == g_boxMode) ? kPink : (hot ? IM_COL32(255, 255, 255, 255) : kText), bmNames[i]);
                        if (picked)
                        {
                            g_boxMode = i;
                            bmOpen = false;
                        }
                    }

                    if (bmOpen && bmFrame != ImGui::GetFrameCount() && ImGui::IsMouseClicked(0))
                    {
                        const ImVec2 m = io.MousePos;
                        if (m.x < p0.x || m.x > p1.x || m.y < p0.y || m.y > p1.y)
                            bmOpen = false;
                    }
                }
            }

            if (g_uiFont)
            {
                struct NavRow { const char* label; const char* icon; bool header; };
                static const NavRow rows[] = {
                    { "Aim",    nullptr,              true  },
                    { "Aim",    ICON_FA_CROSSHAIRS,   false },
                    { "Visual", nullptr,              true  },
                    { "Visual", ICON_FA_EYE,          false },
                    { "Misc",   nullptr,              true  },
                    { "Misc",   ICON_FA_COGS,         false },
                    { "Settings", ICON_FA_GEAR,       false }
                };

                float tops[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
                int nItems = 0;
                float y = wp.y + 84.0f;
                for (const NavRow& r : rows)
                {
                    if (r.header) { y += 26.0f; continue; }
                    tops[nItems++] = y;
                    y += 34.0f;
                }

                const float hl = (s_sel >= 0 && s_sel < nItems) ? tops[s_sel] : 0.0f;
                dl->AddRectFilled(ImVec2(wp.x + 8.0f, hl), ImVec2(wp.x + 182.0f, hl + 30.0f), IM_COL32(64, 64, 70, 255), 3.0f);

                y = wp.y + 84.0f;
                int idx = 0;
                for (const NavRow& r : rows)
                {
                    if (r.header)
                    {
                        if (g_hdrFont)
                            dl->AddText(g_hdrFont, 11.0f, ImVec2(wp.x + 14.0f, y + 5.0f), IM_COL32(118, 118, 128, 255), r.label);
                        y += 26.0f;
                        continue;
                    }

                    const ImVec2 r0(wp.x + 8.0f, y), r1(wp.x + 182.0f, y + 30.0f);
                    ImGui::SetCursorScreenPos(r0);
                    ImGui::PushID(200 + idx);
                    const bool clicked = ImGui::InvisibleButton("##nav", ImVec2(174.0f, 30.0f));
                    const bool hot = ImGui::IsItemHovered();
                    ImGui::PopID();
                    if (clicked)
                        s_sel = idx;
                    const bool on = (s_sel == idx);
                    if (on)
                        dl->AddRectFilled(r0, r1, IM_COL32(64, 64, 70, 255), 3.0f);
                    else if (hot)
                        dl->AddRectFilled(r0, r1, kHover, 3.0f);
                    if (g_iconFont)
                        dl->AddText(g_iconFont, 15.0f, ImVec2(r0.x + 9.0f, y + 8.0f), kPink, r.icon);
                    dl->AddText(g_uiFont, 15.0f, ImVec2(r0.x + 32.0f, y + 7.0f),
                        on ? IM_COL32(255, 255, 255, 255) : IM_COL32(226, 226, 233, 255), r.label);
                    y += 34.0f;
                    ++idx;
                }
            }

            if (ctxOpen && ctxPtr)
            {
                static const char* ctxItems[3] = { "Reset", "Copy hex", "Paste hex" };
                const float cw2 = 148.0f, ih = 22.0f;
                ImVec2 m0(ctxPos.x, ctxPos.y);
                const float mh = 8.0f + ih * 3.0f;
                if (m0.x + cw2 > wp.x + ws.x - 6.0f) m0.x = wp.x + ws.x - 6.0f - cw2;
                if (m0.y + mh > wp.y + ws.y - 6.0f) m0.y = wp.y + ws.y - 6.0f - mh;
                const ImVec2 m1(m0.x + cw2, m0.y + mh);
                dl->AddRectFilled(m0, m1, kPanelBg, 5.0f);
                dl->AddRect(ImVec2(m0.x + 0.5f, m0.y + 0.5f), ImVec2(m1.x - 0.5f, m1.y - 0.5f), kLine, 5.0f);
                bool anyHot = false;
                for (int k = 0; k < 3; ++k)
                {
                    const ImVec2 r0(m0.x + 4.0f, m0.y + 4.0f + ih * (float)k), r1(m1.x - 4.0f, r0.y + ih - 2.0f);
                    ImGui::SetCursorScreenPos(r0);
                    ImGui::PushID(1500 + k);
                    const bool clicked = ImGui::InvisibleButton("##ctx", ImVec2(r1.x - r0.x, r1.y - r0.y));
                    const bool hot = ImGui::IsItemHovered();
                    ImGui::PopID();
                    if (hot)
                    {
                        dl->AddRectFilled(r0, r1, kHover, 3.0f);
                        anyHot = true;
                    }
                    dl->AddText(g_uiFont, 13.0f, ImVec2(r0.x + 8.0f, r0.y + 3.0f), hot ? kPink : kText, ctxItems[k]);
                    if (!clicked) continue;

                    const ImU32 cur = *ctxPtr;
                    if (k == 0)
                    {
                        *ctxPtr = ctxDefault;
                    }
                    else if (k == 1)
                    {
                        char hex[16];
                        snprintf(hex, sizeof(hex), "#%02X%02X%02X",
                            (int)((cur >> IM_COL32_R_SHIFT) & 0xFF), (int)((cur >> IM_COL32_G_SHIFT) & 0xFF), (int)((cur >> IM_COL32_B_SHIFT) & 0xFF));
                        ImGui::SetClipboardText(hex);
                    }
                    else
                    {
                        const char* s = ImGui::GetClipboardText();
                        while (s && *s && !std::isxdigit((unsigned char)*s)) ++s;
                        unsigned v = 0;
                        int n = 0;
                        while (s && *s && std::isxdigit((unsigned char)*s) && n < 6)
                        {
                            const char c = *s++;
                            v = v * 16 + (unsigned)((c >= '0' && c <= '9') ? c - '0' : (c | 0x20) - 'a' + 10);
                            ++n;
                        }
                        if (n == 6)
                            *ctxPtr = (IM_COL32((v >> 16) & 0xFF, (v >> 8) & 0xFF, v & 0xFF, 255) & 0x00FFFFFFu) | (cur & 0xFF000000u);
                    }
                    ctxOpen = false;
                }
                if (ctxFrame != ImGui::GetFrameCount())
                {
                    if (ImGui::IsMouseClicked(0) && !anyHot)
                        ctxOpen = false;
                    if (ImGui::IsMouseClicked(ImGuiMouseButton_Right) && !anyHot)
                        ctxOpen = false;
                }
            }
                }

            if (cfgToastT > 0.0f)
            {
                cfgToastT -= io.DeltaTime;
                const float tw = 236.0f;
                const ImVec2 tp(wp.x + ws.x - tw - 16.0f, wp.y + ws.y - 80.0f);
                ImGui::SetNextWindowPos(tp);
                ImGui::SetNextWindowSize(ImVec2(tw, 64.0f));
                ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
                ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
                ImGui::Begin("##toast", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings
                    | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoFocusOnAppearing
                    | ImGuiWindowFlags_NoNavFocus);
                ImGui::InvisibleButton("##toastDismiss", ImVec2(tw, 64.0f));
                if (ImGui::IsItemClicked())
                    cfgToastT = 0.0f;

                ImGui::SetCursorScreenPos(ImVec2(tp.x + tw - 34.0f, tp.y + 12.0f));
                ImGui::PushID(2800);
                if (ImGui::InvisibleButton("##toastX", ImVec2(24.0f, 24.0f)))
                    cfgToastT = 0.0f;
                ImGui::PopID();

                ImGui::End();
                ImGui::PopStyleVar(2);
                DrawToast(dl, g_uiFont, tp, tw, "Config saved", cfgToastBody, ICON_FA_SAVE);
            }
        }
        ImGui::End();
        ImGui::PopStyleColor();
        ImGui::PopStyleVar(3);
    }
}
