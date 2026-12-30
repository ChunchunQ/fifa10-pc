// fifa10 - FIFA 10 (Xbox 360, Europe) on ReXGlue: the app, public (offline) build. Paths and settings: src/offline.
// The app is only the disc's small launcher (default.xex); the game itself is fifadllzf.xex, built as fifa10_fifadllzf.dll.

#pragma once

#include <rex/cvar.h>
#include <rex/filesystem.h>
#include <rex/logging.h>
#include <rex/rex_app.h>
#include <rex/input/input_system.h>
#include <rex/system/gpu_plugin.h>
#include <rex/system/kernel_state.h>
#include <rex/ui/imgui_drawer.h>
#include <rex/ui/windowed_app_context.h>
#include <imgui.h>  // F1 panel fonts (OnConfigureFonts)

#include "offline/offline_setup.h"  // paths, settings

#include <atomic>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <thread>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

// [quitwd] if the shutdown is not over 4 s after it began, the process ends at once (settings are
// saved as they change). Euro 2008's window also ignored its first close click without it.
inline void StartQuitWatchdog() {
  std::thread([] {
    std::this_thread::sleep_for(std::chrono::seconds(4));
    REXLOG_WARN("[fifa10] shutdown still running after 4 s: ending the process");
    std::_Exit(0);
  }).detach();
}

struct ImFont;
struct ImFontAtlas;

void Fifa10ConfigureXmaFix(rex::RuntimeConfig& config);         // xma_fix/factory.cpp
void Fifa10ConfigureGraphics(rex::RuntimeConfig& config);       // fifa10_graphics_defaults.cpp (Xenos only)

inline constexpr const char* kWindowTitle = "FIFA 10";
inline constexpr uint32_t kLauncherTable = 0x80010000u;  // [launchertable]


class Fifa10App : public rex::ReXApp {
 public:
  using rex::ReXApp::ReXApp;

  static std::unique_ptr<rex::ui::WindowedApp> Create(rex::ui::WindowedAppContext& ctx) {
    // [launchertable] The launcher's function table at kLauncherTable, not behind its image, where the game's own program is
    // loaded (tools/windows/fix_vpkd3d.ps1 changes the generated code the same way). image_size only places that table here.
    static rex::PPCImageInfo info = PPCImageConfig;
    info.image_size = kLauncherTable - info.image_base;
    return std::unique_ptr<Fifa10App>(new Fifa10App(ctx, "fifa10", info));
  }

  // <root>\Game, <root>\userdata and the log are found here (offline_setup.cpp).
  void OnConfigurePaths(rex::PathConfig& paths) override { fifa10::ConfigurePaths(paths); }

  void OnCreateDialogs(rex::ui::ImGuiDrawer* drawer) override {
    fifa10::CreateSetupUi(
        drawer,
        [this]() -> rex::input::InputSystem* {
          return runtime() ? static_cast<rex::input::InputSystem*>(runtime()->input_system()) : nullptr;
        },
        [this] { app_context().QuitFromUIThread(); });
  }

