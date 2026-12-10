// jd2015 - ReXGlue Recompiled Project

#include <rex/app/title_app.h>
#include <rex/filesystem/file_system.h>
#include <filesystem>
#include <cstdlib>

#include "generated/default/jd2015_init.h"
#include "nui_bridge.h"
#include "runtime_paths.h"
#include "native_tuner.h"

class Jd2015App : public rex::app::TitleApp {
 public:
  Jd2015App() : TitleApp("jd2015", kPPCImageConfig) {}
 protected:
  rex::Result<void> OnTitleLaunch(rex::kernel::TitleRuntime& title) override {
    if(auto result=SetupNativeTuner(GetUI(),GetInput()); !result) return result;
    if(std::getenv("JD2015_SHOW_TUNER")) (void)ShowNativeTuner();
    // The title creates online/cache/autodance folders even while offline.
    // Give cache: an actual writable local mount, separate from disc assets.
    auto& fs=title.GetFileSystem();
    if(!fs.FindLink("cache:")) {
      rex::filesystem::MountEntry cache;
      cache.path="\\Device\\JD2015Cache";
      cache.source=jd2015::StateRoot()/"cache";
      cache.flags=rex::filesystem::MountFlags::kWritable;
      std::error_code error;
      std::filesystem::create_directories(cache.source,error);
      if(error) return rex::Err<void>(rex::ErrorCategory::kNotFound,"Cannot create JD2015 cache directory");
      if(auto result=fs.Mount(cache); !result) return result;
      if(auto result=fs.Link("cache:",cache.path); !result) return result;
    }
    if(!StartNativeNui(title,GetControlFactory())) return rex::Err<void>(rex::ErrorCategory::kNotFound,
      "Selected webcam is unavailable. Connect the camera and restart JD2015.");
    return rex::Ok();
  }
  void OnStop() override {
    StopNativeNui();
    TitleApp::OnStop();
    ReleaseNativeNui();
  }
};

REX_TITLE_APP(Jd2015App)
