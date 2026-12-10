#pragma once
#include <rex/result.h>
namespace rex::ui { class IUISystem; }
namespace rex::hid { class IInputSystem; }
rex::Result<void> SetupNativeTuner(rex::ui::IUISystem&,rex::hid::IInputSystem&);
void PollNativeTunerInput();
bool ShowNativeTuner();
