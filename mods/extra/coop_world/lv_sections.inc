/* coop_world.cpp's part: every level package's section, declared once here, ahead of every package
   (CORE-API.md §10, HOOKS.md wps-lv). A package writes only "#pragma section coop_lvNN begin" and
   "... end" around its code; it never declares a section itself, so two packages in one level cannot
   declare it two ways. NN is the level's SUBLEVEL_* on two digits; fast_mod_build puts .coop_lvNN and
   .coop_lvNN_bss in that level's overlay. A section no package uses costs nothing (no byte, no lcf
   line). */
#pragma define_section coop_lv00 ".coop_lv00" ".coop_lv00_bss" RWX
#pragma define_section coop_lv01 ".coop_lv01" ".coop_lv01_bss" RWX
#pragma define_section coop_lv02 ".coop_lv02" ".coop_lv02_bss" RWX
#pragma define_section coop_lv03 ".coop_lv03" ".coop_lv03_bss" RWX
#pragma define_section coop_lv04 ".coop_lv04" ".coop_lv04_bss" RWX
#pragma define_section coop_lv05 ".coop_lv05" ".coop_lv05_bss" RWX
#pragma define_section coop_lv06 ".coop_lv06" ".coop_lv06_bss" RWX
#pragma define_section coop_lv07 ".coop_lv07" ".coop_lv07_bss" RWX
#pragma define_section coop_lv08 ".coop_lv08" ".coop_lv08_bss" RWX
#pragma define_section coop_lv09 ".coop_lv09" ".coop_lv09_bss" RWX
#pragma define_section coop_lv10 ".coop_lv10" ".coop_lv10_bss" RWX
#pragma define_section coop_lv11 ".coop_lv11" ".coop_lv11_bss" RWX
#pragma define_section coop_lv12 ".coop_lv12" ".coop_lv12_bss" RWX
#pragma define_section coop_lv13 ".coop_lv13" ".coop_lv13_bss" RWX
#pragma define_section coop_lv14 ".coop_lv14" ".coop_lv14_bss" RWX
#pragma define_section coop_lv15 ".coop_lv15" ".coop_lv15_bss" RWX
#pragma define_section coop_lv16 ".coop_lv16" ".coop_lv16_bss" RWX
#pragma define_section coop_lv17 ".coop_lv17" ".coop_lv17_bss" RWX
#pragma define_section coop_lv18 ".coop_lv18" ".coop_lv18_bss" RWX
#pragma define_section coop_lv19 ".coop_lv19" ".coop_lv19_bss" RWX
#pragma define_section coop_lv20 ".coop_lv20" ".coop_lv20_bss" RWX
#pragma define_section coop_lv21 ".coop_lv21" ".coop_lv21_bss" RWX
#pragma define_section coop_lv22 ".coop_lv22" ".coop_lv22_bss" RWX
#pragma define_section coop_lv23 ".coop_lv23" ".coop_lv23_bss" RWX
#pragma define_section coop_lv24 ".coop_lv24" ".coop_lv24_bss" RWX
#pragma define_section coop_lv25 ".coop_lv25" ".coop_lv25_bss" RWX
#pragma define_section coop_lv26 ".coop_lv26" ".coop_lv26_bss" RWX
#pragma define_section coop_lv27 ".coop_lv27" ".coop_lv27_bss" RWX
#pragma define_section coop_lv28 ".coop_lv28" ".coop_lv28_bss" RWX
#pragma define_section coop_lv29 ".coop_lv29" ".coop_lv29_bss" RWX
#pragma define_section coop_lv30 ".coop_lv30" ".coop_lv30_bss" RWX
#pragma define_section coop_lv31 ".coop_lv31" ".coop_lv31_bss" RWX
#pragma define_section coop_lv32 ".coop_lv32" ".coop_lv32_bss" RWX
#pragma define_section coop_lv33 ".coop_lv33" ".coop_lv33_bss" RWX
#pragma define_section coop_lv34 ".coop_lv34" ".coop_lv34_bss" RWX
#pragma define_section coop_lv35 ".coop_lv35" ".coop_lv35_bss" RWX
#pragma define_section coop_lv36 ".coop_lv36" ".coop_lv36_bss" RWX
#pragma define_section coop_lv37 ".coop_lv37" ".coop_lv37_bss" RWX
#pragma define_section coop_lv38 ".coop_lv38" ".coop_lv38_bss" RWX
#pragma define_section coop_lv39 ".coop_lv39" ".coop_lv39_bss" RWX
#pragma define_section coop_lv40 ".coop_lv40" ".coop_lv40_bss" RWX
#pragma define_section coop_lv41 ".coop_lv41" ".coop_lv41_bss" RWX
#pragma define_section coop_lv42 ".coop_lv42" ".coop_lv42_bss" RWX
#pragma define_section coop_lv43 ".coop_lv43" ".coop_lv43_bss" RWX
#pragma define_section coop_lv44 ".coop_lv44" ".coop_lv44_bss" RWX
#pragma define_section coop_lv45 ".coop_lv45" ".coop_lv45_bss" RWX
#pragma define_section coop_lv46 ".coop_lv46" ".coop_lv46_bss" RWX
#pragma define_section coop_lv47 ".coop_lv47" ".coop_lv47_bss" RWX
#pragma define_section coop_lv48 ".coop_lv48" ".coop_lv48_bss" RWX
#pragma define_section coop_lv49 ".coop_lv49" ".coop_lv49_bss" RWX
#pragma define_section coop_lv50 ".coop_lv50" ".coop_lv50_bss" RWX
#pragma define_section coop_lv51 ".coop_lv51" ".coop_lv51_bss" RWX
