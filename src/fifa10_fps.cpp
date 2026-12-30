// [cut60] Cutscenes, replays and set pieces at the normal frame rate. The same limiter as in Euro 2008 and
// FIFA 08: 0x8268C4D8 calls the busy-wait limiter sub_82689DE8 with 40 fps while a scene plays. The game keeps time by its clock: only the
// number of pictures changes. This file is part of fifa10_fifadllzf.dll (the game's program), see CMakeLists.txt.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <rex/chrono/clock.h>
#include <rex/cvar.h>
#include <rex/logging.h>
#include <rex/ppc.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <format>
#include <map>
#include <mutex>
#include <string>

REXCVAR_DEFINE_BOOL(fifa10_60fps_cutscenes, true, "Fifa10", "Cutscenes, replays and set pieces at the normal frame rate instead of 30 / 40 fps");

// config/fifa10_overrides.toml, right after "li r4, 40" at 0x8268C4D0.
void Fifa10CutsceneLimitHook(PPCRegister& r4) {
  if (!REXCVAR_GET(fifa10_60fps_cutscenes)) return;
  static std::atomic<uint32_t> logged{0};   // one line for each of the limits (40, 60, 200)
  const uint32_t bit = r4.u32 == 40 ? 1 : r4.u32 == 60 ? 2 : 4;
  if (!(logged.fetch_or(bit, std::memory_order_relaxed) & bit))
    REXLOG_INFO("[fps] the game's {} fps limit lifted (the Frame rate row sets the rate)", r4.u32);
  r4.u64 = 1000;
}

// [novblank] First instruction of sub_8289A490, the game's "set present interval": 2 = every second vblank (menus, replays, scenes: half of the
// Frame rate row), 1 = the picture waits for the console's next vblank on top of ReGPU's own cap, 0 = at once. The Frame rate row and VSync set the pace here, so always 0.
void Fifa10PresentIntervalHook(PPCRegister& r3) {
  if (!REXCVAR_GET(fifa10_60fps_cutscenes)) return;
  static std::atomic<bool> logged{false};
  if (!logged.exchange(true, std::memory_order_relaxed)) REXLOG_INFO("[fps] present interval {} asked for: no wait for the vblank", r3.u32);
  r3.u64 = 0;
}

// [nospin] The limiter sub_82689DE8 waits in a loop that never sleeps: one processor core at 100 % for nothing. At the top of that loop (0x82689E28, r11 = loop count, r29 = the
// time to wait for): sleep instead, the last 0.1 ms as before.
void Fifa10SpinWaitHook(PPCRegister& r11, PPCRegister& r29) {
  const uint64_t now = rex::chrono::Clock::QueryGuestTickCount(), f = rex::chrono::Clock::guest_tick_frequency();
  const int64_t left = int64_t(r29.u64 - now);
  if (left <= 0 || !f) return;
  const int64_t us = left * 1000000 / int64_t(f);
  r11.u64 = 4;
  if (us < 150) return;
  thread_local HANDLE timer = CreateWaitableTimerExW(nullptr, nullptr, 0x2 /* high resolution */, TIMER_ALL_ACCESS);
  LARGE_INTEGER due;
  due.QuadPart = -std::min<int64_t>(us - 100, 20000) * 10;
  if (timer && SetWaitableTimer(timer, &due, 0, nullptr, nullptr, FALSE)) WaitForSingleObject(timer, 50);
}

// [fencewait] sub_82667318 is one round of D3D's wait for the GPU: 32 x db16cyc (nothing on a PC), then "has the read pointer
// ([device+10896]) moved since last time ([r3+8])?". Called in a loop that never sleeps, it burns a core on the render thread. While nothing has moved the thread now
// sleeps until ReGPU writes a fence or its read pointer (rexgpu-regpu.dll, driver::WaitForGpuWrite), 1 ms at most; D3D's own checks run as before.
REXCVAR_DEFINE_BOOL(fifa10_fence_sleep, true, "Fifa10", "The render thread sleeps while it waits for the graphics card instead of burning a core");
REX_EXTERN(__imp__sub_82667318);
REX_EXTERN(sub_82667318) {
  using WaitFn = void (*)(const volatile uint32_t*, uint32_t, uint32_t);
  static const WaitFn wait = [] {
    HMODULE m = GetModuleHandleW(L"rexgpu-regpu.dll");
    auto f = m ? reinterpret_cast<WaitFn>(GetProcAddress(m, "port_regpu_wait_write")) : nullptr;
    REXLOG_INFO("[fencewait] {}", f ? "on" : "not in this renderer");
    return f;
  }();
  if (wait && REXCVAR_GET(fifa10_fence_sleep)) {
    const auto load = [base](uint32_t a) { return __builtin_bswap32(*reinterpret_cast<volatile uint32_t*>(base + a)); };
    const uint32_t word = load(load(ctx.r3.u32) + 10896);
    // 0xE0000000 and up lies one page further on the PC (as REX_LOAD_U32 reads it); the read pointer's page is there.
    const auto word_at = reinterpret_cast<volatile uint32_t*>(base + word + (word >= 0xE0000000u ? 0x1000u : 0u));
    if (word) wait(word_at, __builtin_bswap32(load(ctx.r3.u32 + 8)), 1);
  }
  __imp__sub_82667318(ctx, base);
}

// ---- diagnostics: fixed-step tickers (--fifa10_trace_ticks) --------------------------------------------------------
// sub_8268A338 waits for the next step of a fixed-rate ticker (simulation, AI). Steps per second and per caller go to the log: they
// must be the same at every frame rate.
REXCVAR_DEFINE_BOOL(fifa10_trace_ticks, false, "Fifa10", "Diagnostics: log the fixed-step tickers' steps per second");
void Fifa10TickerTraceHook(PPCRegister& r3, PPCRegister& r12) {
  static const bool on = REXCVAR_GET(fifa10_trace_ticks);
  if (!on) return;
  static std::mutex mu;
  static std::map<uint32_t, uint32_t> n;
  static auto t0 = std::chrono::steady_clock::now();
  std::lock_guard<std::mutex> lock(mu);
  ++n[r12.u32];
  const double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
  if (s < 5.0) return;
  std::string out;
  for (auto& [lr, c] : n) out += " " + std::to_string(int(c / s * 10 + 0.5) / 10.0).substr(0, 5) + "/s from " + std::format("{:08X}", lr);
  REXLOG_INFO("[ticks]{}", out);
  n.clear();
  t0 = std::chrono::steady_clock::now();
}
