# Fixes once behind a switch

Each of these fixes was first built behind a `COOP_FIX_*` switch in include/coop.h (1: the fix, 0: the version before), for A/B runs in the lab. All of them shipped on. The v1.3.6 cleanup removed the switches and the code of the old behaviour. The notes below are the switches' own, so that the code's references to them can still be followed.

## SPINY (since v1.3.3)

The Spinies a Lakitu threw (TOGEZO 0x104) go with the world to a player who comes later, made there as the rolling rocks are (coop_native.cpp coop_transfer_make_kind); 0: as v1.3.2 (none there).

## SNDOBJ (since v1.3.3)

The music cue objects (SOUND_OBJ 0x167) are out of the state fingerprint (coop_spawn.cpp coop_spawn_own_view); 0: in it, as v1.3.2.

## TPSYNC (since v1.3.3)

Every player's teleport request (warp_player, is_player_warping, clear_player_warp) is kept per slot in a session, so the other player's copy teleports on its own at the owner's frame (coop_two.cpp); 0: our player's only, as v1.3.2 (the copy follows its truths late, a COOP 20 at every pad).

## DOORMSG (since v1.3.3)

A door or star gate that is showing our player its message ("N stars", "only Mario", "no key") still lets the others' players through as on their consoles, where it is waiting (coop_native.cpp coop_door_step, coop_door.cpp coop_gate_step); 0: as v1.3.2 (it served our player alone till the message's music faded: the others' unlock or opening ran on their consoles only, a COOP 20 and an unlock star on one).

## WXDEAD (since v1.3.3)

The join transfer packs only objects still in the actor list (coop_native.cpp coop_transfer_fill_data, coop_transfer_fill_late): a rolling rock that fell between two chunks keeps its heap block's 'UD' and its number, and its destroyed image (its collider's vtable reset to dCc_c's) went onto the live rock of its rank on the other consoles, whose next collision pass called a pure virtual (L13 4P, a crash); 0: as v1.3.2.

## SANBOKILL (since v1.3.3)

A Pokey's body part the co-op removes (the join transfer's gone rows, the gone-table share: coop_native.cpp coop_sync_kill) leaves its chain first, as retail's knock-offs do (unlink_segment): its head's next pointer went on to its freed block, and the head's end (on_pending_destroy, the level left) poofed whatever lay there (Shifting Sand Land 4P, warp sweep L4 #11: a crash on the consoles that had parts to remove); 0: as v1.3.2.

## EATNOCTL (since v1.3.3)

A Yoshi's tongue does not swallow a player that is in a cutscene or out of its own control (a key or star dance, a message, a door, a warp, a cannon, a death: coop_native.cpp coop_eat_refused). Swallowed in the key's dance, the dance's camera and freeze never ended and both players stayed stuck (issue #19); 0: as v1.3.2.

## TALKER (since v1.3.3)

A message an actor opens on a player who is not in a talk with it, while another player is frozen in a talk with it waiting for that box (st_talk step 0 or 3), goes to that player (coop_talk.cpp coop_show_message). The key Boo of the Luigi boss level (daTrs_c) starts its intro talk with the player nearest when it begins and opens its box on the player nearest when it speaks: another player come nearer got the box, the talker stayed frozen for good and the fight never began (issue #23); 0: as v1.3.2.

## YOSHIMSG (since v1.3.3)

The key Boo's two Yoshi messages (222, 226) are empty in every bank (Yoshi cannot reach it alone): Mario's (219, 223) are shown (coop_talk.cpp coop_show_message, issue #23); 0: as v1.3.2 (a blank box).

## MIRLUIGI (since v1.3.3)

The mirror's Luigi (LUIGI 0xc3, daLuigi_c) is out of the state fingerprint (coop_spawn.cpp coop_spawn_level_view): it mirrors each console's own player, a COOP 20 and a repair every 150 frames in the Luigi boss level (issue #23); 0: in it, as v1.3.2.

## WATERH (since v1.3.3)

Each player has its own water height (g_water_height, the surface its last probe found), put in place for its own update only (coop_native.cpp coop_water_height_in / coop_water_height_out). It was one value for all: in Jolly Roger Bay the cave's water (its surface at -2947) found by one player took every other player swimming in the bay out of the water (st_swim -> st_fall), to walk on the sea floor for good, and at the first frame on one console only (the players' update order: a COOP 20) (issue #22); 0: as v1.3.2.

## PLANSTAR (since v1.3.3)

In a course where no session runs yet, the host's plan (coop_native.cpp coop_sync_plan_make) groups the consoles free to meet on the star most of them play, not the lowest aid's: one console on another star (its star select, or a lab warp after a death) kept the three others of the same star from ever meeting there (each waited on the plan, log 169 why 2); 0: as v1.3.2.

## INVTIMER (since v1.3.3)

A player's truth carries its invincibility after a hit (m_invincible_timer, 36 frames at most, 6 bits in CoopLinkStepOwn.mouth, the mouth's timer in the 9 below), and the corrections take it onto its copy (coop_native.cpp coop_sync_fix): a newcomer's copy came with 0, so a Skeeter (MENBO 0xe6) that hit the player again inside the 36 frames hurt and pushed it on the newcomer alone, Wet-Dry World 4P, a COOP 20; 0: as v1.3.2 (the copy's own).

## HOSTLOAD (since v1.3.4)

4 players, the host out of our session (it left it, or never was in it): its silence is a load (its castle after Exit Course, a level), and the guests' session holds through it, COOP_HOST_LOAD_VB link ticks (about vblanks), instead of 30. At 30 the guests ended their session (log 247), each played on alone, and the session they formed again went out of step in 3 runs of 5 (Exit Course by the host, the host back in the level); 0: as v1.3.3. (A host in our session that goes silent is off or out of range: 30, as before.)

## FLOWER (since v1.3.4)

The mirror room's Power Flowers (castle, upper floor) are Luigi's only, as in the retail game, where they are made for Luigi alone: another character's touch is dropped (coop_native.cpp coop_flower_gate). Mario's balloon there froze both consoles (issue #24); 0: as v1.3.3.

## WXSPLIT (since v1.3.3)

A world transfer's tables that fit in no heap whole come in two blocks, the chunk buffers and the index tables, each in the first heap with room (the ARM7 arena's, the actors', the root) (coop_native.cpp coop_transfer_index): 4-player Rainbow Ride, the root full, the arena's biggest block 30224 bytes for the host's 30228 (log 178), and the others met without it; 0: as v1.3.2 (one block or none).

## FLPUZZLE (since v1.3.3)

The world transfer copies a Lethal Lava Land puzzle piece's script step, timer, state and kind as plain values (coop_native.cpp coop_transfer_kind): the timer, state and kind share a word, and the piece of kind 6 (death id 40) has 0x0601tttt there, a VRAM-looking word kept as it was on the newcomer (the piece slid 5 frames off the others') or written 0 (its kind then 0); 0: as v1.3.2.

## TRSPOSE (since v1.3.3)

A Boo's (daTrs_c, TERESA and BOSS_TERESA) model pose is made before its update, from its animation frame, whenever its render would make it (coop_native.cpp coop_trs_pose): update_clsn_offset reads the root bone's matrix that only dExtAnmModel_c::render writes, so its body's collision offset (m_clsn_off, the hit box at full opacity, m_cap_pos) came from the last frame THIS console drew it, each console's camera its own: the courtyard's Boos 1 or 2 units apart in height, 2-3 4P runs in 5 a COOP 20 (lab act-watch, offsets 0x534-0x53c and 0x568); 0: as v1.3.2.
