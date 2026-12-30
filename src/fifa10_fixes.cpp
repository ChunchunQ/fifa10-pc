// Small fixes of FIFA 10's own menus and match (part of fifa10_fifadllzf.dll): legal screens that stand still, time zone, the match display.
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <rex/logging.h>
#include <rex/ppc.h>
#include <rex/ppc/context.h>
#include <rex/ppc/func.h>
#include <rex/system/kernel_state.h>

namespace {
uint8_t* At(uint32_t a) { return REX_KERNEL_MEMORY()->TranslateVirtual<uint8_t*>(a); }
uint32_t Word(uint32_t a) { const uint8_t* p = At(a); return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3]; }
// [fpmode] The game switches the processor between "small numbers count" and "small numbers are 0" all the time and keeps in the context what it set last.
// Who puts an old context back must put the processor back too, or the match calculates with the wrong one.
void Back(PPCContext& ctx, const PPCContext& old) { ctx = old; ctx.fpscr.restoreGuestBits(ctx.fpscr.csr); }
void PutWord(uint32_t a, uint32_t v) { uint8_t* p = At(a); p[0] = uint8_t(v >> 24); p[1] = uint8_t(v >> 16); p[2] = uint8_t(v >> 8); p[3] = uint8_t(v); }
}  // namespace

// [bootflow] The boot flow (+24 state, +44 ms in it) shows a legal screen (3 / 5), tells the menu "AdvanceLegalScreen" when it leaves it (sub_82A72C38)
// and waits in 4 / 6 for the menu's answer (sub_82A84CC8), for ever if the menu missed the call (about 1 start in 30). The usual answer takes 5-8 s:
// after 20 s it is asked once more, after 40 s the flow goes on without it.
REX_EXTERN(sub_82A72C38);
REX_EXTERN(sub_82A84CC8);
REX_EXTERN(__imp__sub_82AA2120);
REX_EXTERN(sub_82AA2120) {
  const uint32_t flow = ctx.r3.u32;
  __imp__sub_82AA2120(ctx, base);
  const uint32_t state = Word(flow + 24), ms = Word(flow + 44);
  static uint32_t asked = 0;
  if (state != 4 && state != 6) { asked = 0; return; }
  if (ms > 20000 && asked != state) {
    asked = state;
    REXLOG_INFO("[bootflow] state {}: no answer of the menu after {} ms, asked again", state, ms);
    PutWord(flow + 24, state - 1);
    ctx.r3.u64 = flow;
    sub_82A72C38(ctx, base);
    PutWord(flow + 24, state);
  } else if (ms > 40000) {
    REXLOG_INFO("[bootflow] state {}: still no answer, going on", state);
    ctx.r3.u64 = flow;
    ctx.r4.u64 = 0x47;
    ctx.r5.u64 = 0;
    sub_82A84CC8(ctx, base);
  }
}

// [timezone] GetTimeZoneInformation (r3 = TIME_ZONE_INFORMATION*, Bias first) reads the console's setting, which the SDK answers with 0: every date in
// the online menus was UTC. The PC's own offset, summer time included.
REX_EXTERN(__imp__sub_8283D5F0);
REX_EXTERN(sub_8283D5F0) {
  const uint32_t info = ctx.r3.u32;
  __imp__sub_8283D5F0(ctx, base);
  TIME_ZONE_INFORMATION tz{};
  const DWORD now = GetTimeZoneInformation(&tz);
  if (now == TIME_ZONE_ID_INVALID || !info) return;
  const LONG bias = tz.Bias + (now == TIME_ZONE_ID_DAYLIGHT ? tz.DaylightBias : tz.StandardBias);
  PutWord(info, uint32_t(bias));
  static bool told = false;
  if (!told) REXLOG_INFO("[timezone] {} minutes from UTC", -bias);
  told = true;
}

// [hud] Once in a while one of the games plays without score, names and radar. A settings event (sub_82BD59E8: r3 = HUD manager, r4 = {value, which 0-8})
// is thrown away without a word while the manager's match data (+0x228c) is not there yet: it is kept and given again as soon as it is (sub_82BD6A88, each
// frame). The flags (display +0x14..0x20, "visible" +0x4b0) go into the log when they change.
REX_EXTERN(sub_82CB5530);
REX_EXTERN(sub_82CAC648);
REX_EXTERN(sub_8268C1E0);
REX_EXTERN(__imp__sub_82BD59E8);
REX_EXTERN(__imp__sub_82BD6A88);
namespace {
uint32_t g_overlay = 0;
struct Kept { bool have = false; uint32_t value = 0; };
std::array<Kept, 9> g_kept;
int g_waiting = 0;

bool MatchDataThere(PPCContext& ctx, uint8_t* base, uint32_t manager) {
  const PPCContext before = ctx;
  ctx.r1.u64 = ctx.r1.u32 - 0x100;
  const uint32_t guard = ctx.r1.u32 + 0x80;
  ctx.r3.u64 = guard;
  ctx.r4.u64 = Word(manager + 0x228c);
  sub_82CB5530(ctx, base);
  const bool there = Word(guard + 4) != 0;
  ctx.r3.u64 = guard;
  sub_82CAC648(ctx, base);
  Back(ctx, before);
  return there;
}
}  // namespace

REX_EXTERN(sub_82BD59E8) {
  const uint32_t manager = ctx.r3.u32, value = Word(ctx.r4.u32), which = Word(ctx.r4.u32 + 4);
  const bool there = MatchDataThere(ctx, base, manager);
  REXLOG_INFO("[hud] setting {} = {}{}", which, value, there ? "" : " (too early, kept)");
  if (which < g_kept.size()) {
    if (g_kept[which].have) { g_kept[which].have = false; --g_waiting; }
    if (!there) { g_kept[which] = {true, value}; ++g_waiting; }
  }
  __imp__sub_82BD59E8(ctx, base);
}

