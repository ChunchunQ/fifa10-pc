// [disccode] Every country's disc has the same Title ID, but this program is made from the European disc's (En / Nl / Sv / No / Da). Another disc's
// program can crash on the first screen: the code in memory is compared with ours before it starts. Only told (in the log), never refused:
// a disc with the same code, or nearly, may well play. Part of fifa10_fifadllzf.dll (the game's program).
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>

#include <rex/logging.h>
#include <rex/ppc.h>
#include <rex/ppc/function.h>
#include <rex/system/kernel_state.h>
#include <rex/system/xmemory.h>

REX_EXTERN(__imp__xstart);
REX_EXTERN(xstart) {
  constexpr uint32_t kCode = 0x82660000u, kSize = 0x1280000u, kPart = 0x100000u;   // .text of fifadllzf.xex
  constexpr uint64_t kOurs = 0x447b3c7b0b72fdacull;
  static bool once = false;
  if (!once) {
    once = true;
    uint64_t all = 0xCBF29CE484222325ull;
    std::string parts;
    for (uint32_t at = 0; at < kSize; at += kPart) {
      const uint8_t* p = REX_KERNEL_MEMORY()->TranslateVirtual<const uint8_t*>(kCode + at);
      uint64_t h = 0xCBF29CE484222325ull;
      for (uint32_t i = 0, n = std::min(kPart, kSize - at); i + 8 <= n; i += 8) {
        uint64_t v;
        std::memcpy(&v, p + i, 8);
        h = (h ^ v) * 0xFF51AFD7ED558CCDull;
        h ^= h >> 32;
      }
      all = (all ^ h) * 0xFF51AFD7ED558CCDull;
      char t[12];
      std::snprintf(t, sizeof t, " %04x", unsigned(h & 0xFFFF));
      parts += t;
    }
    const bool same = all == kOurs;
    REXLOG_INFO("[disccode] game code {:016x}: {} (parts:{})", all, same ? "the European disc's" : "ANOTHER DISC'S", parts);
  }
  __imp__xstart(ctx, base);
}
