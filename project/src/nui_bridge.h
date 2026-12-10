#pragma once
namespace rex::kernel { class TitleRuntime; }
namespace rex { class IInterfaceFactory; }
bool StartNativeNui(rex::kernel::TitleRuntime& runtime,rex::IInterfaceFactory& controls);
void StopNativeNui();
void ReleaseNativeNui();
bool CheckNativeNui(rex::kernel::TitleRuntime& runtime);
