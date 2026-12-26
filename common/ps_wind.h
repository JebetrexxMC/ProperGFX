// TyFMCGFX 1.6.5 [Wind] - vegetation, flags and cables sway in the wind (GTA SA 2.00 armv7 and 2.10 arm64).
//
// How it works (own implementation; the technique was studied in the unlicensed "Wind Shader 3.0" arm64 binary with Ghidra 12.2,
// see docs/RESEARCH_WindShader.md - no code was copied):
//   1. The model of every atomic the game draws is classified ONCE (by its name in CBaseModelInfo and the IDE special type TREE / PALM):
//        TREE  trees and palms: leaves move, the trunk is rigid (only a tiny bend that follows the crown)
//        PLANT grass, bushes, ferns, flowers, reeds, ivy: anchored at the ground, the whole plant sways
//        FLEX  flags, banners, washing lines, cables and ropes: flutter
//        cacti, joshua trees, agaves, rocks, logs, dead trees, LODs, peds / cars: never move
//   2. The game's render callbacks (CCustomBuilding[DN]Pipeline::CustomPipeRenderCB, the default / MatFX all-in-one callbacks) are
//      wrapped: while a wind model is drawn, EmuShader::EvaluateRenderFlags adds one of two spare shader-flag bits
//      (0x10000000 / 0x20000000) to curShaderStateFlags. The game then asks RQShader::BuildSource for that flag combination once and
//      caches the program, so only wind models get the wind vertex code - every other draw keeps the game's own shader.
//   3. RQShader::BuildSource: the vertex shader of a wind variant gets a displacement right after
//      "vec4 WorldPos = ObjMatrix * vec4(Position,1.0);". TREE variants whose pixel shader has no alpha test ("discard") are the
//      opaque bark materials -> rigid trunk variant. Every wind pair is test-compiled before the game builds it; a failure removes the
//      wind code again (the game aborts on shader errors).
//   4. RQ_Command_rqSelectShader (render thread): two vec4 uniforms with time, amplitude, gusts and the direction of CWeather::Wind /
//      CWeather::WindDir (rain makes it stronger, [Wind] RainBoost).
#pragma once
#include <GLES2/gl2.h>
#include <stdint.h>
#include <string.h>
#include <math.h>
#include <stdio.h>
#include <string>
#include <unordered_map>
#include <mutex>
#include <atomic>
#include "ps_log.h"

