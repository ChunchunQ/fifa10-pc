// [sndqueue] The sound engine's command queue has no end check (24 Dec 2026, a crash in an online match): every sound call of the game appends a command (function, parameters) at
// queue + used, the mixer thread runs them all and sets used to 0. The game gives it 80 KB, enough on the console, where the mixer comes every 5 ms. When the PC is busy the mixer
// comes late, the queue runs over its end into the next block of the sound memory, and the mixer calls whatever stands there ("Call to invalid ... 0x3C0C7E51", WC2010, lr 82F9CBA8).
// Here: right after the sound system is made, a queue of our own of 4 MB (1 MB ran over in FIFA 08 with the mixer made 6 s late).
// Object: +48 queue, +200 size, +204 used, +208 the most used so far. Part of fifa10_fifadllzf.dll.
#include <windows.h>

#include <cstdlib>

#include <rex/logging.h>
#include <rex/ppc/context.h>
#include <rex/ppc/func.h>
#include <rex/system/kernel_state.h>
#include <rex/system/xmemory.h>

namespace {
constexpr uint32_t kQueue = 48, kSize = 200, kUsed = 204, kMost = 208, kOurs = 0x400000;
uint32_t Get(uint8_t* base, uint32_t a) { return __builtin_bswap32(*reinterpret_cast<volatile uint32_t*>(base + a)); }
void Set(uint8_t* base, uint32_t a, uint32_t v) { *reinterpret_cast<volatile uint32_t*>(base + a) = __builtin_bswap32(v); }
uint32_t g_old_size = 0;
}  // namespace

REX_EXTERN(__imp__sub_82F153A0);  // makes the sound system (r3 allocator, r4 bytes for the queue) -> r3 object, 0 = no memory
REX_EXTERN(sub_82F153A0) {
  const uint32_t size = ctx.r4.u32;
  __imp__sub_82F153A0(ctx, base);
  const uint32_t snd = ctx.r3.u32;
  if (!snd || Get(base, snd + kUsed) || size >= kOurs) return;
  static uint32_t ours = 0;  // kept for good: a second sound system (after a shutdown) uses it again
  if (!ours) ours = REX_KERNEL_MEMORY()->SystemHeapAlloc(kOurs, 128);
  if (!ours) {
    REXLOG_WARN("[sndqueue] no memory, the game's queue of {} bytes stays", size);
    return;
  }
  g_old_size = size;
  REXLOG_INFO("[sndqueue] sound commands: {} bytes at {:08X} instead of {} at {:08X}", kOurs, ours, size, Get(base, snd + kQueue));
  Set(base, snd + kQueue, ours);
  Set(base, snd + kSize, kOurs);
}

REX_EXTERN(__imp__sub_82F148B8);  // the mixer's turn (r3 object): runs the commands
REX_EXTERN(sub_82F148B8) {
  static uint32_t said = 0;
  const uint32_t snd = ctx.r3.u32;
  __imp__sub_82F148B8(ctx, base);
  const uint32_t most = Get(base, snd + kMost);
  if (g_old_size && most > g_old_size && most > said + 0x8000) {
    said = most;
    REXLOG_WARN("[sndqueue] {} bytes of commands waited for the mixer (the game's own queue: {})", most, g_old_size);
  }
}
