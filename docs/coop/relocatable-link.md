# Relocatable link (step 1 of the RAM plan)

Goal: the mod build no longer has to keep every object at its retail address, so
code can grow or shrink with no per-file budget. Build: `./build.sh` (full) or
`COOP_VARIANT=1 ./build.sh` (reuses `build/linkcache/` from the last full build,
~35-60 s instead of ~120-170 s; use it when only mods/ changed).

## What `tools/fast_mod_build.py` does when `COOP_RELOC=1` (default)

1. Padded link (`full_padded_link`): the old retail-address link, kept as the
   reference layout. Its `arm9.lcf` and xMAP are cached in `build/linkcache/`.
2. Relative pins (`tools/relative_pins.py`): the ~2900 `name = 0x...;`
   absolute labels become `name = . - 0xN;` after the object that holds them.
   Offsets come from a marker link (`__pinend_i`), so the result is byte-identical
   to retail before anything moves. The `. = 0x...` paddings: dropped after mod
   objects, kept as `. = . + size` where they reserve real memory (or hold a pin).
3. Relocatable link of that lcf.
4. Uniform overlay shift (`uniform_overlay_shift`): every overlay gets
   `ORIGIN = retail base + D` (D = how far OV000 moved). Needed because main
   holds pointers to addresses that several overlays share
   (`module:overlays(6,91)`, e.g. `ACTOR_SPAWN_TABLE`). One value is only right
   for all candidates if they all moved by the same amount. The build stops if an
   overlay that grew would overlap the next one.
5. Boot words (`fix_boot_words`), patched after the link because they are
   raw numbers rather than relocations: SDK module params (autoload list, BSS),
   arena-lo literals in `OS_GetInitArenaLo`/`FS_LoadOverlay` (= max overlay BSS
   end), the static-initializer table in `__call_static_initializers`, and
   `overlay_signatures`.

## Config fixes found on the way

- `module:none` → `module:itcm` for the 11 `bl` calls to ITCM (`0x01ffxxxx`)
  in `config/arm9/relocs.txt`, `ov002`, `ov074`.
- False relocations: `from:0x0207c834` / `from:0x0207c888` (`to:0x02083620`)
  sit inside the SPA particle file embedded in main `.rodata`
  (`data_02075f14`). They are texture bytes that happen to look like an address.
  Relocating them corrupted the texture and crashed `SPLManager_LoadResources`
  in the title menu, with a crash that depended on how far `.rodata` moved.
  Removed.
- Hard-coded addresses in `mods/` replaced by symbols (`gCurrentSublevel`,
  vtables `_ZTV...`, `OV075_TEXT_START/BSS_END`, `OAM::MM_CAP_ICONS`...).

## Tools

| Tool | Use |
|---|---|
| `tools/raw_pointers.py` | words equal to a moved symbol's old address left unchanged; `range_scan()` also catches mid-object pointers (noisy: tables of values) |
| `tools/ov_raw_scan.py` | same, per unmodded overlay, excluding addresses that have a reloc |
| `tools/rsp.py` | tiny GDB remote client for melonDS (`GDB=true tools/melonbox.sh start`; JIT is turned off automatically). Break on the data-abort vector `Z0,ffff0010` to read registers at a crash |
| `tools/melonbox.sh` | a muted pair of melonDS instances for scripted tests; `BOXN=90..97` gives parallel pairs on their own Xvfb |
| `tools/parpair.sh WAIT rom...` | one pair per ROM in parallel, Host/Join flow, OK/CRASH/HANG |
| `tools/sweep.sh N rom` | 15-level heap sweep (ROM built with `COOP_SWEEP 1` in `include/coop.h`) |
| `tools/multistream.py` | http://127.0.0.1:8099/ grid of all live test displays |
| `tools/melontoml.py` | section-aware edits of a melonDS.toml (never use a global sed, it hits every `Enabled` key) |
| `COOP_RELOC_GAP="obj.o(.sec)=0xN"` | debug: insert N bytes after a contribution to bisect layout bugs |

## Pitfalls

- melonDS's GDB stub writes "[GDB] receiving" to the log non-stop: a log reached
  2.9 GB. Keep GDB off unless needed.
- Don't use `pkill -f` with a pattern that also appears in your own command line.
