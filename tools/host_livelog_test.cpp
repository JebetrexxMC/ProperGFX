// 1.6.6 host test: live log panel + on-screen status (headless ImGui, no GPU).
//   g++ -std=c++17 -fsanitize=address,undefined -I<GLES headers> -Icommon -Isrc32 -Ithird_party -Ithird_party/imgui tools/host_livelog_test.cpp third_party/imgui/imgui*.cpp -Wl,--unresolved-symbols=ignore-all
#include "ps_livelog.h"
#include <assert.h>
int main(){
  ImGui::CreateContext(); ImGuiIO& io=ImGui::GetIO(); io.DisplaySize=ImVec2(1600,720); io.DeltaTime=1/60.f;
  unsigned char* px; int w,h; io.Fonts->GetTexDataAsRGBA32(&px,&w,&h);
  PS_FileLog("wind: symbols ok (x)"); PS_FileLog("clouds: ON - RenderBackground 0x1234 (ok)");
  for(int i=0;i<200;i++){ PS_FileLog("shadows: on=1 guard=ok ready=1 captured=%d",i); PS_FileLog("wind: hooked=1 wind=0.40 rain=0.00 amplitude=0.120 m"); PS_FileLog("clouds: hooked=1 posted=%d drawn=%d",i,i); PS_FileLog("sun: 12:00 dir=(0 0 1)"); }
  pswind::S().hooked=true; pswind::S().models[1]=40; pswind::S().patched=6; psclouds::S().hooked=true; psclouds::S().drawn=12; psclouds::S().ready=true;
  bool ov=true;
  for(int f=0;f<3;f++){ ImGui::NewFrame(); ImGui::Begin("t"); pslive::DrawPanel(true,true,&ov,18.f); ImGui::End(); pslive::DrawOverlay(true,true,1600,720,18.f); ImGui::Render(); }
  printf("draw lists %d vtx %d ring=%d slots wind='%.40s'\n", ImGui::GetDrawData()->CmdListsCount, ImGui::GetDrawData()->TotalVtxCount, PS_LogMem().count, PS_LogMem().slot[0]);
  pswind::S().hooked=false; strcpy(pswind::S().note,"WorldShaderPatches = 0"); char b[300]; ImVec4 c; pslive::WindLine(true,b,300,&c); printf("%s\n",b);
  ImGui::DestroyContext(); return 0;}
