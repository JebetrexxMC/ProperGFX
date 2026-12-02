// TyFMCGFX 1.6.6 - live log in the mod menu (Status > Live log) and an optional on-screen wind / clouds status.
// Lets the player check on the phone, while playing, whether wind and clouds are active - the same lines that go to
// files/TyFMCGFX/tyfmcgfx_log.txt, plus live counters. Header-only (build.sh compiles src*/ only).
#pragma once
#include "imgui.h"
#include "ps_log.h"
#include "ps_wind.h"
#include "ps_clouds.h"
#include <stdio.h>
#include <string.h>
#include <float.h>

namespace pslive {

inline const ImVec4 kOk   = ImVec4(0.45f, 0.95f, 0.50f, 1.f);
inline const ImVec4 kWarn = ImVec4(1.00f, 0.80f, 0.30f, 1.f);
inline const ImVec4 kBad  = ImVec4(1.00f, 0.42f, 0.40f, 1.f);

// one-line state + colour, shared by the menu panel and the on-screen status
inline void WindLine(bool enabled, char* out, int n, ImVec4* col)
{
    const pswind::Stats& w = pswind::S();
    if (!enabled)            { snprintf(out, n, "Wind: off (Enabled = 0)"); *col = kWarn; return; }
    if (!w.hooked)           { snprintf(out, n, "Wind: NOT ACTIVE - %s", w.note[0] ? w.note : (w.symbols ? "hooks failed or WorldShaderPatches = 0" : "game symbols missing")); *col = kBad; return; }
    const int models = w.models[1] + w.models[2] + w.models[3];
    snprintf(out, n, "Wind: ON  strength %.2f  rain %.2f  sway %.2f m  |  trees %d  plants %d  flags/cables %d  |  shaders %d (rigid trunk %d)%s",
             w.wind, w.rain, w.amp, w.models[1], w.models[2], w.models[3], w.patched, w.trunkVariants, w.failed ? "  FAILED SOME" : "");
    *col = (models > 0 && w.patched > 0) ? kOk : kWarn;   // hooked but nothing drawn with wind yet (still loading / no vegetation near)
}
inline void CloudLine(bool enabled, char* out, int n, ImVec4* col)
{
    const psclouds::Stats& c = psclouds::S();
    if (!enabled)            { snprintf(out, n, "Clouds: off (Enabled = 0)"); *col = kWarn; return; }
    if (!c.hooked)           { snprintf(out, n, "Clouds: NOT ACTIVE - %s", c.note[0] ? c.note : (c.symbols ? "render queue not ready" : "game symbols missing")); *col = kBad; return; }
    if (c.failed)            { snprintf(out, n, "Clouds: FAILED - %s", c.note[0] ? c.note : "shader / target could not be created on this GPU"); *col = kBad; return; }
    snprintf(out, n, "Clouds: %s  drawn %u / posted %u  skipped %u", c.ready ? "ON" : "waiting for the first sky", c.drawn, c.posted, c.skipped);
    *col = c.drawn > 0 ? kOk : kWarn;
}

// Status page section
inline void DrawPanel(bool windOn, bool cloudsOn, bool* overlay, float fontPx)
{
    char buf[640]; ImVec4 col;
    WindLine(windOn, buf, sizeof(buf), &col);  ImGui::PushStyleColor(ImGuiCol_Text, col); ImGui::TextWrapped("%s", buf); ImGui::PopStyleColor();
    CloudLine(cloudsOn, buf, sizeof(buf), &col); ImGui::PushStyleColor(ImGuiCol_Text, col); ImGui::TextWrapped("%s", buf); ImGui::PopStyleColor();
    if (overlay && ImGui::Checkbox("Show wind / clouds status on screen", overlay)) {}
    ImGui::Spacing();

    static int filter = 1;   // 0 all, 1 wind + clouds, 2 status lines only
    static const char* kF[] = { "All lines", "Wind and clouds", "Status lines only" };
    ImGui::SetNextItemWidth(fontPx * 12.f);
    ImGui::Combo("##logfilter", &filter, kF, 3);
    ImGui::SameLine(); ImGui::TextDisabled("same lines as tyfmcgfx_log.txt");

    PSLogMem& m = PS_LogMem();
    std::lock_guard<std::mutex> l(m.mx);
    ImGui::BeginChild("##livelog", ImVec2(0, fontPx * 14.f), true, ImGuiWindowFlags_HorizontalScrollbar);
    if (filter == 2)
    {
        static const char* kName[PS_LOGSLOT_COUNT] = { "WIND", "CLOUDS", "SHADOWS", "SUN", "DEPTH OF FIELD" };
        for (int i = 0; i < PS_LOGSLOT_COUNT; ++i)
        {
            ImGui::TextDisabled("%s", kName[i]);
            ImGui::TextWrapped("%s", m.slot[i][0] ? m.slot[i] : "(no status line yet - written about 10 s after gameplay starts, then every 5 s)");
        }
    }
    else
    {
        const int first = (m.head - m.count + PS_LOGMEM_LINES) % PS_LOGMEM_LINES;
        int shown = 0;
        for (int k = 0; k < m.count; ++k)
        {
            const char* ln = m.ring[(first + k) % PS_LOGMEM_LINES];
            if (filter == 1) { const char* body = strchr(ln, ']'); body = body ? body + 2 : ln; if (strncmp(body, "wind", 4) && strncmp(body, "clouds", 6)) continue; }
            const char* body = strchr(ln, ']'); body = body ? body + 2 : ln;
            const bool bad = strstr(body, "MISSING") || strstr(body, "FAILED") || strstr(body, "failed") || strstr(body, "disabled") || strstr(body, "OFF");
            if (bad) ImGui::PushStyleColor(ImGuiCol_Text, kWarn);
            ImGui::TextWrapped("%s", ln);
            if (bad) ImGui::PopStyleColor();
            ++shown;
        }
        if (!shown) ImGui::TextDisabled(filter == 1 ? "(no wind / clouds lines yet)" : "(empty)");
        static unsigned lastGen = 0;
        if (m.gen != lastGen) { lastGen = m.gen; ImGui::SetScrollHereY(1.f); }
    }
    ImGui::EndChild();
}

// small on-screen status (top-left), drawn over the game while playing
inline void DrawOverlay(bool windOn, bool cloudsOn, int W, int H, float fontPx)
{
    (void)H;
    char a[640], b[640]; ImVec4 ca, cb;
    WindLine(windOn, a, sizeof(a), &ca); CloudLine(cloudsOn, b, sizeof(b), &cb);
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    ImFont* f = ImGui::GetFont();
    const float fs = fontPx * 0.70f, pad = fs * 0.4f, wrap = W * 0.62f;
    const ImVec2 sa = f->CalcTextSizeA(fs, FLT_MAX, wrap, a), sb = f->CalcTextSizeA(fs, FLT_MAX, wrap, b);
    const float bw = (sa.x > sb.x ? sa.x : sb.x) + pad * 2.f, bh = sa.y + sb.y + pad * 3.f;
    const ImVec2 p0(fs * 0.6f, fs * 0.6f);
    dl->AddRectFilled(p0, ImVec2(p0.x + bw, p0.y + bh), IM_COL32(0, 0, 0, 160), fs * 0.3f);
    dl->AddText(f, fs, ImVec2(p0.x + pad, p0.y + pad), ImGui::ColorConvertFloat4ToU32(ca), a, nullptr, wrap);
    dl->AddText(f, fs, ImVec2(p0.x + pad, p0.y + pad * 2.f + sa.y), ImGui::ColorConvertFloat4ToU32(cb), b, nullptr, wrap);
}

} // namespace pslive
