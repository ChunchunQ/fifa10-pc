// [wide] Screens wider than 16:9. ReGPU draws the picture as wide as the window; the match's own camera has to be told, or the game
// works out its shadows on the pitch, and what it leaves out at the sides, for a 16:9 view. Every match camera goes through sub_82BF7070 (r3 = the view it fills in, r4 = the camera
// manager, r5 = which of its views): +68 = half the width at distance 1, +72 = half the height. Only the width grows, so the height of the picture stays the game's.
// The menus' globe and the like have cameras of their own: there ReGPU widens the view itself (port_regpu_game_wide says when). Part of fifa10_fifadllzf.dll. 
// The marks over the players (chosen player, off-screen arrows, names) are 2D: sub_82BCACC8 turns a place on the pitch into a 1820 x 1024 screen and eight functions put the marks there.
// Inside those the screen is as wide as the picture (sub_82BC6970), and the list is drawn that wide (sub_8288FF00; ReGPU leaves it: Host::wideFlat). The radar's dots are in the same
// list, at 16:9 places: moved to the middle.
#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <cstring>

#include <windows.h>

#include <rex/logging.h>
#include <rex/ppc/context.h>
#include <rex/ppc/func.h>

REX_EXTERN(__imp__sub_82BF7070);

namespace {
float GetF(uint8_t* base, uint32_t a) {
  const uint32_t v = __builtin_bswap32(*reinterpret_cast<volatile uint32_t*>(base + a));
  float f;
  std::memcpy(&f, &v, 4);
  return f;
}
void SetF(uint8_t* base, uint32_t a, float f) {
  uint32_t v;
  std::memcpy(&v, &f, 4);
  *reinterpret_cast<volatile uint32_t*>(base + a) = __builtin_bswap32(v);
}
}  // namespace

namespace {
std::atomic<float> g_by{1.0f};        // how much wider the match is drawn
thread_local int g_marks = 0;         // inside a function that places marks over the players
thread_local bool g_drawing = false;  // inside the list's drawing
constexpr float kScreen = 1820.0f;    // the marks' 16:9 screen (its height is 1024)
float By() { return g_by.load(std::memory_order_relaxed); }
float Shift() { return kScreen * (By() - 1.0f) / 2; }
}  // namespace

// how wide the marks' screen is: r5 -> width
REX_EXTERN(__imp__sub_82BC6970);
REX_EXTERN(sub_82BC6970) {
  const uint32_t width = ctx.r5.u32;
  __imp__sub_82BC6970(ctx, base);
  if (g_marks && By() > 1.0f) {
    auto* p = reinterpret_cast<volatile uint32_t*>(base + width);
    *p = __builtin_bswap32(uint32_t(float(__builtin_bswap32(*p)) * By()));
  }
}

// a place on the pitch -> the screen (r4 -> x, r5 -> y); asked from elsewhere it answers for a 16:9 picture, as the game expects
REX_EXTERN(__imp__sub_82BCACC8);
REX_EXTERN(sub_82BCACC8) {
  const uint32_t x = ctx.r4.u32;
  const float before = GetF(base, x);
  __imp__sub_82BCACC8(ctx, base);
  if (g_marks || By() <= 1.0f) return;
  if (const float now = GetF(base, x); now != before) SetF(base, x, kScreen / 2 + (now - kScreen / 2) * By());
}

#define WIDE_MARKS(name)                 \
  REX_EXTERN(__imp__##name);             \
  REX_EXTERN(name) {                     \
    ++g_marks;                           \
    __imp__##name(ctx, base);            \
    --g_marks;                           \
  }
WIDE_MARKS(sub_82BCB678)
WIDE_MARKS(sub_82BCBC08)
WIDE_MARKS(sub_82BCBE18)
WIDE_MARKS(sub_82BCC600)
WIDE_MARKS(sub_82BCC880)
WIDE_MARKS(sub_82BCCB00)
WIDE_MARKS(sub_82BCD418)
WIDE_MARKS(sub_82BCD6D8)

// a picture into the list: four corners (f1 f2, f3 f4, f5 f6, f7 f8)
REX_EXTERN(__imp__sub_82890668);
REX_EXTERN(sub_82890668) {
  if (!g_marks && By() > 1.0f)
    for (auto* x : {&ctx.f1, &ctx.f3, &ctx.f5, &ctx.f7}) x->f64 += Shift();
  __imp__sub_82890668(ctx, base);
}

// the same with the corners in memory (r4 -> x y, x y, x y, x y): the radar's dots
REX_EXTERN(__imp__sub_828907C8);
REX_EXTERN(sub_828907C8) {
  const uint32_t at = ctx.r4.u32;
  const bool move = !g_marks && By() > 1.0f;
  float was[4];
  for (uint32_t i = 0; move && i < 4; ++i) SetF(base, at + i * 8, (was[i] = GetF(base, at + i * 8)) + Shift());
  __imp__sub_828907C8(ctx, base);
  for (uint32_t i = 0; move && i < 4; ++i) SetF(base, at + i * 8, was[i]);
}

// a text of the list (f1 = x, f2 = y): the players' names in online matches (sub_82BCBC08). Texts are drawn in the 16:9 middle, not as wide as the pictures of the list.
REX_EXTERN(__imp__sub_8288FE28);
REX_EXTERN(sub_8288FE28) {
  if (g_marks && By() > 1.0f) ctx.f1.f64 -= Shift();
  __imp__sub_8288FE28(ctx, base);
}

// the list drawn on its screen (r3 = width, r4 = 1024)
REX_EXTERN(__imp__sub_8288FF00);
REX_EXTERN(sub_8288FF00) {
  g_drawing = true;
  __imp__sub_8288FF00(ctx, base);
  g_drawing = false;
}
REX_EXTERN(__imp__sub_828685D0);
REX_EXTERN(sub_828685D0) {
  if (g_drawing && ctx.r4.u32 == 1024 && By() > 1.0f) ctx.r3.u64 = uint32_t(float(ctx.r3.u32) * By());
  __imp__sub_828685D0(ctx, base);
}

REX_EXTERN(sub_82BF7070) {
  using WideFn = float (*)();
  static const WideFn wide = [] {
    HMODULE m = GetModuleHandleW(L"rexgpu-regpu.dll");
    return m ? reinterpret_cast<WideFn>(GetProcAddress(m, "port_regpu_game_wide")) : nullptr;
  }();
  const uint32_t view = ctx.r3.u32, which = ctx.r5.u32;
  __imp__sub_82BF7070(ctx, base);
  const float by = wide ? wide() : 1.0f;  // 1 on a 16:9 screen
  g_by.store(by, std::memory_order_relaxed);
  if (by <= 1.0f) return;
  const float x = GetF(base, view + 68), y = GetF(base, view + 72);
  static uint32_t told = 0;
  if (which < 32 && !(told & 1u << which)) {
    told |= 1u << which;
    REXLOG_INFO("[wide] match camera {}: half width {}, half height {}, {} times as wide", which, x, y, by);
  }
  SetF(base, view + 68, x * by);
}
