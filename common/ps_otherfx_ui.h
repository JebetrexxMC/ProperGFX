// TyFMCGFX 1.6.22 - menu rows for the fixed-order effect chain (common/ps_otherfx.h). Included inside ps_ui.cpp (both builds)
// after FeatureBegin / RowSlider / Check / Note. 1.6.22: no own "Other Render" page any more - every effect is drawn in the tab it
// belongs to (Lighting, Water & Rain, Fog, Post Process). The render order stays fixed in code whatever tab shows the row.
#pragma once
#include "ps_otherfx.h"
#include <initializer_list>

void DrawOREffect(int e)
{
    psor::Settings& o = psor::Cfg();
    if (e < 0 || e >= psor::E_COUNT) return;
    const psor::EffectInfo& E = psor::kEffects[e];
    bool on = o.on[e];
    const bool open = FeatureBegin(E.title, &on);
    if (on != o.on[e]) { o.on[e] = on; ++o.gen; }
    if (!open) return;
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

// a titled group of effects (title may be null = no section label)
void DrawORGroup(const char* title, std::initializer_list<int> effects)
{
    psor::Cfg().master = true;
    if (title) Sep(title);
    for (int e : effects) DrawOREffect(e);
}

// one status line for the Status page
void DrawORStatus()
{
    if (Searching()) return;
    const psor::Stats& st = psor::GetStats();
    ImGui::TextDisabled("Rain / fog / AO / post chain: %s", st.status[0] ? st.status : "waiting for gameplay");
    if (st.ok) ImGui::TextDisabled("  %.2f ms CPU side, %d passes, %d shader variants", st.ms, st.passes, st.variants);
}