// The kept settings, as soon as the match data is there. That has to be before the overlay opens the match page (sub_82BD7BD0, page 1 -> 2): each setting also saves the
// display's flags (+0x14..0x23 -> +0x24..0x33), and the page puts the saved ones back (sub_82BD8E50). Nothing saved = "net match" (+0x21) is lost: an online match then asked for the
// teams of an offline one: "undefined" in the score bar, no radar, "Error 404 Big not found" (about one match in four between two PCs).
static void GiveKept(PPCContext& ctx, uint8_t* base, uint32_t manager) {
  if (g_waiting > 0 && MatchDataThere(ctx, base, manager)) {
    const PPCContext before = ctx;
    ctx.r1.u64 = ctx.r1.u32 - 0x100;
    const uint32_t event = ctx.r1.u32 + 0x80;
    // "net match" (+0x21 of the display) comes with the match info (manager +0x242f)
    if (const uint32_t display = Word(manager + 0x1dc0)) *At(display + 0x21) = *At(manager + 0x242f);
    for (uint32_t i = 0; i < g_kept.size(); ++i) {
      if (!g_kept[i].have) continue;
      g_kept[i].have = false;
      PutWord(event, g_kept[i].value);
      PutWord(event + 4, i);
      ctx.r3.u64 = manager;
      ctx.r4.u64 = event;
      __imp__sub_82BD59E8(ctx, base);
      REXLOG_INFO("[hud] kept setting {} = {} given again", i, g_kept[i].value);
    }
    g_waiting = 0;
    Back(ctx, before);
  }
}

REX_EXTERN(sub_82BD6A88) {
  const uint32_t manager = ctx.r3.u32;
  GiveKept(ctx, base, manager);
  {
    const PPCContext before = ctx;
    sub_8268C1E0(ctx, base);
    const uint32_t shown = ctx.r3.u32 >= 0x10000u ? *At(ctx.r3.u32 + 0x4b0) : 99, display = Word(manager + 0x1dc0);
    Back(ctx, before);
    static uint32_t last[5] = {};
    static int lines = 0;
    const uint32_t now[5] = {shown, Word(display + 0x14), Word(display + 0x18), Word(display + 0x1c), Word(display + 0x20)};
    bool same = true;
    for (int i = 0; i < 5; ++i) { same = same && now[i] == last[i]; last[i] = now[i]; }
    if (!same && lines < 300) { ++lines; REXLOG_INFO("[hud] visible {} flags {:08X} {:08X} {:08X} {:08X}", now[0], now[1], now[2], now[3], now[4]); }
  }
  __imp__sub_82BD6A88(ctx, base);
}

// [beginmatch] From the second match of a manager career or a tournament on: no score, no radar, and the practice pitch's name bar stays. The overlay
// (sub_82BD7BD0: +7684 = page, 0 practice arena, 1 warm-up, 2 match) leaves page 0 only after the message "FE::FIFA::BeginMatch" (sub_82AE3628). The match object sends it when the arena
// behind the menus goes away (its message 62), but on the way out of a match (message 51) it sets "leave the next one out" (+2505), and from the manager's office straight into the next
// match no other message 62 comes. Here: when the match has loaded (substate 1 -> 2), the message was not sent since the last match and the overlay still stands on page 0, it is sent.
REX_EXTERN(__imp__sub_82AE3628);
REX_EXTERN(__imp__sub_82BD7BD0);
REX_EXTERN(sub_82A01578);
REX_EXTERN(sub_829E6440);
namespace {
bool g_begun = false;
}  // namespace
REX_EXTERN(sub_82AE3628) { g_begun = true; __imp__sub_82AE3628(ctx, base); }
REX_EXTERN(sub_82BD7BD0) {
  g_overlay = ctx.r3.u32;
  GiveKept(ctx, base, g_overlay);
  const uint32_t was = Word(g_overlay + 7684);
  __imp__sub_82BD7BD0(ctx, base);
  if (Word(g_overlay + 7684) != was) REXLOG_INFO("[hud] page {} -> {}", int(was), int(Word(g_overlay + 7684)));
}
// sub_82A96F28 sets the match object's substate (r4: 0 new, 1 -> 2 loaded, 15 in the match)
REX_EXTERN(__imp__sub_82A96F28);
REX_EXTERN(sub_82A96F28) {
  const uint32_t substate = ctx.r4.u32;
  __imp__sub_82A96F28(ctx, base);
  if (substate == 0) g_begun = false;
  if (substate != 2 || g_begun || !g_overlay || Word(g_overlay + 7684) != 0) return;
  REXLOG_INFO("[beginmatch] the overlay was not told that a match begins: told now");
  const PPCContext before = ctx;
  ctx.r1.u64 = ctx.r1.u32 - 0x100;
  sub_82A01578(ctx, base);
  sub_829E6440(ctx, base);
  sub_82AE3628(ctx, base);
  Back(ctx, before);
}

// [storeexit] The FIFA 10 Store cannot be left after about 15 s in it: the menu thread stands still for good. Leaving, the game cancels its three
// lists of offers (sub_8310D5B8 = XMsgCancelIORequest(r3 = overlapped, wait)); they are done long ago and their events were read, and the SDK waits for
// the event once more. Only a request that still runs (result 997) is waited for.
REX_EXTERN(__imp__sub_8310D5B8);
REX_EXTERN(sub_8310D5B8) {
  if (Word(ctx.r3.u32) != 997) { ctx.r3.u64 = 0; return; }
  __imp__sub_8310D5B8(ctx, base);
}
