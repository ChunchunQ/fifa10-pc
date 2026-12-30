# Post-codegen fix (14 Dec 2026, UEFA Champions League 2006-2007): ReXGlue's vpkd3d128 FLOAT16 pack writes the half of element x
# into the high 16 bits of the same register's word x, then ORs in the sign bit read back from that word. When the
# destination is also the source (vpkd3d128 v0,v0,...) the sign is already gone: every packed x lost its sign.
# The game packs bone quaternions/translations one float at a time this way (pose stream encoder sub_826D37D0), so
# the render skeleton got |q| -> T-rex arms. Fix: OR the sign into the same expression, read before the store.
$ErrorActionPreference = "Stop"
$dirs = "default", "fifadllzf" | ForEach-Object { Join-Path $PSScriptRoot "..\..\generated\$_" }   # FIFA 10: two program files
$re = [regex]'(ctx\.(v\d+)\.u16\[(\d)\]) = ([^\r\n]*);(\r?\n)\s*\1 \|= (\(\(ctx\.\2\.u32\[\d\]&0x80000000\)>>16\));'
$total = 0
foreach ($f in Get-ChildItem $dirs -Filter "*_recomp.*.cpp") {
  $s = [IO.File]::ReadAllText($f.FullName)
  if (-not $s.Contains("vpkd3d128")) { continue }
  $n = $re.Matches($s).Count
  if ($n -eq 0) { continue }
  $s = $re.Replace($s, '$1 = ($4) | $6;')
  [IO.File]::WriteAllText($f.FullName, $s)
  $total += $n
}
Write-Host "fix_vpkd3d: $total float16 sign stores fixed"

# [launchertable] FIFA 10 has two programs: default.xex (0x82000000-0x82230000) and fifadllzf.xex from 0x82300000. The SDK puts a
# program's function table right behind its image (0x82230000 + 2.2 MB for the launcher): on top of the game. The launcher's
# table goes to the empty 0x80010000 instead: here for its generated code, (kLauncherTable, fifa10_app.h) for the runtime.
$pch = Join-Path $PSScriptRoot "..\..\generated\default\fifa10_pch.h"
$s = [IO.File]::ReadAllText($pch)
$t = $s.Replace("(x + REX_IMAGE_BASE + REX_IMAGE_SIZE + (u64(", "(x + 0x80010000ull + (u64(")
if ($t -ne $s) { [IO.File]::WriteAllText($pch, $t); Write-Host "fix: launcher function table at 0x80010000" }
if (-not $t.Contains("(x + 0x80010000ull + (u64(")) { throw "fifa10_pch.h: REX_LOOKUP_FUNC not found (SDK template changed?)" }
