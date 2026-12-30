// Start-up order fixes in the game's own program. Part of fifa10_fifadllzf.dll.
#include <rex/logging.h>
#include <rex/ppc.h>
#include <rex/ppc/function.h>

#include <atomic>

// [fenull] The front end's update calls sub_82A4F768 from its first step on. That function reads *(front end + 0x11158) before it looks at
// its own state, but the front end object ([0x83A31A38] + 0x64) is only made a few steps later, by the same update (sub_82A35528). The
// value is not used before that. A guest read of 0x11158 ends the program here: let this one read see a zero.
REX_EXTERN(__imp__sub_829E80D8);
REX_EXTERN(sub_829E80D8) {  // game object -> front end
  const uint32_t game = ctx.r3.u32, caller = uint32_t(ctx.lr);
  __imp__sub_829E80D8(ctx, base);
  if (ctx.r3.u32 || caller != 0x82A4F780u || !game) return;
  static std::atomic<bool> logged{false};
  if (!logged.exchange(true)) REXLOG_INFO("[fenull] front end asked for before it exists: reads zero");
  ctx.r3.u64 = game + 0x64 - 0x11158;  // the pointer itself, which is zero now
}
