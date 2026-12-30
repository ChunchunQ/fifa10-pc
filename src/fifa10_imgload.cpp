// [imgload] A menu file (screen, flag, picture) that cannot be opened. EA's loading thread (sub_8372D168) opens the file
// (sub_8372ADE0: name at +12, handle to +536) and reads its size at once (sub_8372B6E0 -> sub_8271E188, handle + 16) without asking whether there is a handle: harmless
// on a console, where a file of the disc always opens. Here: open again a few times (a drive that is asleep, a scanner holding the file), then tell the picture's owner
// "no picture", the answer EA's own code gives for a bad one (sub_8372B768: listener +540, slot 3, r4 = 0, r5 = -1; then the request is thrown away), and go on.
// Part of fifa10_fifadllzf.dll.
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <thread>

#include <rex/logging.h>
#include <rex/ppc.h>
#include <rex/ppc/function.h>

namespace {
struct NoPicture {};
thread_local int t_depth = 0;
uint32_t Load(uint8_t* base, uint32_t a) { return __builtin_bswap32(*reinterpret_cast<volatile uint32_t*>(base + a)); }
const char* Name(uint8_t* base, uint32_t request) {
  const uint32_t p = Load(base, request + 12);
  return p >= 0x10000 ? reinterpret_cast<const char*>(base + p + (p >= 0xE0000000u ? 0x1000u : 0u)) : "?";
}
}  // namespace

REX_EXTERN(sub_829FC268);
REX_EXTERN(__imp__sub_8372ADE0);
REX_EXTERN(sub_8372ADE0) {
  const uint32_t request = ctx.r3.u32;
  for (int i = 0; i < 5; ++i) {
    ctx.r3.u64 = request;
    __imp__sub_8372ADE0(ctx, base);
    if (Load(base, request + 536)) {
      if (i) REXLOG_INFO("[imgload] {} opened at try {}", Name(base, request), i + 1);
      return;
    }
    if (t_depth) std::this_thread::sleep_for(std::chrono::milliseconds(20 << i));
  }
  REXLOG_WARN("[imgload] {} cannot be opened (state {}): the menu goes on without it", Name(base, request), int32_t(Load(base, request + 532)));
  if (t_depth) throw NoPicture{};
}

REX_EXTERN(__imp__sub_8372CF68);
REX_EXTERN(sub_8372CF68) {
  const uint32_t request = ctx.r3.u32;
  const PPCContext before = ctx;
  ++t_depth;
  try {
    __imp__sub_8372CF68(ctx, base);
    --t_depth;
    return;
  } catch (const NoPicture&) {
    --t_depth;
  }
  ctx = before;   // the stack and the kept registers as at the call
  ctx.r1.u64 = ctx.r1.u32 - 0x100u;
  const uint32_t owner = Load(base, request + 540);
  if (owner) {
    ctx.r3.u64 = owner;
    ctx.r4.u64 = 0;
    ctx.r5.s64 = -1;
    REX_CALL_INDIRECT_FUNC(Load(base, Load(base, owner) + 12));
  }
  ctx.r3.u64 = request;
  ctx.r4.u64 = 0;
  sub_829FC268(ctx, base);
  ctx = before;
  ctx.r3.u64 = 0;
}
