#include "native_tuner.h"
#include "xenia/kernel/nui/kinect_view.h"
#include <rex/ui/ui_system.h>
#include <rex/hid/input_system.h>
#include <imgui.h>
#include <algorithm>
#include <atomic>
#include <cstdio>

namespace {
rex::ui::IUISystem* tuner_ui=nullptr;
rex::hid::IInputSystem* tuner_input=nullptr;
std::atomic<bool> shown=false,close_requested=false;
constexpr const char* overlay_name="webcam_tuner";

class Tuner : public rex::ui::DialogBase {
 public:
  void OnShow() override {
    shown=true;close_requested=false;
    std::fprintf(stderr,"JD2015 webcam tuner opened\n");
  }
  void OnClose() override {
    shown=false;close_requested=false;
    std::fprintf(stderr,"JD2015 webcam tuner closed\n");
  }
  // Nonmodal: the game's tracker keeps processing the very frames shown here.
  bool Draw(ImGuiIO& io) override {
    bool open=!close_requested.exchange(false);
    if(ImGui::IsKeyPressed(ImGuiKey_Escape,false) ||
       ImGui::IsKeyPressed(ImGuiKey_Backspace,false)) open=false;
    if(!open) return false;
    ImGui::SetNextWindowSize(ImVec2(std::min(720.0f,io.DisplaySize.x-30),590),ImGuiCond_FirstUseEver);
    if(ImGui::Begin("Kinect Tuner - Live webcam",&open,ImGuiWindowFlags_NoCollapse)) {
      const auto frame=xe::kernel::nui::KinectView::Get().Read();
      const auto& camera=frame.webcam;
      ImGui::TextUnformatted("Direct webcam tracking - no rendered body re-tracking");
      float steadiness=jd2015::cursor_steadiness.load()*100;
      if(ImGui::SliderFloat("Cursor steadiness",&steadiness,0,100,"%.0f%%"))
        jd2015::cursor_steadiness=steadiness/100;
      ImGui::Text("Webcam: %s",camera.name.c_str());
      ImGui::Text("Camera %.1f fps | Pose %.1f ms | Game players: %u",
                  camera.frames_per_second,camera.pose_ms,frame.players);
      ImGui::Text("Camera detects person: %s | Game hands: left %s, right %s",
                  camera.seen?"YES":"NO",frame.left==2?"tracked":"lost",frame.right==2?"tracked":"lost");
      ImGui::Text("Wrist confidence: left %.0f%% | right %.0f%%",
                  camera.visibility[15]*100,camera.visibility[16]*100);
      ImGui::TextUnformatted("Keep head, shoulders and both hands inside the picture.");
      ImGui::TextUnformatted("Legs outside the camera view are estimated.");
      if(frame.width>0 && frame.height>0 && !frame.pixels.empty()) {
        const float w=std::min(650.0f,ImGui::GetContentRegionAvail().x);
        const float h=w*frame.height/frame.width;
        const ImVec2 origin=ImGui::GetCursorScreenPos();
        auto* draw=ImGui::GetWindowDrawList();
        // Draw a compact real RGB preview using the existing ImGui renderer.
        // No GPU texture ownership or image file is needed; frame data stays in RAM.
        constexpr int columns=120,rows=68;
        for(int y=0;y<rows;++y) for(int x=0;x<columns;++x) {
          const int sx=std::min(frame.width-1,x*frame.width/columns);
          const int sy=std::min(frame.height-1,y*frame.height/rows);
          const auto* rgb=&frame.pixels[(size_t(sy)*frame.width+sx)*3];
          draw->AddRectFilled(ImVec2(origin.x+x*w/columns,origin.y+y*h/rows),
            ImVec2(origin.x+(x+1)*w/columns,origin.y+(y+1)*h/rows),IM_COL32(rgb[0],rgb[1],rgb[2],255));
        }
        auto point=[&](int joint) {return ImVec2(origin.x+camera.landmarks[joint][0]*w,
                                                origin.y+camera.landmarks[joint][1]*h);};
        draw->PushClipRect(origin,ImVec2(origin.x+w,origin.y+h),true);
        const int bones[][2]={{11,12},{11,13},{13,15},{12,14},{14,16},{11,23},{12,24},{23,24}};
        for(const auto& bone:bones) if(camera.seen && camera.visibility[bone[0]]>.35f && camera.visibility[bone[1]]>.35f)
          draw->AddLine(point(bone[0]),point(bone[1]),IM_COL32(50,255,80,255),2.5f);
        for(int joint:{0,11,12,13,14,15,16}) if(camera.seen && camera.visibility[joint]>.35f)
          draw->AddCircleFilled(point(joint),4,IM_COL32(255,220,0,255));
        draw->PopClipRect();
        ImGui::Dummy(ImVec2(w,h));
      } else ImGui::TextUnformatted("Waiting for a camera frame...");
      if(ImGui::Button("Return to game (Backspace / Circle)")) open=false;
      ImGui::TextUnformatted("T toggles this window. Triangle opens it. Mouse also works.");
    }
    ImGui::End();
    return open;
  }
};
std::unique_ptr<rex::ui::IDialog> CreateTuner(rex::ui::IUISystem&) {
  return std::make_unique<Tuner>();
}
}

rex::Result<void> SetupNativeTuner(rex::ui::IUISystem& ui,rex::hid::IInputSystem& input) {
  if(tuner_ui) return rex::Ok();
  const rex::ui::OverlayConfig config{overlay_name,{rex::VirtualKey::kT},CreateTuner};
  auto result=ui.AddOverlays(std::span(&config,1));
  if(result) {tuner_ui=&ui;tuner_input=&input;}
  return result;
}
bool ShowNativeTuner() {
  if(!tuner_ui) return false;
  tuner_ui->PostTask([] {tuner_ui->ShowOverlay(overlay_name,true);});
  return true;
}
void PollNativeTunerInput() {
  if(!tuner_input) return;
  static uint16_t previous=0;
  const auto reading=tuner_input->GetState(0);
  const uint16_t buttons=reading?reading->state.buttons:0;
  const uint16_t pressed=buttons & ~previous;
  previous=buttons;
  if(pressed & rex::hid::kPadY) (void)ShowNativeTuner();
  if(shown && (pressed & rex::hid::kPadB)) close_requested=true;
}