  void OnPreSetup(rex::RuntimeConfig& config) override {
    // ReGPU, frame rate, render resolution (offline_setup.cpp)
    fifa10::ApplyStartSettings(config);
    if (config.gpu_plugin.empty())
      config.gpu_plugin = "xenos";
    Fifa10ConfigureXmaFix(config);
    Fifa10ConfigureGraphics(config);
  }

#if defined(_WIN32)
  // ReGPU (rexgpu-regpu.dll) has no ReXGlue presenter: its own drawer records the ImGui overlays (F1 panel,
  // notices) on the UI thread and ReGPU's Present draws the latest one. (The plugin's exports keep MK9's names.)
  std::unique_ptr<rex::ui::ImmediateDrawer> OnCreateImmediateDrawer() override {
    HMODULE regpu = GetModuleHandleW(L"rexgpu-regpu.dll");
    if (!regpu)
      return nullptr;
    using CreateFn = rex::ui::ImmediateDrawer* (*)();
    using SetCallbackFn = void (*)(bool (*)(void*, uint32_t, uint32_t), void*);
    auto create = reinterpret_cast<CreateFn>(GetProcAddress(regpu, "mk9_regpu_create_overlay_drawer"));
    auto set_callback =
        reinterpret_cast<SetCallbackFn>(GetProcAddress(regpu, "mk9_regpu_set_overlay_callback"));
    overlay_capture_ = reinterpret_cast<CaptureFn>(GetProcAddress(regpu, "mk9_regpu_overlay_capture"));
    if (!create || !set_callback || !overlay_capture_) {
      REXLOG_WARN("ReGPU overlay exports missing: no F1 panel");
      return nullptr;
    }
    std::unique_ptr<rex::ui::ImmediateDrawer> drawer(create());
    overlay_drawer_ = drawer.get();
    set_callback(&Fifa10App::OverlayAtPresent, this);
    REXLOG_INFO("ReGPU overlay: ImGui dialogs drawn at Present");
    return drawer;
  }
#endif

  void OnShutdown() override {
#if defined(_WIN32)
    overlay_drawer_ = nullptr;
#endif
    StartQuitWatchdog();
  }

  // Fonts of the overlay.
  void OnConfigureFonts(ImFontAtlas* atlas) override {
    ImFont* body = nullptr;
    ImFont* title = nullptr;
    fifa10::LoadUiFonts(atlas, &body, &title);
    fifa10::SetSetupFonts(body, title);
  }

  // Says in the log when no game files were found (offline_setup.cpp).
  std::optional<rex::PathConfig> OnFinalizePaths(const rex::PathConfig& defaults,
                                                 std::function<void(rex::PathConfig)> resume) override {
    (void)resume;
    return fifa10::FinalizePaths(defaults);
  }

  // [twomodules] The launcher (default.xex) loads the game as "fifadllzf.xex"; the SDK looks its recompiled code up by the full
  // device path, codegen registers the short name (fifa10_manifest.toml guest_path). Register the path it asks for too.
  void OnLoadXexImage(std::string& xex_image) override {
    (void)xex_image;
    runtime()->kernel_state()->RegisterRecompiledModule("fifadllzf.xex", "\\Device\\Harddisk0\\Partition1\\fifadllzf.xex",
                                                        "fifa10_fifadllzf");
  }

  void OnPostSetup() override {
    if (window())
      window()->SetTitle(kWindowTitle);
  }

 private:
#if defined(_WIN32)
  using CaptureFn = void (*)(rex::ui::ImmediateDrawer*, uint32_t, uint32_t,
                             void (*)(void*, rex::ui::UIDrawContext&), void*);

  // ReGPU's Present thread: says whether anything is to be drawn and records the next frame on the UI thread.
  static bool OverlayAtPresent(void* user, uint32_t w, uint32_t h) {
    fifa10::NotePresent();   // the Show FPS corner counts presented frames
    auto* app = static_cast<Fifa10App*>(user);
    if (!app->overlay_drawer_ || !app->imgui_drawer() || !app->imgui_drawer()->HasDialogs())
      return false;
    if (!app->overlay_capture_pending_.exchange(true)) {
      app->app_context().CallInUIThread([app, w, h] {
        if (app->overlay_drawer_ && app->imgui_drawer())
          app->overlay_capture_(app->overlay_drawer_, w, h,
                                [](void* u, rex::ui::UIDrawContext& ctx) {
                                  static_cast<Fifa10App*>(u)->imgui_drawer()->Draw(ctx);
                                },
                                app);
        app->overlay_capture_pending_.store(false);
      });
    }
    return true;
  }

  rex::ui::ImmediateDrawer* overlay_drawer_ = nullptr;  // owned by ReXApp
  CaptureFn overlay_capture_ = nullptr;
  std::atomic<bool> overlay_capture_pending_{false};
#endif
};