namespace pswind {

enum Kind : int8_t { K_UNKNOWN = -1, K_NONE = 0, K_TREE = 1, K_PLANT = 2, K_FLEX = 3 };
static const unsigned kBitA = 0x20000000u, kBitB = 0x10000000u, kBits = 0x30000000u;   // TREE = A, PLANT = B, FLEX = A|B

struct Cfg { bool on = true; float intensity = 1.f, speed = 1.f, rainBoost = 1.f; bool trees = true, plants = true, flex = true; bool debug = false; };
struct Stats
{
    bool symbols = false, hooked = false;
    int  models[4] = {0, 0, 0, 0};         // classified: none / tree / plant / flex
    int  draws[4]  = {0, 0, 0, 0};         // atomics drawn with wind (this second)
    int  patched = 0, trunkVariants = 0, failed = 0, stripped = 0, programs = 0;
    int  idsNamed = 0, byName = 0, byKey = 0;  // 1.6.8: models named by the IDE hook / classified by name / by key hash
    float wind = 0.f, rain = 0.f, amp = 0.f, dirX = 1.f, dirY = 0.f;
    char note[160] = "";
};

struct State
{
    Cfg cfg;
    Stats st;
    unsigned* flags = nullptr;            // curShaderStateFlags
    float* wind = nullptr; float* windDir = nullptr; float* rain = nullptr;   // CWeather::Wind, ::WindDir (CVector), ::Rain
    float storm = 0.f, stormBoost = 0.f;  // 1.6.31 StormLight factor (smoothed) and [StormLight] WindBoost
    float ampS = -1.f;                    // 1.6.31 smoothed amplitude (no snap when the weather changes)
    int (*getModelIndex)(void*) = nullptr; // CVisibilityPlugins::GetModelInfoIndex(RpAtomic*)
    void** modelInfo = nullptr;           // CModelInfo::ms_modelInfoPtrs[20000]
    int8_t kind[20000];
    int8_t base[20000];                   // 1.6.8: kind from the model NAME (IDE load hook), -1 = name not seen
    std::unordered_map<uint32_t, int8_t> keyKind;   // 1.6.8: CKeyGen key (CRC32 of the upper-case name) -> kind, fallback
    uint32_t (*keyGen)(const char*) = nullptr;      // CKeyGen::GetUppercaseKey
    int named = 0, keyHits = 0;
    std::atomic<float> uA[4], uB[4];
    double t = 0.0; float gust = 0.f, gustTarget = 0.f, gustTimer = 0.f; unsigned rng = 0x9e3779b9u;
    std::unordered_map<GLuint, std::pair<GLint, GLint>> progs;
    unsigned frame = 1;
    bool bitsTaken = false, leftBits = false;
    std::unordered_map<GLuint, unsigned> progFrame;
    State() { memset(kind, -1, sizeof(kind)); memset(base, -1, sizeof(base)); for (int i = 0; i < 4; ++i) { uA[i] = 0.f; uB[i] = 0.f; } }
};
inline State& G() { static State s; return s; }
inline thread_local int t_mode = 0;       // wind kind of the atomic the game thread is drawing right now

// ---------------------------------------------------------------- model classification
inline bool Has(const char* s, const char* w) { return strstr(s, w) != nullptr; }
inline Kind KindFromName(const char* nm, unsigned specialType, bool lod)
{
    if (lod) return K_NONE;
    char s[32]; int i = 0;
    for (; i < 31 && nm[i]; ++i) { char c = nm[i]; s[i] = (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c; }
    s[i] = 0;
    if (!s[0]) return (specialType == 1 || specialType == 2) ? K_TREE : K_NONE;
    // rigid things first: cacti (sm_des_cact_bsh, sm_descactiigrpb, sjmcacti*, sm_des_pcklypr*), joshua trees, agaves, rocks, logs, dead wood
    static const char* kRigid[] = { "cact", "pckly", "prickly", "josh", "agave", "rock", "_log", "log0", "dead", "ded", "stump", "tumble", "lod", nullptr };
    for (int k = 0; kRigid[k]; ++k) if (Has(s, kRigid[k])) return K_NONE;
    // 1.6.11: power / phone / tram cables and ropes stay exactly as the game draws them. With the flex wind shader they showed as bright
    //   bent arcs across the night sky (user screenshot 2026-12-02 20:50). Only cloth (flags, banners, bunting, washing) flutters.
    static const char* kCable[] = { "wire", "rope", "cable", "telpole", "telwire", "telewire", nullptr };
    for (int k = 0; kCable[k]; ++k) if (Has(s, kCable[k])) return K_NONE;
    static const char* kFlex[] = { "flag", "banner", "washline", "washing", "cloth", "bunting", "beachbnt", "beachbunt", nullptr };
    for (int k = 0; kFlex[k]; ++k) if (Has(s, kFlex[k])) return K_FLEX;
    if (specialType == 1 || specialType == 2) return K_TREE;     // IDE special type TREE / PALM
    // 1.6.8: SA tree models whose names do not say "tree" (Elm*, Ash*, Hazel*, Locust*, beach-side BeaLanTr*)
    static const char* kTreePrefix[] = { "elm", "ash1", "ash_", "hazel", "locust", "bealantr", "ceasertree", "vgsn_nitree", "sm_bushytree", nullptr };
    for (int k = 0; kTreePrefix[k]; ++k) if (strncmp(s, kTreePrefix[k], strlen(kTreePrefix[k])) == 0) return K_TREE;
    static const char* kTree[] = { "tree", "palm", "palw", "pine", "_fir", "fir_", "firtree", "redwood", "spruce", "cedar", "copse", "birch", "willow", "sm_veg", "mntfir", nullptr };
    for (int k = 0; kTree[k]; ++k) if (Has(s, kTree[k])) return K_TREE;
    static const char* kPlant[] = { "grass", "bush", "fern", "flower", "plant", "weed", "reed", "shrub", "hedge", "ivy", "scrub", "scrb", "brush",
                                    "seaweed", "furs", "procf", "veg_", "vegv", "leaves", "foliage", "corn", "crop", "hay", "tallgrs", "weegrs", nullptr };
    for (int k = 0; kPlant[k]; ++k) if (Has(s, kPlant[k])) return K_PLANT;
    return K_NONE;
}

// 1.6.8: GTA SA mobile keeps NO model name in CBaseModelInfo, only m_nKey (CKeyGen::GetUppercaseKey = CRC32 of the upper-case
// name, right after the vtable). 1.6.5-1.6.7 read 22 "name" bytes there - garbage - so every model was "none" and nothing swayed
// (log: "models tree=0 plant=0 flex=0 none=1120"). Now:
//   1. CFileLoader::LoadObject / LoadTimeObject are hooked: every IDE line ("id, name, txd, ...") gives id + real name -> kind.
//   2. Fallback (and for ids the hook did not see): the key is matched against CRC32 keys of known vegetation / flag / cable names
//      (the list WindShader 3.0 ships, studied in Ghidra; each name still goes through KindFromName, so cacti / dead trees / rocks /
//      Joshua trees stay rigid).
static const char* const kKnownModels[] = {
    "Ash1_hi",
    "Ash_PO",
    "aw_streettree1",
    "aw_streettree2",
    "aw_streettree3",
    "beachbnt",
    "beachbunt2",
    "BeaLanTr01_LAw01",
    "BeaLanTr02_LAw2",
    "BeaLanTr03_LAw2",
    "bg_fir_dead",
    "ceasertree01_lvs",
    "Cedar1_hi",
    "Cedar1_PO",
    "Cedar2_hi",
    "Cedar2_PO",
    "Cedar3_hi",
    "Cedar3_PO",
    "CJ_urb_rub_2",
    "CJ_urb_rub_3",
    "CJ_urb_rub_4",
    "cs_mountplat",
    "cunte_roots01",
    "cw2_mntfir05",
    "cw2_mntfir11",
    "cw2_mntfir13",
    "cw2_mntfir16",
    "cw2_mntfir27",
    "DEAD_TREE_1",
    "DEAD_TREE_2",
    "DEAD_TREE_5",
    "DEAD_TREE_6",
    "DEAD_TREE_7",
    "DEAD_TREE_8",
    "DEAD_TREE_9",
    "DEAD_TREE_10",
    "DEAD_TREE_11",
    "DEAD_TREE_12",
    "DEAD_TREE_15",
    "DEAD_TREE_16",
    "DEAD_TREE_17",
    "DEAD_TREE_18",
    "DEAD_TREE_19",
    "DEAD_TREE_20",
    "des_bighus01",
    "des_bighus03",
    "des_treeline1",
    "des_treeline2",
    "Elmdead_hi",
    "Elmdead_PO",
    "Elmred_hi",
    "Elmred_hism",
    "Elmred_PO",
    "Elmredsm_PO",
    "Elmsparse_hi",
    "Elmsparse_hism",
    "Elmsparsesm_PO",
    "Elmtreegrn2_hi",
    "Elmtreegrn2_PO",
    "Elmtreegrn_hi",
    "Elmtreegrn_hism",
    "Elmtreegrn_PO",
    "Elmwee_hi",
    "Elmwee_hism",
    "Elmweesm_PO",
    "ferris01Tr_LAw2",
    "firtree2",
    "gaz_pier1",
    "gaz_pier2",
    "gen_tallgrsnew",
    "genVEG_bush01",
    "genVEG_bush07",
    "genVEG_bush08",
    "genVEG_bush09",
    "genVEG_bush10",
    "genVEG_bush11",
    "genVEG_bush12",
    "genVEG_bush13",
    "genVEG_bush14",
    "genVEG_bush15",
    "genVEG_bush16",
    "genVEG_bush17",
    "genVEG_bush18",
    "genVEG_bush19",
    "genVEG_bushy",
    "genVEG_tallgrass",
    "genVEG_tallgrass01",
    "genVEG_tallgrass02",
    "genVEG_tallgrass03",
    "genVEG_tallgrass04",
    "genVEG_tallgrass05",
    "genVEG_tallgrass06",
    "genVEG_tallgrass07",
    "genVEG_tallgrass08",
    "genVEG_tallgrass10",
    "genVEG_tallgrass11",
    "genVEG_tallgrass12",
    "hashburytree4sfs",
    "Hazeltall_hi",
    "Hazelweetree_hi",
    "Hazelweetree_PO",
    "hubst4alpha",
    "josh_ball",
    "kb_canopy_test",
    "kb_planter+bush",
    "kb_planter+bush2",
    "LAcityhallTrans_LAn",
    "lawplaza_alpha",
    "LngBeBlok2_LAe",
    "Locust_hi",
    "Locust_PO",
    "LongBeBlok1_LAe",
    "motelalpha",
    "new_bushsm",
    "new_bushtest",
    "parktable1",
    "Pier02Tr_LAw2",
    "pier03Tr_LAw2",
    "pier04Tr_LAw2",
    "Pinebg_hi",
    "Pinebg_hism",
    "Pinebg_PO",
    "pinetree01",
    "pinetree02",
    "pinetree03",
    "pinetree04",
    "pinetree05",
    "pinetree06",
    "pinetree07",
    "pinetree08",
    "pirtetrees02_lvS",
    "pirtshp02_lvs",
    "pot_02",
    "procweegrs",
    "prtbrdgrope2_lvS",
    "prtbrdgrope_lvS",
    "prtwires_lvs",
    "sand_combush1",
    "sand_combush02",
    "sand_combush03",
    "sand_josh1",
    "sand_josh2",
    "sand_plant01",
    "sand_plant02",
    "sand_plant03",
    "sand_plant04",
    "sand_plant05",
    "seaweed",
    "sjmcacti1",
    "sjmcacti2",
    "sjmcacti03",
    "sjmpalm",
    "sjmpalmbig",
    "sjmpalmbigpv",
    "sjmpalmtall",
    "sm_bevhiltree",
    "sm_bevhiltreepv",
    "sm_bush_large_1",
    "sm_bush_small_1",
    "sm_bushvbig",
    "sm_bushytree",
    "sm_cunt_rock1",
    "sm_des_agave1",
    "sm_des_agave2",
    "sm_des_bush1",
    "sm_des_cact_bsh",
    "sm_des_cactflr",
    "sm_des_cactiigrp",
    "sm_des_josh_lrg1",
    "sm_des_josh_lrg2",
    "sm_des_josh_sm2",
    "sm_des_josh_sml1",
    "sm_des_pcklypr1",
    "sm_des_pcklypr2",
    "sm_des_pcklypr3",
    "sm_descactiigrpb",
    "sm_drybrush_sm1",
    "sm_fir_",
    "sm_fir_copse1",
    "sm_fir_copse2",
    "sm_fir_dead",
    "sm_fir_group",
    "sm_fir_log02",
    "sm_fir_scabby",
    "sm_fir_scabg",
    "sm_fir_scabg_PO",
    "sm_fir_scabt",
    "sm_fir_scabtg",
    "sm_fir_tall",
    "sm_fir_tallgroup",
    "sm_firtallded",
    "sm_firtbshg",
    "sm_redwood_",
    "sm_redwoodgrp",
    "sm_scrb_column1",
    "sm_scrb_column2",
    "sm_scrb_column3",
    "sm_scrb_grp1",
    "sm_scrub_rock2",
    "sm_scrub_rock3",
    "sm_scrub_rock4",
    "sm_scrub_rock5",
    "sm_scrub_rock6",
    "sm_tumblewd48p",
    "sm_tumbleweed",
    "sm_veg_tree4",
    "sm_veg_tree4_big",
    "sm_veg_tree4_vbig",
    "sm_veg_tree5",
    "sm_veg_tree6",
    "sm_veg_tree7_big",
    "sm_veg_tree7vbig",
    "sm_vegvbbig",
    "sm_vegvbbigbrn",
    "sprucetree_hi",
    "sw_woodhaus02",
    "sw_woodhaus04",
    "swburbhaus01",
    "swburbhaus02",
    "tree_hipoly06",
    "tree_hipoly07",
    "tree_hipoly08",
    "tree_hipoly09",
    "tree_hipoly09b",
    "tree_hipoly10",
    "tree_hipoly11",
    "tree_hipoly14",
    "tree_hipoly19",
    "vbg_fir_copse",
    "veg_bevtree1",
    "veg_bevtree2",
    "veg_bevtree3",
    "veg_fern_balcny_kb1",
    "veg_fern_balcny_kb2",
    "veg_ivy_balcny_kb3",
    "veg_largefurs01",
    "veg_largefurs02",
    "veg_largefurs03",
    "veg_largefurs04",
    "veg_largefurs05",
    "veg_largefurs06",
    "veg_largefurs07",
    "veg_palm01",
    "veg_palm02",
    "veg_palm03",
    "veg_palm04",
    "veg_palmbig14",
    "veg_palmkb1",
    "veg_palmkb2",
    "veg_palmkb3",
    "veg_palmkb4",
    "veg_palmkb5",
    "veg_palmkb7",
    "veg_palmkb8",
    "veg_palmkb9",
    "veg_palmkb10",
    "veg_palmkb13",
    "veg_palmkb14",
    "veg_palmkbb11",
    "veg_palwee01",
    "veg_palwee02",
    "veg_palwee03",
    "veg_Pflowers01",
    "veg_Pflowers02",
    "veg_Pflowers2wee",
    "veg_Pflowers03",
    "veg_Pflowers04",
    "veg_Pflowerswee",
    "veg_procfpatch",
    "veg_procfpatch01",
    "veg_procfpatchwee",
    "veg_procgrasspatch",
    "veg_tree3",
    "veg_treea1",
    "veg_treea3",
    "veg_treeb1",
    "venice03Tr_laW2",
    "venice04Tr_LAw2",
    "venice_alpha",
    "vgs_palm01",
    "vgs_palm02",
    "vgs_palm03",
    "vgs_palm04",
    "vgs_palmvtall",
    "VgsN_nitree_b01",
    "VgsN_nitree_b02",
    "VgsN_nitree_g01",
    "VgsN_nitree_g02",
    "VgsN_nitree_r01",
    "VgsN_nitree_r02",
    "VgsN_nitree_y01",
    "VgsN_nitree_y02",
    // flags, banners, cables, washing lines (TyFMCGFX additions)
    "kmb_flag", "flag1_dfx", "flag2_dfx", "flagpole1", "nf_flags", "washline01", "washline02", "laxrf_washline", "tramwires",
    "sf_telpole", "telwire_01", "telewireslong", "telewires_01", "telewires_02", "lae_banner", "lan_banner", "bunting01",
    nullptr };
inline uint32_t Crc32Upper(const char* s)
{
    static uint32_t tab[256]; static bool init = false;
    if (!init) { for (uint32_t i = 0; i < 256; ++i) { uint32_t c = i; for (int k = 0; k < 8; ++k) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1; tab[i] = c; } init = true; }
    uint32_t k = 0xFFFFFFFFu;
    for (; *s; ++s) { unsigned char c = (unsigned char)*s; if (c >= 'a' && c <= 'z') c = (unsigned char)(c - 'a' + 'A'); k = tab[(k ^ c) & 0xFF] ^ (k >> 8); }
    return k;
}
inline uint32_t KeyOfName(const char* n) { State& g = G(); return g.keyGen ? g.keyGen(n) : Crc32Upper(n); }
inline void BuildKeyList()
{
    State& g = G(); g.keyKind.clear();
    for (int i = 0; kKnownModels[i]; ++i)
    {
        const Kind k = KindFromName(kKnownModels[i], 0, false);
        g.keyKind[KeyOfName(kKnownModels[i])] = (int8_t)k;
        g.keyKind[Crc32Upper(kKnownModels[i])] = (int8_t)k;
    }
}
// game thread, CFileLoader::LoadObject / LoadTimeObject: an IDE line "id, modelname, txdname, ..." (commas or spaces)
inline void OnIdeLine(const char* line)
{
    if (!line) return;
    State& g = G();
    char buf[96]; int n = 0;
    for (; n < 95 && line[n]; ++n) buf[n] = (line[n] == ',' || line[n] == '\t') ? ' ' : line[n];
    buf[n] = 0;
    int id = -1; char nm[40] = "";
    if (sscanf(buf, "%d %39s", &id, nm) != 2 || id < 0 || id >= 20000 || !nm[0]) return;
    if (g.base[id] < 0) ++g.st.idsNamed;
    g.base[id] = (int8_t)KindFromName(nm, 0, false);
    if (g.cfg.debug && g.base[id] > 0) PS_FileLog("wind: IDE model %d '%s' -> %s", id, nm, g.base[id] == K_TREE ? "tree" : (g.base[id] == K_PLANT ? "plant" : "flex"));
}

inline Kind Classify(int mi)
{
    State& g = G();
    if (mi < 0 || mi >= 20000 || !g.modelInfo) return K_NONE;
    if (g.kind[mi] != K_UNKNOWN) return (Kind)g.kind[mi];
    const char* info = (const char*)g.modelInfo[mi];
    Kind k = K_NONE;
    if (info)
    {
        if (g.base[mi] >= 0) { k = (Kind)g.base[mi]; ++g.st.byName; }
        else
        {   // CBaseModelInfo: vtable, uint32 m_nKey (WindShader reads it at +8 on arm64 = right after the vtable)
            const uint32_t key = *(const uint32_t*)(info + sizeof(void*));
            auto it = g.keyKind.find(key);
            if (it != g.keyKind.end()) { k = (Kind)it->second; ++g.st.byKey; }
        }
        if (k == K_TREE && !g.cfg.trees) k = K_NONE;
        if (k == K_PLANT && !g.cfg.plants) k = K_NONE;
        if (k == K_FLEX && !g.cfg.flex) k = K_NONE;
        if (g.cfg.debug && k != K_NONE) PS_FileLog("wind: model %d -> %s", mi, k == K_TREE ? "tree (rigid trunk)" : (k == K_PLANT ? "plant" : "flex (flag / cable)"));
    }
    g.kind[mi] = (int8_t)k; ++g.st.models[(int)k];
    return k;
}
inline void ResetClassification() { State& g = G(); memset(g.kind, -1, sizeof(g.kind)); memset(g.st.models, 0, sizeof(g.st.models)); }

// ---------------------------------------------------------------- setup (game thread, OnModLoad)
typedef void* (*Lookup)(const char*);
inline bool Init(Lookup h, const Cfg& c)
{
    State& g = G(); g.cfg = c;
    g.flags = (unsigned*)h("curShaderStateFlags");
    g.wind = (float*)h("_ZN8CWeather4WindE");
    g.windDir = (float*)h("_ZN8CWeather7WindDirE");
    g.rain = (float*)h("_ZN8CWeather4RainE");
    g.getModelIndex = (int (*)(void*))h("_ZN18CVisibilityPlugins17GetModelInfoIndexEP8RpAtomic");
    g.modelInfo = (void**)h("_ZN10CModelInfo16ms_modelInfoPtrsE");
    g.keyGen = (uint32_t (*)(const char*))h("_ZN7CKeyGen15GetUppercaseKeyEPKc");
    BuildKeyList();
    g.st.symbols = g.flags && g.getModelIndex && g.modelInfo;
    snprintf(g.st.note, sizeof(g.st.note), "curShaderStateFlags=%p Wind=%p WindDir=%p Rain=%p GetModelInfoIndex=%p ms_modelInfoPtrs=%p KeyGen=%p keys=%d",
             (void*)g.flags, (void*)g.wind, (void*)g.windDir, (void*)g.rain, (void*)g.getModelIndex, (void*)g.modelInfo, (void*)g.keyGen, (int)g.keyKind.size());
    return g.st.symbols;
}
inline void SetCfg(const Cfg& c)
{
    State& g = G();
    const bool reclass = c.trees != g.cfg.trees || c.plants != g.cfg.plants || c.flex != g.cfg.flex;
    g.cfg = c;
    if (reclass) ResetClassification();
}

// ---------------------------------------------------------------- game thread: render callbacks + flags
inline int BeginAtomic(void* object, unsigned char type)
{
    const int prev = t_mode;
    State& g = G();
    if (!g.cfg.on || !g.st.hooked || !object || type != 1 /* rpATOMIC */) { t_mode = 0; return prev; }
    const int mi = g.getModelIndex(object);
    const Kind k = Classify(mi);
    t_mode = (int)k;
    if (k != K_NONE) ++g.st.draws[(int)k];
    return prev;
}
inline void EndAtomic(int prev) { t_mode = prev; }
inline void AdjustFlags()
{
    State& g = G();
    if (!g.flags || g.bitsTaken) return;
    const unsigned f0 = *g.flags;
    // safety: if the game itself sets 0x30000000 (bits we did not leave there), this game build uses them -> wind switches itself off
    if ((f0 & kBits) && !g.leftBits)
    {
        g.bitsTaken = true; g.st.hooked = false;
        PS_FileLog("wind: this game build already uses shader flag bits %08x (flags %08x) - wind disabled to stay safe", f0 & kBits, f0);
        return;
    }
    unsigned f = f0 & ~kBits;
    // never on skinned (bones 0x80 / 0x100), water (0x80000) or sphere-map (0x1000000) shaders
    if (t_mode > 0 && g.cfg.on && !(f & 0x180u) && !(f & 0x1080000u))
        f |= t_mode == K_TREE ? kBitA : (t_mode == K_PLANT ? kBitB : kBits);
    g.leftBits = (f & kBits) != 0;
    if (f != f0) *g.flags = f;
}

// ---------------------------------------------------------------- shader patch (RQShader::BuildSource)
static const char* const kAnchor = "vec4 WorldPos = ObjMatrix * vec4(Position,1.0);";
static const char* const kDecl = "uniform highp vec4 PS_WindA;\nuniform highp vec4 PS_WindB;\n";
static const char* const kBeg = "\n/*psw{*/";
static const char* const kEnd = "/*psw}*/\n";

inline bool PatchVertex(unsigned flags, const char* pxl, const char* vtx, std::string& out)
{
    if (!(flags & kBits) || !vtx) return false;
    if (!strstr(vtx, kAnchor) || !strstr(vtx, "uniform mat4 ObjMatrix;") || !strstr(vtx, "void main") || strstr(vtx, "PS_WindA")) return false;
    if (strstr(vtx, "Bones") || strstr(vtx, "BoneToLocal")) return false;
    const unsigned m = flags & kBits;
    const bool alphaTested = pxl && strstr(pxl, "discard") != nullptr;
    const char* mask;
    if (m == kBitA)
        mask = alphaTested
            // leaves / needles: a small bend of the whole crown + flutter away from the trunk axis
            ? "highp float ps_h = clamp(Position.z * 0.08, 0.0, 1.0); highp float ps_bend = ps_h * ps_h * 0.35;\n"
              "highp float ps_flex = smoothstep(0.45, 2.2, length(Position.xy)) * clamp(Position.z * 0.3, 0.0, 1.0);\n"
            // bark (no alpha test): rigid - it only follows the crown a few centimetres at the top, never flutters
            : "highp float ps_h = clamp(Position.z * 0.08, 0.0, 1.0); highp float ps_bend = ps_h * ps_h * 0.22;\n"
              "highp float ps_flex = 0.0;\n";
    else if (m == kBitB)
        mask = "highp float ps_bend = pow(clamp(Position.z * 0.6, 0.0, 1.0), 1.5); highp float ps_flex = ps_bend * 0.6;\n";
    else
        mask = "highp float ps_r = clamp(length(Position.xy) * 0.4, 0.0, 1.0); highp float ps_bend = ps_r * 0.5; highp float ps_flex = ps_r * 1.3;\n";
    std::string block = std::string(kBeg) + "{\n"
        "highp float ps_t = PS_WindA.x; highp float ps_ph = dot(ObjMatrix[3].xy, vec2(0.071, 0.113));\n"
        "highp float ps_sw = sin(ps_t * 0.9 + ps_ph) * 0.55 + sin(ps_t * 1.7 + ps_ph * 1.3) * 0.3;\n"
        "highp float ps_lean = 0.35 + 0.45 * PS_WindA.w;\n"
        "highp float ps_fl = sin(ps_t * 6.3 + dot(Position, vec3(2.1, 1.7, 2.9))) * 0.6 + sin(ps_t * 9.7 + dot(Position.yx, vec2(3.3, 2.2))) * 0.4;\n"
        + std::string(mask) +
        "highp vec2 ps_d = (PS_WindB.xy * (ps_lean + ps_sw) + vec2(-PS_WindB.y, PS_WindB.x) * ps_sw * 0.3) * ps_bend * PS_WindA.y;\n"
        "WorldPos.xyz += vec3(ps_d, 0.0) + vec3(PS_WindB.xy * 0.6 + vec2(-PS_WindB.y, PS_WindB.x) * 0.4, 0.5) * (ps_fl * ps_flex * PS_WindA.y * PS_WindA.z);\n"
        "}" + kEnd;
    out.assign(vtx);
    size_t a = out.find(kAnchor);
    out.insert(a + strlen(kAnchor), block);
    size_t mn = out.find("void main");
    out.insert(mn, kDecl);
    State& g = G();
    ++g.st.patched; if (m == kBitA && !alphaTested) ++g.st.trunkVariants;
    if (g.st.patched <= 12) PS_FileLog("wind: vertex shader patched (flags %08x, %s%s)", flags, m == kBitA ? "tree" : (m == kBitB ? "plant" : "flex"),
                                        m == kBitA ? (alphaTested ? " leaves" : " rigid trunk") : "");
    return true;
}

// removes the wind code again (a pair that failed the test compile)
inline bool Strip(std::string& vtx)
{
    size_t b = vtx.find(kBeg); if (b == std::string::npos) return false;
    size_t e = vtx.find(kEnd, b); if (e == std::string::npos) return false;
    vtx.erase(b, e + strlen(kEnd) - b);
    size_t d = vtx.find(kDecl); if (d != std::string::npos) vtx.erase(d, strlen(kDecl));
    ++G().st.stripped;
    return true;
}

inline bool TrialBuild(const char* pxl, const char* vtx, char* err, int errLen)
{
    GLuint vs = glCreateShader(GL_VERTEX_SHADER), fs = glCreateShader(GL_FRAGMENT_SHADER);
    glShaderSource(vs, 1, &vtx, nullptr); glCompileShader(vs);
    glShaderSource(fs, 1, &pxl, nullptr); glCompileShader(fs);
    GLint okv = 0, okf = 0, okl = 0; glGetShaderiv(vs, GL_COMPILE_STATUS, &okv); glGetShaderiv(fs, GL_COMPILE_STATUS, &okf);
    if (!okv && err) glGetShaderInfoLog(vs, errLen, nullptr, err);
    GLuint p = 0;
    if (okv && okf)
    {
        p = glCreateProgram(); glAttachShader(p, vs); glAttachShader(p, fs);
        glBindAttribLocation(p, 0, "Position");
        glLinkProgram(p); glGetProgramiv(p, GL_LINK_STATUS, &okl);
        if (!okl && err) glGetProgramInfoLog(p, errLen, nullptr, err);
        glDeleteProgram(p);
    }
    glDeleteShader(vs); glDeleteShader(fs);
    while (glGetError() != GL_NO_ERROR) {}
    return okv && okf && okl;
}

// ES2Shader::Build (render thread, GL current): the final pair the game is about to compile. Wind code that does not compile is removed.
inline bool CheckBuild(const char* pxl, const char* vtx, std::string& outV)
{
    if (!vtx || !pxl || !strstr(vtx, "PS_WindA")) return false;
    char err[512] = "";
    if (TrialBuild(pxl, vtx, err, sizeof(err))) return false;   // fine as it is
    outV.assign(vtx);
    if (!Strip(outV)) return false;
    ++G().st.failed;
    for (char* c = err; *c; ++c) if (*c == '\n' || *c == '\r') *c = ' ';
    PS_FileLog("wind: a patched vertex shader did not compile on this GPU - that variant keeps the game's shader (%s)", err);
    return true;
}

// ---------------------------------------------------------------- per frame (any thread) + uniforms (render thread)
inline void SetStorm(float k, float boost) { State& g = G(); g.storm = k; g.stormBoost = boost; }
inline void Update(float dt, bool paused)
{
    State& g = G();
    if (dt > 0.1f) dt = 0.1f; if (dt < 0.f) dt = 0.f;
    float w = g.wind ? *g.wind : 0.2f; if (!isfinite(w)) w = 0.2f; w = fminf(fmaxf(w, 0.f), 1.5f);
    float r = g.rain ? *g.rain : 0.f; if (!isfinite(r)) r = 0.f; r = fminf(fmaxf(r, 0.f), 1.f);
    float dx = 1.f, dy = 0.f;
    if (g.windDir) { float x = g.windDir[0], y = g.windDir[1], l = sqrtf(x * x + y * y); if (isfinite(l) && l > 1e-3f) { dx = x / l; dy = y / l; } }
    if (!paused)
    {
        g.t += dt * g.cfg.speed * (0.6 + w * 1.4);
        if (g.t > 100000.0) g.t -= 100000.0;
        g.gustTimer -= dt;
        if (g.gustTimer <= 0.f) { g.rng = g.rng * 1664525u + 1013904223u; g.gustTarget = (float)((g.rng >> 8) & 0xffff) / 65535.f; g.gustTimer = 1.5f + g.gustTarget * 3.f; }
        g.gust += (g.gustTarget - g.gust) * fminf(dt * 0.8f, 1.f);
    }
    if (g.storm > 0.f) w = fmaxf(w, fminf(g.storm * g.stormBoost * 1.2f, 1.5f));   // 1.6.31: storms blow, even if CWeather::Wind lags
    const float ampT = g.cfg.on ? g.cfg.intensity * (0.05f + 0.30f * w) * (1.f + g.cfg.rainBoost * r) : 0.f;
    if (g.ampS < 0.f || !g.cfg.on) g.ampS = ampT; else g.ampS += (ampT - g.ampS) * fminf(dt * 0.6f, 1.f);
    const float amp = g.ampS;
    g.uA[0] = (float)g.t; g.uA[1] = amp; g.uA[2] = 0.5f + 0.5f * w; g.uA[3] = g.gust;
    g.uB[0] = dx; g.uB[1] = dy; g.uB[2] = r; g.uB[3] = 0.f;
    g.st.wind = w; g.st.rain = r; g.st.amp = amp; g.st.dirX = dx; g.st.dirY = dy;
    ++g.frame;
}
inline void OnProgram()
{
    State& g = G();
    if (!g.st.hooked) return;
    GLint cur = 0; glGetIntegerv(GL_CURRENT_PROGRAM, &cur);
    if (cur <= 0) return;
    auto it = g.progs.find((GLuint)cur);
    if (it == g.progs.end())
    {
        const GLint a = glGetUniformLocation((GLuint)cur, "PS_WindA"), b = glGetUniformLocation((GLuint)cur, "PS_WindB");
        it = g.progs.emplace((GLuint)cur, std::make_pair(a, b)).first;
        if (a >= 0) ++g.st.programs;
    }
    if (it->second.first < 0) return;
    unsigned& pf = g.progFrame[(GLuint)cur];
    if (pf == g.frame) return;
    pf = g.frame;
    glUniform4f(it->second.first, g.uA[0], g.uA[1], g.uA[2], g.uA[3]);
    if (it->second.second >= 0) glUniform4f(it->second.second, g.uB[0], g.uB[1], g.uB[2], g.uB[3]);
}
inline void ClearPrograms() { State& g = G(); g.progs.clear(); g.progFrame.clear(); }
inline Stats& S() { return G().st; }

} // namespace pswind
