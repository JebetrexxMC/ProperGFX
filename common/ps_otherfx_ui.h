// TyFMCGFX 1.6.20 - "Other Render" menu page. Included inside ps_ui.cpp (both builds) after FeatureBegin / RowSlider / Check / Note.
// Every effect is a row with its on/off box; tap it to open its settings below (scroll down for more).
#pragma once
#include "ps_otherfx.h"

void DrawOtherRender()
{
    psor::Settings& o = psor::Cfg();
    bool m = o.master;
    if (Check("Other Render (13 effects, fixed order)", &m)) { o.master = m; ++o.gen; }
    Note("The effects always run in this order, top to bottom, so water and the rain reflection never fight over the same pixels. "
         "They run before the Post Process chain. Tap an effect to open its settings.");
    {
        const psor::Stats& st = psor::GetStats();
        if (!Searching()) ImGui::TextDisabled("Status: %s%s", st.status[0] ? st.status : "waiting for gameplay", st.ok ? "" : "");
        if (!Searching() && st.ok) ImGui::TextDisabled("Cost: %.2f ms CPU side, %d passes, %d shader variants", st.ms, st.passes, st.variants);
    }
    if (!o.master) ImGui::BeginDisabled();
    for (int e = 0; e < psor::E_COUNT; ++e)
    {
        const psor::EffectInfo& E = psor::kEffects[e];
        bool on = o.on[e];
        const bool open = FeatureBegin(E.title, &on);
        if (on != o.on[e]) { o.on[e] = on; ++o.gen; }
        if (!open) continue;
        Note(E.note);
        for (int i = E.first; i < E.first + E.count; ++i)
        {
            const psor::Param& P = psor::kParams[i];
            float* v = &o.v[P.slot];
            if (P.type == psor::PT_BOOL)
            {
                bool b = *v > 0.5f;
                if (Check(P.label, &b)) { *v = b ? 1.f : 0.f; ++o.gen; }
            }
            else if (P.type == psor::PT_INT)
            {
                float x = *v;
                if (RowSlider(P.label, &x, P.mn, P.mx, "%.0f")) { *v = floorf(x + 0.5f); ++o.gen; }
            }
            else
            {
                const float range = P.mx - P.mn;
                const char* fmt = range <= 0.5f ? "%.3f" : (range >= 50.f ? "%.0f" : "%.2f");
                if (RowSlider(P.label, v, P.mn, P.mx, fmt)) ++o.gen;
            }
        }
        if (!Searching() && fsui::Button("Reset this effect")) { for (int i = E.first; i < E.first + E.count; ++i) o.v[psor::kParams[i].slot] = psor::kParams[i].def; o.on[e] = E.defOn; ++o.gen; }
        FeatureEnd();
    }
    if (!o.master) ImGui::EndDisabled();
}
