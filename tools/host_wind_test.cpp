// 1.6.5 host test: wind model classification + wind / cloud GLSL dumped for glslang.
//   g++ -std=c++17 -Icommon -Isrc32 tools/host_wind_test.cpp -lGLESv2 -o /tmp/wt && /tmp/wt /tmp/wtout
//   then: glslang /tmp/wtout/*.vert /tmp/wtout/*.frag
#include "ps_wind.h"
#include "ps_clouds.h"
#include <cstdio>
#include <string>
static void Dump(const std::string& dir, const char* name, const std::string& s) { FILE* f = fopen((dir + "/" + name).c_str(), "wb"); if (f) { fwrite(s.data(), 1, s.size(), f); fclose(f); } }
int main(int argc, char** argv)
{
    const std::string out = argc > 1 ? argv[1] : "/tmp/wtout";
    int bad = 0;
    struct { const char* n; unsigned sp; bool lod; pswind::Kind k; } cases[] = {
        {"sm_redwood_", 0, false, pswind::K_TREE}, {"veg_palm04", 1, false, pswind::K_TREE}, {"tree_hipoly06", 0, false, pswind::K_TREE},
        {"sm_bushytree", 0, false, pswind::K_TREE}, {"veg_bush08", 0, false, pswind::K_PLANT}, {"grassplant", 0, false, pswind::K_PLANT},
        {"veg_fern_balcny_kb2", 0, false, pswind::K_PLANT}, {"sm_cactus1", 1, false, pswind::K_NONE}, {"pckly_pear", 0, false, pswind::K_NONE},
        {"joshua_tree", 1, false, pswind::K_NONE}, {"dead_tree_17", 1, false, pswind::K_NONE}, {"sm_des_stump", 0, false, pswind::K_NONE},
        {"kmb_flag", 0, false, pswind::K_FLEX}, {"telewires_01", 0, false, pswind::K_FLEX}, {"washline03", 0, false, pswind::K_FLEX},
        {"lodtree_01", 1, true, pswind::K_NONE}, {"des_rock1", 0, false, pswind::K_NONE}, {"bigbuilding01", 0, false, pswind::K_NONE},
    };
    for (auto& c : cases)
    {
        pswind::Kind k = pswind::KindFromName(c.n, c.sp, c.lod);
        if (k != c.k) { ++bad; printf("FAIL classify %-22s got %d want %d\n", c.n, (int)k, (int)c.k); }
    }
    printf("classification: %d cases, %d failed\n", (int)(sizeof(cases) / sizeof(cases[0])), bad);

    const std::string vs = "precision highp float;\nattribute vec3 Position;\nattribute vec3 Normal;\nuniform mat4 ObjMatrix;\nuniform mat4 ViewMatrix;\nuniform mat4 ProjMatrix;\n"
                           "varying lowp vec4 Out_Color;\nvoid main() {\nvec4 WorldPos = ObjMatrix * vec4(Position,1.0);\ngl_Position = ProjMatrix * (ViewMatrix * WorldPos);\nOut_Color = vec4(Normal, 1.0);\n}\n";
    const std::string fsLeaf = "precision mediump float;\nvarying lowp vec4 Out_Color;\nvoid main() {\nif (Out_Color.a < 0.2) discard;\ngl_FragColor = Out_Color;\n}\n";
    const std::string fsBark = "precision mediump float;\nvarying lowp vec4 Out_Color;\nvoid main() {\ngl_FragColor = Out_Color;\n}\n";
    struct { const char* n; unsigned fl; const std::string* fs; } pv[] = {
        {"wind_tree_leaves.vert", pswind::kBitA, &fsLeaf}, {"wind_tree_trunk.vert", pswind::kBitA, &fsBark},
        {"wind_plant.vert", pswind::kBitB, &fsLeaf}, {"wind_flex.vert", pswind::kBits, &fsBark} };
    for (auto& p : pv)
    {
        std::string o;
        if (!pswind::PatchVertex(p.fl, p.fs->c_str(), vs.c_str(), o)) { ++bad; printf("FAIL patch %s\n", p.n); continue; }
        std::string st = o;
        if (!pswind::Strip(st) || st != vs) { ++bad; printf("FAIL strip %s\n", p.n); }
        if (strcmp(p.n, "wind_tree_trunk.vert") == 0 && o.find("ps_flex = 0.0") == std::string::npos) { ++bad; printf("FAIL trunk not rigid\n"); }
        Dump(out, p.n, o);
    }
    std::string sk; if (pswind::PatchVertex(pswind::kBitA, fsLeaf.c_str(), ("uniform highp vec4 Bones[40];\n" + vs).c_str(), sk)) { ++bad; printf("FAIL skinned patched\n"); }
    Dump(out, "wind_frag.frag", fsLeaf);
    for (int q = 0; q < 3; ++q)
    {
        char def[64]; snprintf(def, sizeof(def), "#define CL_STEPS %d\n", q == 0 ? 0 : (q == 1 ? 5 : 8));
        char nm[32]; snprintf(nm, sizeof(nm), "clouds_q%d.frag", q);
        Dump(out, nm, std::string(def) + psclouds::kFSHead + psclouds::kFSBody);
    }
    Dump(out, "clouds.vert", psclouds::kVS);
    Dump(out, "clouds_comp.frag", psclouds::kCompFS);
    printf("wind / clouds host test: %s\n", bad ? "FAILED" : "ok");
    return bad ? 1 : 0;
}
