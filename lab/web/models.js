// Coop Lab: the game's own models, animated (characters, actors, skyboxes).
// Decoding is in levelcore.wasm (wasm/src/model.rs): BMD with its bones,
// BCA baked into per-frame bone matrices. Everything is in GAME UNITS
// (mPos / 4096), Y up, facing +Z at angle 0; the caller applies the actor's
// angle as rotation.y = ry / 65536 * 2π and its position.
//
//   await initModels(rom)                       once (shares level.js's wasm core and ROM copy)
//   createCharacter(ch, {aid, metal, cap, vanish})  ch 0 Mario 1 Luigi 2 Wario 3 Yoshi (vanish: Luigi's dithered vanish-cap textures)
//       -> { object, setPose(bcaFileId, frame), dispose(), bones }
//          bcaFileId: the game's file id of the body BCA (FAT id < 0x8000,
//          archived 0x8000+), 65535 / null = rest pose. Cheap: one copy of
//          the baked matrices (baked once per model x animation).
//   createActor(actorID, {stage}?) -> { object, setFrame?(f), tick?(dt), frames } | null
//   actorName(actorID)            -> "Goomba (daKrb_c)"
//   actorKind(actorID)            -> 'model' | 'player' | 'invisible' | 'unknown'
//   createSkybox(levelId, stageName) -> THREE.Object3D | null (follows the camera by itself)
//   fileId(path), filePath(id), AID_COLORS, listActors()
import * as THREE from 'three';
import { coreFor, STAGE_OF_LEVEL, SKY_OF_LEVEL } from './level.js';

// actorID -> [profile, class, [bmd paths], idle bca path | null, scale, place?]
// (generated from the decomp's profile registry + each class's ASSET_* file ids, then hand-checked)
// scale: a number or [x, y, z] (the VecFx32 the class's Render passes; it scales about the
// model origin, after the offsets below). place (each class's model-matrix code):
//   y: model drawn this many units above mPos   off: [x, y, z] in the actor's yawed frame
//   ry: extra yaw (65536 = a turn)   noYaw: the matrix ignores mAngle.y
//   faceCam: the matrix takes the camera's yaw (daTree_c)
//   parts: per bmd {y, ry, s} (s multiplies scale)
//   byParam: p1 -> [bmds] (param1, dActor_c +0x08, when the caller passes it)
//   still: the bca's frame shown, never played (the closed door: door_open.bca's frame 0)
//   bonesOf0: every bmd drawn with the first one's bone transforms (a door's plate)
//   mscale: Render(&mScale) -> r.mscale, r.setScale(mScale / 4096) replaces scale (parts' s still apply)
// daDoor_c: param1 (already >> 16) -> door + its plate (d_a_door.cpp)
const DOOR_VARIANTS = (() => {
  const d = n => `data/normal_obj/door/${n}.bmd`, d0 = d('obj_door0');
  const plate = ['', 'obj_door0_star', 'obj_door0_star1', 'obj_door0_star1', 'obj_door0_star3', 'obj_door0_star3', 'obj_door0_star10',
    ...Array(7).fill('obj_door0_keyhole')];
  const v = plate.map(p => p ? [d0, d(p)] : [d0]);
  return [...v, ...['obj_door1', 'obj_door2_boro', 'obj_door3_tetsu', 'obj_door4_yami', 'obj_door5_horror'].map(n => [d(n)])];
})();
const ACTORS = {
  0: ["BOOT","dScBoot_c"],
  1: ["DSMT","dScDSMT_c"],
  2: ["TITLE","dScTitle_c"],
  3: ["STAGE","dScStage_c"],
  4: ["STAR_SELECT","dScStarSel_c"],
  5: ["MINIGAME","dScMiniGm_c"],
  6: ["ENTRY","dScEntry_c"],
  7: ["RESULT","dScEntry_c"],
  8: ["GAME_OVER","dScGameOver_c"],
  9: ["YOSHI_EGG","daYegg_c",["data/player/yoshi_egg.bmd"],null,1,{y:20}],
  10: ["BC_SWITCH","daObjBC_Switch_c",["data/normal_obj/b_coin_switch/b_coin_switch.bmd"],null,1],
  11: ["HANSWITCH","daObjSwitch_c",["data/normal_obj/obj_box_switch/obj_box_switch.bmd"],null,1],
  12: ["STAR_SWITCH","daObjSwitch_c",["data/normal_obj/obj_star_switch/obj_star_switch.bmd"],null,1],
  13: ["TREASURE_BOX","daObjTbox_c",["data/normal_obj/t_box/t_box.bmd"],null,1],
  14: ["CANNON_SHUTTER","daObjCannonShutter_c",["data/normal_obj/obj_cannon_shutter/cannon_shutter.bmd"],null,1],
  15: ["BLOCK_L","daObjBlockL_c",["data/normal_obj/obj_block/broken_block_l.bmd"],null,1],
  16: ["DP_BLOCK_L","daObjBlockL_c",["data/normal_obj/obj_block/broken_block_l.bmd"],null,1.5],
  17: ["BLOCK_LL","daObjBlockL_c",["data/normal_obj/obj_block/broken_block_ll.bmd"],null,1],
  18: ["ICE_BLOCK_LL","daObjIceBlock_c",["data/normal_obj/obj_block/ice_block_ll.bmd"],null,1],
  19: ["SW_BLOCK_L","daObjBlockL_c",["data/normal_obj/obj_block/broken_block_l.bmd"],null,1],
  20: ["HATENA_BLOCK","daObjHatenaBlock_c",["data/normal_obj/obj_hatena_box/hatena_box.bmd"],null,1],
  21: ["ITEM_BLOCK","daObjHatenaBlock_c",["data/normal_obj/obj_hatena_box/hatena_box.bmd"],null,1,{mscale:1}],
  22: ["VS_ITEM_BLOCK","daObjHatenaBlock_c",["data/normal_obj/obj_hatena_box/hatena_box.bmd"],null,1,{mscale:1}],
  23: ["CAP_BLOCK_M","daObjHatenaBlock_c",["data/normal_obj/obj_hatena_box/obj_cap_box_m.bmd"],null,1,{mscale:1}],
  24: ["CAP_BLOCK_W","daObjHatenaBlock_c",["data/normal_obj/obj_hatena_box/obj_cap_box_w.bmd"],null,1,{mscale:1}],
  25: ["CAP_BLOCK_L","daObjHatenaBlock_c",["data/normal_obj/obj_hatena_box/obj_cap_box_l.bmd"],null,1,{mscale:1}],
  26: ["HATENA_SWITCH","daObjHatenaSwitch_c",["data/normal_obj/obj_hatena_switch/hatena_switch.bmd"],null,1],
  27: ["PILE","daObjPile_c",["data/normal_obj/obj_pile/pile.bmd"],null,1],
  28: ["SEESAW","daObjSeesaw_c",["data/normal_obj/obj_seesaw/obj_seesaw.bmd"],null,1],
  29: ["UPDOWN_LIFT","daObjRotateUpdownLift_c",["data/normal_obj/obj_updnlift/obj_updnlift.bmd"],null,1],
  30: ["HS_UPDOWN_LIFT","daObjRotateUpdownLift_c",["data/special_obj/hs_updown_lift/hs_updown_lift.bmd"],null,1],
  31: ["PATH_LIFT","daObjPathLift_c",["data/normal_obj/obj_pathlift/obj_pathlift.bmd"],null,1],
  32: ["UDLIFT_TERESA","daUdlift_c",["data/special_obj/th_lift/th_lift.bmd"],null,1],
  33: ["UDLIFT","daUdlift_c",["data/special_obj/cv_ud_lift/cv_ud_lift.bmd"],null,1],
  34: ["C0_SWITCH","daObjC0_Switch_c",["data/special_obj/c0_switch/c0_switch.bmd"],null,1],
  35: ["C0_WATER","daObjC0Water_c",["data/special_obj/c0_water/c0_water.bmd"],null,1],
  36: ["C1_TRAP","daObjC1_Trap_c",["data/special_obj/c1_trap/c1_trap.bmd"],null,1],
  37: ["C1_HIKARI","daObjC1Hikari_c",["data/special_obj/c1_hikari/c1_hikari.bmd"],null,1],
  38: ["C1_PEACH","daObjC1Peach_c",["data/special_obj/c1_peach/c1_peach.bmd"],null,1],
  39: ["BOMB_SEESAW","daObjSeesaw_c",["data/special_obj/b_si_so/b_si_so.bmd"],null,1],
  40: ["SWITCHDOOR","daObjBSwdoor_c",["data/special_obj/b_ana_shutter/b_ana_shutter.bmd"],null,1],
  41: ["WANWAN_SHUTTER","daObjWanwanShutter_c",["data/special_obj/b_wan_shutter/b_wan_shutter.bmd"],null,1],
  42: ["BK_BILLBOARD","daObjBkBillboard_c",["data/special_obj/bk_billbord/bk_billbord.bmd"],null,1],
  43: ["BK_KILLER_DAI","daObjBkKillerdai_c",["data/special_obj/bk_killer_dai/bk_killer_dai.bmd"],null,1],
  44: ["BK_BOTAOSI","daObjBk_Botaosi_c",["data/special_obj/bk_botaosi/bk_botaosi.bmd"],null,1],
  45: ["BK_DOWN_B","daObjBk_Fall_Block_c",["data/special_obj/bk_down_b/bk_down_b.bmd"],null,1],
  46: ["BK_FUTA","daObjBlockL_c",["data/special_obj/bk_futa/bk_futa.bmd"],null,1],
  47: ["BK_KABE01","daObjBk_Kabe_c",["data/special_obj/bk_kabe01/bk_kabe01.bmd"],null,1],
  48: ["BK_KABE00","daObjBk_Kabe_c",["data/special_obj/bk_kabe00/bk_kabe00.bmd"],null,1],
  49: ["BK_TOWER","daObjSimpleBg_c",["data/special_obj/bk_tower/bk_tower.bmd"],null,1],
  50: ["BK_UKISIMA","daObjBk_Ukisima_c",["data/special_obj/bk_ukisima/bk_ukisima.bmd"],null,1],
  51: ["BK_ROTEBAR","daObjBk_Rotebar_c",["data/special_obj/bk_rotebar/bk_rotebar.bmd"],null,1],
  52: ["BK_LIFT01","daObjBk_Lift_c",["data/special_obj/bk_lift01/bk_lift01.bmd"],null,1],
  53: ["BK_DOSSUNBAR_L","daObjBk_Dossunbar_c",["data/special_obj/bk_dossunbar_l/bk_dossunbar_l.bmd"],null,1],
  54: ["BK_DOSSUNBAR_S","daObjBk_Dossunbar_c",["data/special_obj/bk_dossunbar_s/bk_dossunbar_s.bmd"],null,1],
  55: ["BK_TRANSBAR","daObjSimpleLift_c",["data/special_obj/bk_transbar/bk_transbar.bmd"],null,1],
  56: ["KI_FUNE","daObjKi_Fune_c",["data/special_obj/ki_fune/ki_fune_down_a.bmd"],null,1],
  57: ["KI_FUNE_UP","daObjKi_Fune_c",["data/special_obj/ki_fune/ki_fune_up.bmd"],null,1],
  58: ["KI_HASIRA","daObjKi_Hasira_c",["data/special_obj/ki_hasira/ki_hasira.bmd"],null,1],
  59: ["KI_HASIRA_DAI","daObjSimpleBg_c",["data/special_obj/ki_hasira/ki_hasira_dai.bmd"],null,1],
  60: ["KI_ITA","daObjKi_Ita_c",["data/special_obj/ki_ita/ki_ita.bmd"],null,1],
  61: ["KI_IWA","daObjSimpleBg_c",["data/special_obj/ki_iwa/ki_iwa.bmd"],null,1],
  62: ["KS_MIZU","daObjKsWater_c",["data/special_obj/ks_mizu/ks_mizu.bmd"],null,1],
  63: ["SM_LIFT","daObjSm_Lift_c",["data/special_obj/sm_lift/sm_lift.bmd"],null,1,{ry:0x4000}],
  64: ["CASKET","daObjCasket_c",["data/special_obj/casket/casket.bmd"],null,1],
  65: ["KAIDAN","daTrsTrap_c",["data/special_obj/th_kaidan/th_kaidan.bmd"],null,1],
  66: ["TH_DOWN_B","daObjTh_Fall_Block_c",["data/special_obj/th_down_b/th_down_b.bmd"],null,1],
  67: ["CV_SHUTTER","daObjCvShutter_c",["data/special_obj/cv_shutter/cv_shutter.bmd"],null,1],
  68: ["CV_NEWS_LIFT","daObjCvNewsLift_c",["data/special_obj/cv_news_lift/cv_news_lift.bmd"],null,1],
  69: ["FL_AMILIFT","daObjFl_Amilift_c",["data/special_obj/fl_amilift/fl_amilift.bmd"],null,1],
  70: ["FL_MARUTA","daObjFlMaruta_c",["data/special_obj/fl_log/fl_log.bmd"],null,1],
  71: ["FL_RING","daObjFl_Ring_c",["data/special_obj/fl_ring/fl_ring.bmd"],null,1],
  72: ["FL_GURA","daObjFl_Gura_c",["data/special_obj/fl_gura/fl_gura.bmd"],null,1],
  73: ["FL_LONDON","daObjFl_London_c",["data/special_obj/fl_london/fl_london.bmd"],null,1],
  74: ["FL_BLOCK","daObjFl_Block_c",["data/special_obj/fl_block/fl_block.bmd"],null,1],
  75: ["FL_UKIYUKA","daObjFl_Ukiyuka_c",["data/special_obj/fl_uki_yuka/fl_uki_yuka.bmd"],null,1],
  76: ["FL_UKIYUKA_L","daObjFl_Ukiyuka_c",["data/special_obj/fl_uki_yuka/fl_uki_yuka.bmd"],null,1],
  77: ["FL_SEESAW","daObjFl_Seesaw_c",["data/special_obj/fl_shiso/fl_shiso.bmd"],null,1],
  78: ["FL_PUZZLE","daObjFl_Puzzle_c",["data/special_obj/fl_puzzle/fl_14_00.bmd"],null,1,{byParam:p=>[`data/special_obj/fl_puzzle/fl_14_${String(p & 15).padStart(2,'0')}.bmd`]}],
  79: ["FL_COIN","daObjFl_Coin_c"],
  80: ["FL_KOMA_D","daObjFl_Koma_D_c",["data/special_obj/fl_koma_d/fl_koma_d.bmd"],null,1],
  81: ["FL_KOMA_U","daObjFl_KomaU_c",["data/special_obj/fl_koma_u/fl_koma_u.bmd"],null,1],
  82: ["FL_UKI_KI","daObjFl_UkiKi_c",["data/special_obj/fl_uki_ki/fl_uki_ki.bmd"],null,1],
  83: ["FL_KUZURE","daObjFl_Fall_Block_c",["data/special_obj/fl_kuzure/fl_kuzure.bmd"],null,1],
  84: ["FM_BATTAN","daObjFm_Battan_c",["data/special_obj/fm_battan/fm_battan.bmd"],null,1],
  85: ["DL_PYRAMID","daObjDlPyramid_c",["data/special_obj/dl_pyramid/dl_pyramid.bmd"],null,1],
  86: ["DL_PYRAMID_DUMMY","daObjDlPyramidDummy_c"],
  87: ["DP_BROCK","daObjDpBrock_c",["data/special_obj/dp_brock/dp_brock.bmd"],null,1],
  88: ["DP_LIFT","daDpLift_c",["data/special_obj/dp_lift/dp_lift.bmd"],null,1],
  89: ["WL_POLELIFT","daObjMc_Metalnet_c",["data/special_obj/mc_metalnet/mc_metalnet.bmd"],null,1],
  90: ["WL_SUBMARINE","daObjWlSubmarine_c",["data/special_obj/wl_submarine/wl_submarine.bmd"],null,1],
  91: ["WL_KOOPA_SHUTTER","daObjWlKoopaShutter_c",["data/special_obj/wl_kupa_shutter/wl_kupa_shutter.bmd"],null,1],
  92: ["SL_ICEBLOCK","daObjSlIceBlock_c",["data/special_obj/sl_ice_brock/sl_ice_brock.bmd"],null,1],
  93: ["SL_ICEBLOCK_SHOT","daObjSlIceBlock_c",["data/special_obj/sl_ice_brock/sl_ice_brock.bmd"],null,1],
  94: ["WC_UKISIMA","daObjWc_Obj07_c",["data/special_obj/wc_obj07/wc_obj07.bmd"],null,1],
  95: ["WC_OBJ01","daObjWcObj01_c",["data/special_obj/wc_obj01/wc_obj01.bmd"],null,1],
  96: ["WC_OBJ02","daObjWc_Obj02_c",["data/special_obj/wc_obj02/wc_obj02.bmd"],null,1],
  97: ["WC_OBJ03","daObjWc_Obj03_c",["data/special_obj/wc_obj03/wc_obj03.bmd"],null,1],
  98: ["WC_OBJ04","daObjWc_Obj04_c",["data/special_obj/wc_obj04/wc_obj04.bmd"],null,1],
  99: ["WC_OBJ05","daObjWc_Obj05_c",["data/special_obj/wc_obj05/wc_obj05.bmd"],null,1],
  100: ["WC_OBJ06","daObjWcObj06_c",["data/special_obj/wc_obj06/wc_obj06.bmd"],null,1],
  101: ["WC_MIZU","daObjWc_Mizu_c",["data/special_obj/wc_mizu/wc_mizu.bmd"],null,1,{noYaw:1}],
  102: ["HM_MARUTA","daObjHmMaruta_c",["data/special_obj/hm_maruta/hm_maruta.bmd"],null,1],
  103: ["HM_BASKET","daObjHmBskt_c",["data/special_obj/hm_basket/hm_basket.bmd"],null,1],
  104: ["TT_FUTA","daObjTtFuta_c",["data/special_obj/tt_obj_futa/tt_obj_futa.bmd"],null,1],
  105: ["TT_WATER","daObjTtWater_c",["data/special_obj/tt_obj_water/tt_obj_water.bmd"],null,1],
  106: ["TD_FUTA","daObjTdFuta_c",["data/special_obj/td_obj_futa/td_obj_futa.bmd"],null,1],
  107: ["TD_WATER","daObjTdWater_c",["data/special_obj/td_obj_water/td_obj_water.bmd"],null,1],
  108: ["CT_MECHA01","daObjCtRotateBlock_c",["data/special_obj/ct_mecha_obj01/ct_mecha_obj01.bmd"],null,1],
  109: ["CT_MECHA02","daObjCtRotateBlock_c",["data/special_obj/ct_mecha_obj02/ct_mecha_obj02.bmd"],null,1],
  110: ["CT_MECHA03","daObjCtMecha03_c",["data/special_obj/ct_mecha_obj03/ct_mecha_obj03.bmd"],null,1],
  111: ["CT_MECHA04L","daObjCtMecha04_c",["data/special_obj/ct_mecha_obj04l/ct_mecha_obj04l.bmd"],null,1],
  112: ["CT_MECHA04S","daObjCtMecha04_c",["data/special_obj/ct_mecha_obj04s/ct_mecha_obj04s.bmd"],null,1],
  113: ["CT_MECHA05","daObjCtMecha05_c",["data/special_obj/ct_mecha_obj05/ct_mecha_obj05.bmd"],null,1],
  114: ["CT_MECHA06","daObjCtKaitendai_c",["data/special_obj/ct_mecha_obj06/ct_mecha_obj06.bmd"],null,1],
  115: ["CT_MECHA07","daObjCtKaitendai_c",["data/special_obj/ct_mecha_obj07/ct_mecha_obj07.bmd"],null,1],
  116: ["CT_MECHA08A","daObjCtMecha08_c",["data/special_obj/ct_mecha_obj08a/ct_mecha_obj08a.bmd"],null,1],
  117: ["CT_MECHA08B","daObjCtMecha08_c",["data/special_obj/ct_mecha_obj08b/ct_mecha_obj08b.bmd"],null,1],
  118: ["CT_MECHA09","daObjCtMecha09_c",["data/special_obj/ct_mecha_obj09/ct_mecha_obj09.bmd"],null,1],
  119: ["CT_MECHA10","daObjCtMecha10_c",["data/special_obj/ct_mecha_obj10/ct_mecha_obj10.bmd"],null,1],
  120: ["CT_MECHA11","daObjCtMecha11_c",["data/special_obj/ct_mecha_obj11/ct_mecha_obj11.bmd"],null,1],
  121: ["CT_MECHA12L","daObjC1_Trap_c",["data/special_obj/c1_trap/c1_trap.bmd"],null,1],
  122: ["CT_MECHA12S","daObjCtMecha10_c",["data/special_obj/ct_mecha_obj12s/ct_mecha_obj12s.bmd"],null,1],
  123: ["RC_DORIFU","daObjRc_Dorifu_c",["data/special_obj/rc_dorifu/rc_dorifu0.bmd"],null,1],
  124: ["RC_RIFT01","daObjSimpleLift_c",["data/special_obj/rc_rift01/rc_rift01.bmd"],null,1],
  125: ["RC_HANE","daObjRc_Hane_c",["data/special_obj/rc_hane/rc_hane.bmd"],null,1],
  126: ["RC_TIKUWA","daObjRc_Tikuwa_c",["data/special_obj/rc_tikuwa/rc_tikuwa.bmd"],null,1],
  127: ["RC_BURANKO","daObjRcBuranko_c",["data/special_obj/rc_buranko/rc_buranko.bmd"],null,1],
  128: ["RC_SEESAW","daObjSeesaw_c",["data/normal_obj/obj_seesaw/obj_seesaw.bmd"],null,1],
  129: ["RC_KAITEN","daObjRc_Kaitendai_c",["data/special_obj/rc_kaiten/rc_kaiten.bmd"],null,1],
  130: ["RC_CARPET","daObjRcCarpet_c",["data/special_obj/rc_carpet/rc_carpet.bmd"],"data/special_obj/rc_carpet/rc_carpet_wait.bca",1],
  131: ["RC_RIFT02","daUdlift_c",["data/special_obj/rc_rift02/rc_rift02.bmd"],null,1],
  132: ["RC_GURUGURU","daObjRc_Guruguru_c",["data/special_obj/rc_guruguru/rc_guruguru.bmd"],null,1],
  133: ["KM1_SEESAW","daObjSeesaw_c",["data/special_obj/km1_shiso/km1_shiso.bmd"],null,1],
  134: ["KM1_DORIFU","daObjKm1_Dorifu_c",["data/special_obj/km1_dorifu/km1_dorifu0.bmd"],null,1],
  135: ["KM1_UKISHIMA","daObjKm1_Ukishima_c",["data/special_obj/km1_ukishima/km1_ukishima.bmd"],null,1],
  136: ["KM1_KURUMA","daObjKm1_Kuruma_c",["data/special_obj/km1_kuruma/km1_kuruma.bmd"],null,1],
  137: ["KM1_KURUMAJIKU","daObjKm1_Kurumajiku_c",["data/special_obj/km1_kuruma/km1_kurumajiku.bmd"],null,1],
  138: ["KM1_DERU","daObjSimpleLift_c",["data/special_obj/km1_deru/km1_deru.bmd"],null,1],
  139: ["KM2_KUZURE","daObjKm2_Fall_Block_c",["data/special_obj/km2_kuzure/km2_kuzure.bmd"],null,1],
  140: ["KM2_AGARU","daObjKm2_Agaru_c",["data/special_obj/km2_agaru/km2_agaru.bmd"],null,1],
  141: ["KM2_GURA","daObjKm2_Gura_c",["data/special_obj/km2_gura/km2_gura.bmd"],null,1],
  142: ["KM2_AMI_BOU","daObjKm2_Ami_Bou_c",["data/special_obj/km2_ami_bou/km2_ami_bou.bmd"],null,1],
  143: ["KM2_YOKOSEESAW","daObjSeesaw_c",["data/normal_obj/obj_seesaw/obj_seesaw.bmd"],null,1],
  144: ["KM2_SUSUMU","daLinelift2_c",["data/special_obj/km2_susumu/km2_susumu.bmd"],null,1],
  145: ["KM2_UKISHIMA","daObjKm2_Ukishima_c",["data/special_obj/km2_ukishima/km2_ukishima.bmd"],null,1],
  146: ["KM2_RIFUT02","daObjSimpleLift_c",["data/special_obj/km2_rift02/km2_rift02.bmd"],null,1],
  147: ["KM2_RIFUT01","daObjSimpleLift_c",["data/special_obj/km2_rift01/km2_rift01.bmd"],null,1],
  148: ["KM2_NOBIRU","daObjKm2_Nobiru_c",["data/special_obj/km2_nobiru/km2_nobiru.bmd"],null,1],
  149: ["KM3_SEESAW","daObjSeesaw_c",["data/normal_obj/obj_seesaw/obj_seesaw.bmd"],null,1],
  150: ["KM3_YOKOSEESAW","daObjSeesaw_c",["data/normal_obj/obj_seesaw/obj_seesaw.bmd"],null,1],
  151: ["KM3_KURUMA","daObjKm3_Kuruma_c",["data/special_obj/km3_kuruma/km3_kuruma.bmd"],null,1],
  152: ["KM3_KURUMAJIKU","daObjKm3_Kurumajiku_c",["data/special_obj/km3_kuruma/km3_kurumajiku.bmd"],null,1],
  153: ["KM3_DORIFU","daObjKm3_Dorifu_c",["data/special_obj/km3_dan/km3_dan0.bmd"],null,1],
  154: ["KM3_DERU01","daObjSimpleLift_c",["data/special_obj/km3_deru01/km3_deru01.bmd"],null,1],
  155: ["KM3_DERU02","daObjSimpleLift_c",["data/special_obj/km3_deru02/km3_deru02.bmd"],null,1],
  156: ["KM3_KAITENDAI","daObjKm3_Kaitendai_c",["data/special_obj/km3_kaitendai/km3_kaitendai.bmd"],null,1],
  157: ["KM3_LIFT","daLinelift2_c",["data/special_obj/km3_rift/km3_rift.bmd"],null,1],
  158: ["BOOKSHELF","daTrsTrap_c",["data/special_obj/th_hondana/th_hondana.bmd"],null,1],
  159: ["MERRYGOROUND","daTrsTrap_c",["data/special_obj/th_mery_go/th_mery_go.bmd"],null,1],
  160: ["TERESAPIT","daTrsTrap_c",["data/special_obj/th_trap/th_trap.bmd"],null,1],
  161: ["DOSUN","daDsn_c",["data/enemy/dosune/dosune.bmd"],null,1],
  162: ["DONKAKU","daDkk_c",["data/enemy/donkaku/donkaku.bmd"],null,1],
  163: ["DONGURU","daDgr_c",["data/enemy/donguru/donguru.bmd"],null,1,{noYaw:1}],
  164: ["BATAN","daBtn_c",["data/enemy/battan/battan.bmd"],"data/enemy/battan/battan_walk.bca",1],
  165: ["BATANKING","daBtn_c",["data/enemy/battan_king/battan_king.bmd"],null,1],
  166: ["KOOPA2BG","daKpa2Bg_c",["data/special_obj/kb2_stage/kb2_stage.bmd"],null,1,{noYaw:1}],
  167: ["KOOPA3BG","daKpa3Bg_c",["data/special_obj/kb3_stage/kb3_a.bmd"],null,1,{byParam:p=>[`data/special_obj/kb3_stage/kb3_${'abcdefghij'[(p & 15) % 10]}.bmd`]}],
  168: ["DOSSY","daDossy_c",["data/enemy/dossy/dossy.bmd"],"data/enemy/dossy/dossy_swim.bca",1],
  169: ["DOSSY_CAP","daDossyCap_c",["data/enemy/dossy/dossy.bmd"],"data/enemy/dossy/dossy_swim.bca",1],
  170: ["EWB_ICE_A","daObjEwbIce_c",["data/special_obj/ewb_ice/ewb_ice_a.bmd"],null,1],
  171: ["EWB_ICE_B","daObjEwbIce_c",["data/special_obj/ewb_ice/ewb_ice_b.bmd"],null,1],
  172: ["EWB_ICE_C","daObjEwbIce_c",["data/special_obj/ewb_ice/ewb_ice_c.bmd"],null,1],
  173: ["EWM_ICE_BLOCK","daObjEwmIceBlock_c",["data/special_obj/ewm_ice_brock/ewm_ice_brock.bmd"],null,1],
  174: ["EMM_LOG","daObjKm1_Dorifu_c",["data/special_obj/km1_dorifu/km1_dorifu0.bmd"],null,1],
  175: ["EMM_YUKA","daObjEmmYuka_c",["data/special_obj/emm_yuka/emm_yuka.bmd"],null,1],
  176: ["IWANTE","daIwante_c",["data/enemy/iwante/iwante_dummy.bmd"],null,1],
  177: ["STAR_CAMERA",""],
  178: ["STAR","daStar_c",["data/normal_obj/star/obj_star.bmd"],"data/normal_obj/star/obj_star_wait.bca",1,{mscale:1}],
  179: ["SILVER_STAR","daStar_c",["data/normal_obj/star/obj_star_silver.bmd"],"data/normal_obj/star/obj_star_wait.bca",1,{mscale:1}],
  180: ["STARBASE","daStarBase_c",["data/normal_obj/star/star_base.bmd"],null,1],
  181: ["RED_BOMBHEI","daRedBombhei_c",["data/enemy/bombhei/red_bombhei.bmd"],"data/enemy/bombhei/red_wait.bca",1,{y:4}],
  182: ["PL_CLOSET","daObjCloset_c"],
  183: ["KANBAN","daObjKanban_c",["data/normal_obj/obj_kanban/obj_kanban.bmd"],null,1],
  184: ["TATEFUDA","daObjTatefuda_c",["data/normal_obj/obj_tatefuda/obj_tatefuda.bmd"],null,1],
  185: ["KINOPIO","daKinopio_c",["data/enemy/kinopio/kinopio.bmd"],"data/enemy/kinopio/kinopio_wait1.bca",1,{y:4}],
  186: ["PEACH_PRINCESS","daPeach_c",["data/enemy/peach/peach_low.bmd"],null,1],
  187: ["MIP","daMip_c",["data/enemy/mip/mip.bmd"],"data/enemy/mip/mip_run.bca",1.3125,{mscale:1}],
  188: ["RACE_NOKO","daRNk_c",["data/enemy/nokonoko/nokonoko.bmd"],"data/enemy/nokonoko/nokonoko_run.bca",1.3,{mscale:1}],
  189: ["BOMBKING","daBombking_c",["data/enemy/bombking/bomb_king.bmd"],null,1],
  190: ["HOLHEI","daHolhei_c",["data/enemy/horuhei/horuhei.bmd"],null,1],
  191: ["PLAYER","daPly_c"],
  192: ["PUSHBLOCK","daObjPushblock_c",["data/normal_obj/obj_pushblock/obj_pushblock.bmd"],null,1],
  193: ["BATTA_BLOCK","daBttBk_c",["data/enemy/batta_block/batta_block.bmd"],null,1],
  194: ["BLOCK_S","daObjBlockS_c",["data/normal_obj/obj_block/broken_block_s.bmd"],null,1],
  195: ["LUIGI","daLuigi_c"],
  196: ["LAVA","daObjLava_c"],
  197: ["WATERFALL","daObjWaterfall_c"],
  198: ["KURIKING","daKuriKing_c",["data/enemy/kuriking/kuriking_model.bmd"],"data/enemy/kuriking/kuriking_wait.bca",1,{mscale:1}],
  199: ["KURIKING_VANISH","daKuriKing_c",["data/enemy/kuriking/kuriking_model.bmd"],"data/enemy/kuriking/kuriking_wait.bca",1,{mscale:1}],
  200: ["KURIBO","daKrb_c",["data/enemy/kuribo/kuribo_model.bmd"],"data/enemy/kuribo/kuribo_walk.bca",1,{mscale:1}],
  201: ["KURIBO_S","daKrb_c",["data/enemy/kuribo/kuribo_model.bmd"],"data/enemy/kuribo/kuribo_walk.bca",0.3333,{mscale:1}],
  202: ["KURIBO_L","daKrb_c",["data/enemy/kuribo/kuribo_model.bmd"],"data/enemy/kuribo/kuribo_walk.bca",2.3333,{mscale:1}],
  203: ["NOKONOKO","daNknk_c",["data/enemy/nokonoko/nokonoko.bmd"],"data/enemy/nokonoko/nokonoko_walk.bca",0.65,{byParam:p=>[`data/enemy/nokonoko/nokonoko${p & 1 ? '_red' : ''}.bmd`],mscale:1}],
  204: ["NOKONOKO_S","daNknk_c",["data/enemy/nokonoko/nokonoko_red.bmd"],"data/enemy/nokonoko/nokonoko_walk.bca",0.35,{byParam:p=>[`data/enemy/nokonoko/nokonoko${p & 1 ? '_red' : ''}.bmd`],mscale:1}],
  205: ["RACE_FLAG","daRFlag_c",["data/normal_obj/obj_race_flag/obj_race_flag.bmd"],"data/normal_obj/obj_race_flag/obj_race_flag_wait.bca",1,{y:60}],
  206: ["BOMBHEI","daBmb_c",["data/enemy/bombhei/bombhei.bmd"],"data/enemy/bombhei/bombhei_walk.bca",1,{mscale:1}],
  207: ["CANNON","daCnn_c",["data/normal_obj/obj_cannon/houdai.bmd"],null,1],
  208: ["WATERBOMB","daWbm_c",["data/enemy/water_bomb/water_bomb.bmd"],null,1,{mscale:1}],
  209: ["TERESA","daTrs_c",["data/enemy/teresa/teresa.bmd"],"data/enemy/teresa/teresa_wait.bca",1,{mscale:1}],
  210: ["BOSS_TERESA","daTrs_c",["data/enemy/boss_teresa/boss_teresa.bmd"],"data/enemy/boss_teresa/boss_teresa_wait.bca",1,{mscale:1}],
  211: ["ICON_TERESA","daTrsIcon_c"],
  212: ["T_BASKET","daTBasket_c",["data/special_obj/t_basket/t_basket.bmd"],null,1,{noYaw:1}],
  213: ["BOOK_SWITCH","daBook_c",["data/enemy/book/book.bmd"],null,[1,0.5,0.5],{mscale:1}],
  214: ["BUBBLE","daBbl_c"],
  215: ["DONKETU","daDonketu_c",["data/enemy/donketu/donketu.bmd"],"data/enemy/donketu/donketu_walk.bca",1],
  216: ["BOSS_DONKETU","daBDonketu_c",["data/enemy/donketu/boss_donketu.bmd"],null,1,{y:60}],
  217: ["ICE_DONKETU","daIDonketu_c",["data/enemy/donketu/ice_donketu.bmd"],"data/enemy/donketu/ice_donketu_walk.bca",1],
  218: ["KING_DONKETU","daKing_Donketu_c",["data/enemy/king_ice_donketu/king_ice_donketu_model.bmd"],null,1,{mscale:1}],
  219: ["WANWAN","daWanwan_c",["data/enemy/wanwan/wanwan.bmd"],"data/enemy/wanwan/wanwan_wait.bca",1,{mscale:1}],
  220: ["IRONBALL","daIbl_c",["data/enemy/iron_ball/iron_ball.bmd"],null,1,{noYaw:1}],
  221: ["GORO_ROCK","daGrock_c",["data/special_obj/cv_goro_rock/cv_goro_rock.bmd"],null,1],
  222: ["KILLER","daKlr_c",["data/enemy/killer/killer_body.bmd","data/enemy/killer/killer_face.bmd"],null,1],
  223: ["SNOWMAN","daSnowman_c",["data/enemy/snowman/snowman_model.bmd"],"data/enemy/snowman/snowman_wait.bca",1,{mscale:1}],
  224: ["SNOWBALL","daSnowball_c",["data/enemy/snowman/snow_ball.bmd"],null,1],
  225: ["SHARK","daShark_c",["data/enemy/hojiro/hojiro.bmd"],"data/enemy/hojiro/hojiro_swim.bca",1],
  226: ["MANTA","daManta_c",["data/enemy/manta/manta.bmd"],"data/enemy/manta/manta_swim.bca",1],
  227: ["PUKUPUKU","daPukupuku_c",["data/enemy/pukupuku/pukupuku.bmd"],"data/enemy/pukupuku/pukupuku_swim.bca",1],
  228: ["BAKUBAKU","daBakubaku_c",["data/enemy/bakubaku/bakubaku.bmd"],"data/enemy/bakubaku/bakubaku_swim.bca",1],
  229: ["OBJ_MIP_KEY","daObj_Mip_Key_c",["data/normal_obj/mip_key/mip_key.bmd"],null,1],
  230: ["MENBO","daMenbo_c",["data/enemy/menbo/menbo.bmd"],"data/enemy/menbo/menbo_wait1.bca",1,{mscale:1}],
  231: ["HYUHYU","daHyuhyu_c",["data/enemy/hyuhyu/hyuhyu.bmd"],"data/enemy/hyuhyu/hyuhyu_wait.bca",1],
  232: ["PROPELLER_HEYHO","daPropeller_Heyho_c",["data/enemy/propeller_heyho/propeller_heyho.bmd"],null,1],
  233: ["PROPELLER_HEYHO_FIRE","daPropeller_Heyho_Fire_c",["data/enemy/yurei_mucho/yurei_mucho_ball.bmd"],null,1],
  234: ["OWL","daOwl_c",["data/enemy/owl/owl.bmd"],"data/enemy/owl/owl_fly_1.bca",1],
  235: ["C_JUGEM","daC_Jugem_c",["data/enemy/c_jugem/c_jugem.bmd"],"data/enemy/c_jugem/c_jugem_wait.bca",1],
  236: ["YUREI_MUCHO","daYurei_Mucho_c",["data/enemy/yurei_mucho/yurei_mucho.bmd"],"data/enemy/yurei_mucho/yurei_mucho_wait.bca",1],
  237: ["BASABASA","daBasabasa_c",["data/enemy/basabasa/basabasa.bmd"],"data/enemy/basabasa/basabasa_fly.bca",1],
  238: ["POPOI","daPopoi_c",["data/enemy/popoi/popoi.bmd"],"data/enemy/popoi/popoi_move1.bca",1],
  239: ["JANGO","daJango_c",["data/enemy/jango/jango.bmd"],null,1],
  240: ["SANBO","daSanbo_c",["data/enemy/sanbo/sanbo_head.bmd"],null,1,{y:60,mscale:1}],
  241: ["SANBO_BODY","daSanbo_c",["data/enemy/sanbo/sanbo_body.bmd"],null,1,{y:60,mscale:1}],
  242: ["MORAY","daMoray_c",["data/enemy/moray/moray.bmd"],"data/enemy/moray/moray_swim.bca",1,{off:[0,0,-400]}],
  243: ["OBJ_VOLCANO_CANNON","daObj_volcanoCannon_c"],
  244: ["WATER_RING","daWater_Ring_c",["data/normal_obj/w_ring/w_ring.bmd"],null,1,{mscale:1}],
  245: ["WATER_HAKIDASI","daWater_Hakidasi_c"],
  246: ["WATER_TATUMAKI","daWater_Tatumaki_c",["data/normal_obj/water_tatumaki/water_tatumaki.bmd"],null,1],
  247: ["WATER_SUIKOMI","daWater_Suikomi_c"],
  248: ["HANACHAN","daHanachan_c",["data/enemy/hanachan/hanachan_body01.bmd"],null,1],
  249: ["PIANO","daPiano_c",["data/enemy/piano/piano.bmd"],null,1],
  250: ["PAKUN","daPkn_c",["data/enemy/pakkun/pakkun_model.bmd"],"data/enemy/pakkun/pakkun_sleep_loop.bca",1,{mscale:1}],
  251: ["FIREPAKUN","daFPkn_c",["data/enemy/pakkun/pakkun_model.bmd"],"data/enemy/pakkun/pakkun_fire.bca",2],
  252: ["FIREPAKUN_S","daFPkn_c",["data/enemy/pakkun/pakkun_model.bmd"],"data/enemy/pakkun/pakkun_fire.bca",0.5],
  253: ["PAKUN2","daFPkn_c",["data/enemy/pakkun/pakkun_model.bmd"],"data/enemy/pakkun/pakkun_attack.bca",1],
  254: ["FPAKUN_BALL","daFPknBall_c"],
  255: ["SPIDER","daSpd_c",["data/enemy/spider/spider.bmd"],"data/enemy/spider/spider_walk.bca",1],
  256: ["PENGUIN_BABY","daPgBby_c",["data/enemy/penguin/penguin_child.bmd"],null,0.25,{mscale:1}],
  257: ["PENGUIN_MOTHER","daPgMthr_c",["data/enemy/penguin/penguin.bmd"],"data/enemy/penguin/penguin_wait1.bca",1],
  258: ["PENGUIN_DEFENDER","daPgDfdr_c",["data/enemy/penguin/penguin.bmd"],"data/enemy/penguin/penguin_wait1.bca",1],
  259: ["PENGUIN_RACER","daPgRcer_c",["data/enemy/penguin/penguin.bmd"],"data/enemy/penguin/penguin_walk.bca",1,{mscale:1}],
  260: ["TOGEZO","daTgz_c",["data/enemy/togezo/togezo.bmd"],"data/enemy/togezo/togezo_walk.bca",1],
  261: ["GAMAGUCHI","daGmch_c",["data/enemy/gamaguchi/gamaguchi.bmd"],null,1],
  262: ["EYEKUN","daEykn_c",["data/enemy/eyekun/eyekun.bmd"],null,1,{mscale:1}],
  263: ["EYEKUN_BOSS","daEykn_c",["data/enemy/eyekun/eyekun.bmd"],null,2,{mscale:1}],
  264: ["EYEKUN_BEAM","daEyBm_c"],
  265: ["JUGEM","daJgm_c",["data/enemy/jugem/jugem.bmd"],"data/enemy/jugem/jugem_wait.bca",1],
  266: ["BIRIKYU","daBrq_c",["data/enemy/birikyu/birikyu.bmd"],null,1],
  267: ["MONKEY_THIEF","daMky_c",["data/enemy/monkey/monkey.bmd"],null,1],
  268: ["MONKEY_STAR","daMky_c",["data/enemy/monkey/monkey.bmd"],null,1],
  269: ["OBJ_MARIO_CAP","daObjMarioCap_c",["data/normal_obj/obj_mario_cap/mario_cap.bmd"],null,1,{mscale:1}],
  270: ["KERONPA","daKrpa_c",["data/enemy/keronpa/keronpa.bmd"],null,1,{mscale:1}],
  271: ["KERONPA_FIRE","daKpFr_c"],
  272: ["BIG_SNOWMAN","daBgSnwmn_c",["data/enemy/big_snowman/big_snowman_body.bmd","data/enemy/big_snowman/big_snowman_head.bmd"],null,1.5,{parts:[{},{y:315}],mscale:1}],
  273: ["BIG_SNOWMAN_HEAD","daBgSnmHed_c",["data/enemy/big_snowman/big_snowman_head.bmd"],null,1.5,{y:150,mscale:1}],
  274: ["BIG_SNOWMAN_BODY","daBgSnmBdy_c",["data/enemy/big_snowman/big_snowman_body.bmd"],null,0.5,{mscale:1}],
  275: ["SNOWMAN_BREATH","daSnmBth_c"],
  276: ["ONEUPKINOKO","da1up_c",["data/normal_obj/oneup_kinoko/oneup_kinoko.bmd"],null,1],
  277: ["SCALEUP_KINOKO","da1up_c",["data/normal_obj/scale_up_kinoko/scale_up_kinoko.bmd"],null,1],
  278: ["KOOPATAIL","daKpaTail_c"],
  279: ["KOOPA","daKpa_c",["data/enemy/koopa/koopa_model.bmd"],"data/enemy/koopa/koopa_wait1.bca",1,{mscale:1}],
  280: ["KOOPAFIRE","daKpaFire_c"],
  281: ["FIRERING","daFRing_c",["data/enemy/kpa_shwave/kpa_shwave.bmd","data/enemy/kpa_shwave/kpa_shwave.bmd"],"data/enemy/kpa_shwave/kpa_shwave.bca",1,{noYaw:1,parts:[{},{s:0.5}]}],
  282: ["OBJ_KEY","daObjKey_c",["data/normal_obj/koopa_key/koopa_key.bmd"],null,3,{mscale:1}],
  283: ["LAST_STAR","daObjKey_c",["data/normal_obj/star/obj_star.bmd"],"data/normal_obj/star/obj_star_wait.bca",2,{mscale:1}],
  284: ["KIRAI","daKirai_c",["data/enemy/koopa_bomb/koopa_bomb.bmd"],null,1,{noYaw:1}],
  285: ["SHELL","daShl_c",["data/enemy/nokonoko/shell_green.bmd"],null,1],
  286: ["TREE","daTree_c",["data/normal_obj/tree/bomb_tree.bmd"],null,1,{faceCam:1,byParam:p=>[`data/normal_obj/tree/${['bomb','toge','yuki','yashi','castle'][Math.min((p >> 4) & 7, 4)]}_tree.bmd`]}],
  287: ["BAR","daBar_c"],
  288: ["COIN","daCoin_c",["data/normal_obj/coin/coin_poly32.bmd"],null,1],
  289: ["RED_COIN","daCoin_c",["data/normal_obj/coin/coin_red_poly32.bmd"],null,1],
  290: ["BLUE_COIN","daCoin_c",["data/normal_obj/coin/coin_blue_poly32.bmd"],null,1],
  291: ["OBJ_ABUKU","daObjAbuku_c"],
  292: ["CLOCK_SHORT","daObjClock_c",["data/special_obj/c2_hari_short/c2_hari_short.bmd"],null,1],
  293: ["CLOCK_LONG","daObjClock_c",["data/special_obj/c2_hari_long/c2_hari_long.bmd"],null,1],
  294: ["CLOCK_HURIKO","daObjClockHuriko_c",["data/special_obj/c2_huriko/c2_huriko.bmd"],null,1],
  295: ["ICE_BOARD","daObjIceBoard_c",["data/normal_obj/obj_ice_board/obj_ice_board.bmd"],null,1],
  296: ["WAKAME","daObjWakame_c",["data/normal_obj/obj_wakame/obj_wakame.bmd"],"data/normal_obj/obj_wakame/obj_wakame_wait.bca",1],
  297: ["HEART","daObjHeart_c",["data/normal_obj/obj_heart/obj_heart.bmd"],"data/normal_obj/obj_heart/obj_heart_wait.bca",1],
  298: ["DOKAN","daObjSimpleBg_c",["data/normal_obj/obj_dokan/obj_dokan.bmd"],null,1],
  299: ["YAJIRUSI_L","daObjYajirusi_c",["data/normal_obj/obj_yajirusi_l/yajirusi_l.bmd"],null,1],
  300: ["YAJIRUSI_R","daObjYajirusi_c",["data/normal_obj/obj_yajirusi_r/yajirusi_r.bmd"],null,1],
  301: ["KB1_BILLBOARD","daObjKb1Billboard_c",["data/special_obj/kb1_ball/kb1_ball.bmd"],null,1],
  302: ["HS_MOON","daObjHsBillboard_c",["data/special_obj/hs_moon/hs_moon.bmd"],null,1],
  303: ["HS_STAR","daObjHsBillboard_c",["data/special_obj/hs_star/hs_star.bmd"],null,1],
  304: ["HS_Y_STAR","daObjHsBillboard_c",["data/special_obj/hs_y_star/hs_y_star.bmd"],null,1],
  305: ["HS_B_STAR","daObjHsBillboard_c",["data/special_obj/hs_b_star/hs_b_star.bmd"],null,1],
  306: ["POWER_UP_ITEM","daObjPowerUpItem_c",["data/normal_obj/obj_power_up_item/power_up_item.bmd"],null,0.977,{mscale:1}],
  307: ["PICTURE_GATE","daPicGate_c"],
  308: ["TORNADO","daTor_c",["data/enemy/sand_tornado/sand_tornado.bmd"],null,1,{noYaw:1,mscale:1}],
  309: ["ONIMASU","daOnms_c",["data/enemy/onimasu/onimasu.bmd"],null,1],
  310: ["CHOROPU","daChoropu_c",["data/enemy/choropu/choropu.bmd"],null,1],
  311: ["CHORO_ROCK","daChoro_Rock_c",["data/enemy/choropu/rock.bmd"],null,1,{mscale:1}],
  312: ["HUWAHUWA","daHuwa_c",["data/enemy/huwahuwa/huwahuwa_model.bmd"],"data/enemy/huwahuwa/huwahuwa_move.bca",1],
  313: ["SLIDE_BOX","daSlide_Box_c",["data/special_obj/ki_slide_box/ki_slide_box.bmd"],null,1],
  314: ["OBJ_KUMO","daObjKumo_c",["data/normal_obj/obj_kumo/obj_kumo.bmd"],null,1],
  315: ["OBJ_SHELL","daObjShell_c",["data/normal_obj/obj_shell/obj_shell.bmd"],null,1],
  316: ["OBJ_RED_FIRE","daObjFire_c"],
  317: ["OBJ_BLUE_FIRE","daObjFire_c"],
  318: ["OBJ_FLAMETHROWER","daObjFlamethrower_c"],
  319: ["KINOKO_CREATE_TAG","daObjKinokoTag_c"],
  320: ["KINOKO_TAG","daObjKinokoTag_c"],
  321: ["BLK_OKINOKO_TAG","daObjBlockItemTag_c"],
  322: ["BLK_SKINOKO_TAG","daObjBlockItemTag_c"],
  323: ["BLK_GNSHELL_TAG","daObjBlockItemTag_c"],
  324: ["BLK_SLVSTAR_TAG","daObjBlockItemTag_c"],
  325: ["SHOOT_BOOK","daBook_c",["data/enemy/book/book.bmd"],null,0.5,{mscale:1}],
  326: ["CHAIR","daChair_c",["data/enemy/chair/chair.bmd"],null,1],
  327: ["KILLER_BOOK","daBook_c",["data/enemy/book/book.bmd"],null,0.5,{mscale:1}],
  328: ["BOOK_GENERATOR","daBookGen_c"],
  329: ["SECRET_COIN","daSCoin_c"],
  330: ["OBJ_NUMBER","daObjNumber_c",["data/normal_obj/number/number.bmd"],null,1,{noYaw:1}],
  331: ["OBJ_1UPLOGO","daObj1UpLogo_c",["data/normal_obj/big_1up_number/big_1up_number.bmd"],null,1],
  332: ["CAMERA","dCamera_c"],
  333: ["CAMERA_TAG","daCamTag_c"],
  334: ["METER","dMeter_c"],
  335: ["MAP","dMap_c"],
  336: ["BUTTERFLY","daBtfly_c",["data/normal_obj/butterfly/butterfly.bmd"],"data/normal_obj/butterfly/butterfly_fly.bca",1,{mscale:1}],
  337: ["WANWAN2","daWanwan2_c",["data/enemy/wanwan/wanwan.bmd"],"data/enemy/wanwan/wanwan_wait.bca",1,{mscale:1}],
  338: ["MC_WATER","daObjMcWater_c",["data/special_obj/mc_water/mc_water.bmd"],null,1],
  339: ["MC_METALNET","daObjMc_Metalnet_c",["data/special_obj/mc_metalnet/mc_metalnet.bmd"],null,1],
  340: ["MC_DODAI","daObjSimpleBg_c",["data/special_obj/mc_dodai/mc_dodai.bmd"],null,1],
  341: ["MC_HAZAD","daObjSimpleBg_c",["data/special_obj/mc_hazad/mc_hazad.bmd"],null,1],
  342: ["MC_FLAG","daMcFlag_c",["data/special_obj/mc_flag/mc_flag.bmd"],"data/special_obj/mc_flag/mc_flag_wait.bca",1],
  343: ["SBIRD","daSBird_c",["data/normal_obj/bird/bird.bmd"],"data/normal_obj/bird/bird_fly.bca",1],
  344: ["FISH","daFish_c",["data/normal_obj/fish/fish.bmd"],"data/normal_obj/fish/fish_swim.bca",1],
  345: ["FEATHER","daFeather_c",["data/normal_obj/obj_feather/feather.bmd"],null,1],
  346: ["ENTRY_OBJECT","dEntObj_c"],
  347: ["WARPKUN","daWarpkun_c"],
  348: ["CH_ROOM","daChRoom_c"],
  349: ["CH_SCENE","daChScene_c"],
  350: ["SET_SE","daSetSE_c"],
  351: ["MUGEN_BGM","daMugenBGM_c"],
  352: ["DEMO","daDemo_c"],
  353: ["DOOR","daDoor_c",["data/normal_obj/door/obj_door0.bmd"],"data/normal_obj/door/door_open.bca",1,{byParam:p=>DOOR_VARIANTS[p] || DOOR_VARIANTS[0],still:0,bonesOf0:true}],
  354: ["STAR_GATE","daStarGate_c",["data/normal_obj/stargate/obj_stargate.bmd","data/normal_obj/stargate/obj_stargate.bmd"],null,1,{parts:[{},{ry:0x8000}]}],
  355: ["STAR_CREATE","daSCre_c"],
  356: ["SLIDER_MANAGER","daSldMng_c"],
  357: ["ENEMY_SWITCH","daESwitch_c"],
  358: ["ENEMY_CREATE","daECreate_c"],
  359: ["SOUND_OBJ","daSoundObj_c"],
  360: ["MULTIBOOT","dScMB_c"],
  361: ["MG_CUP","dScMgCup_c"],
  362: ["MG_MEMORY","dScMgMemory_c"],
  363: ["MG_MEMORY_J","dScMgMemory2_c"],
  364: ["MG_SLOT1","dScMgSlot1_c"],
  365: ["MG_SLOT3","dScMgSlot3_c"],
  366: ["MG_LUIGI","dScMgLuigi_c"],
  367: ["MG_SOUND","dScMgSound_c"],
  368: ["MG_PACHINKO","dScMgPachinko_c"],
  369: ["MG_TAMAIRE","dScMgPachinko2_c"],
  370: ["MG_BOMROOM","dScMgBomroom_c"],
  371: ["MG_AMIDA","dScMgAmida_c"],
  372: ["MG_JUMP","dScMgJump_c"],
  373: ["MG_JUMP2","dScMgJump2_c"],
  374: ["MG_CURLING","dScMgCurling_c"],
  375: ["MG_CURLING_J","dScMgCurling2_c"],
  376: ["MG_SMARTBALL","dScMgSmartball_c"],
  377: ["MG_SNOWBALL","dScMgSnowball_c"],
  378: ["MG_COIN","dScMgCoin_c"],
  379: ["MG_CARD","dScMgCard_c"],
  380: ["MG_PANEL","dScMgPanel_c"],
  381: ["MG_MCARLO","dScMgMCarlo_c"],
  382: ["MG_MCARLO2","dScMgMCarlo2_c"],
  383: ["MG_ROULETTE","dScMgRoulette_c"],
  384: ["MG_TRAMPOLINE","dScMgTrampoline_c"],
  385: ["MG_TRAMPOLINE2","dScMgTrampoline2_c",["MG/mini_star.bmd"],null,1],
  386: ["MG_HANACHAN","dScMgHanachan_c"],
  387: ["MG_TERESA","dScMgTeresa_c"],
  388: ["MG_BS_CARD","dScMgBSC_c"],
  389: ["MG_3DESP","dScMg3DEsp_c"],
  390: ["MG_FLOWER","dScMgFlower_c"]
};

const FRIENDLY = {
  9: 'Œuf de Yoshi', 10: 'Interrupteur pièces bleues', 12: 'Interrupteur étoile', 13: 'Coffre', 14: 'Trappe de canon',
  15: 'Bloc', 17: 'Grand bloc', 20: 'Bloc ?', 21: 'Bloc objet', 23: 'Bloc casquette Mario', 24: 'Bloc casquette Wario',
  25: 'Bloc casquette Luigi', 26: 'Interrupteur ?', 27: 'Pieu', 28: 'Bascule', 161: 'Thwomp', 162: 'Grrrol carré',
  164: 'Whomp', 165: 'Roi Whomp', 178: 'Étoile', 179: 'Étoile argent', 180: 'Socle d’étoile', 181: 'Bob-omb rouge',
  183: 'Panneau', 184: 'Pancarte', 185: 'Toad', 186: 'Peach', 187: 'Lapin', 188: 'Koopa la Course', 189: 'Roi Bob-omb',
  190: 'Taupe', 191: 'Joueur', 192: 'Bloc à pousser', 194: 'Petit bloc', 195: 'Luigi', 198: 'Goomba géant',
  200: 'Goomba', 201: 'Petit Goomba', 202: 'Grand Goomba', 203: 'Koopa', 204: 'Koopa rouge', 205: 'Drapeau de course',
  206: 'Bob-omb', 207: 'Canon', 208: 'Bombe à eau', 209: 'Boo', 210: 'Big Boo', 211: 'Boo (icône)', 212: 'Panier de Boo',
  215: 'Brute', 216: 'Grosse Brute', 217: 'Brute de glace', 218: 'Brute de glace géante', 219: 'Chomp', 220: 'Boulet',
  222: 'Bill Balle', 223: 'Bonhomme de neige', 225: 'Requin', 226: 'Raie', 227: 'Poisson Cheep', 229: 'Clé du lapin',
  230: 'Spindrift', 231: 'Fwoosh', 232: 'Fly Guy', 234: 'Hibou', 235: 'Lakitu', 236: 'Mr. I fantôme', 237: 'Swoop',
  239: 'Klepto', 240: 'Pokey (tête)', 241: 'Pokey (corps)', 242: 'Murène', 248: 'Wiggler', 250: 'Plante Piranha',
  251: 'Plante Piranha de feu', 252: 'Petite Plante de feu', 253: 'Plante Piranha 2', 255: 'Araignée', 256: 'Bébé manchot',
  257: 'Maman manchot', 258: 'Manchot gardien', 259: 'Manchot de course', 260: 'Hériss', 261: 'Monty', 262: 'Mr. I',
  263: 'Mr. I géant', 265: 'Lakitu (épines)', 266: 'Amp', 267: 'Ukiki', 268: 'Ukiki (étoile)', 269: 'Casquette',
  270: 'Grenouille', 276: 'Champignon 1-Up', 277: 'Méga champignon', 279: 'Bowser', 282: 'Clé', 283: 'Dernière étoile',
  285: 'Carapace', 286: 'Arbre', 288: 'Pièce', 289: 'Pièce rouge', 290: 'Pièce bleue', 296: 'Algue', 297: 'Cœur',
  298: 'Tuyau', 299: 'Flèche gauche', 300: 'Flèche droite', 306: 'Fleur', 309: 'Bloc à pointes', 310: 'Monty taupe',
  312: 'Flotteur', 315: 'Coquillage', 326: 'Chaise', 336: 'Papillon', 337: 'Chomp (2)', 343: 'Oiseau', 344: 'Poisson',
  345: 'Plume', 353: 'Porte', 354: 'Porte étoile',
};

// co-op colour per AID (player 1..4): green, red, blue, yellow (Yoshi's VS palettes in that order)
// The DS's light for the lit materials (their ambient and emission are in the material): one white
// directional light, from above and in front. π: three's Lambert divides by π.
export function dsLights(sc, dir = [0.4, 1, 0.6]) {
  const dl = new THREE.DirectionalLight(0xffffff, Math.PI); dl.position.set(...dir); sc.add(dl);
  return dl;
}
export const AID_COLORS = [0x30c030, 0xe03030, 0x3060e8, 0xf0d020];

const BODY = ['mario_model', 'luigi_model', 'wario_model', 'yoshi_model'];
const HEAD_CAP = ['mario_head_cap', 'luigi_head_cap', 'wario_head_cap', 'yoshi_head'];
const HEAD_NOCAP = ['mario_head_nocap', 'luigi_head_nocap', 'wario_head_nocap', 'yoshi_head_fill'];
const FACE_BONE = 15;
// Material colours a class sets at run time with a BMA kept in its overlay (scan of
// every overlay for BMA headers; frame 0 of the still one): material name -> 12 values
const MAT_COLOR = {
  kuribo_all: [31, 31, 31, 16, 16, 16, 0, 0, 0, 0, 0, 0], // daKrb_c, ov084 0x0213089c (the file's diffuse is cyan)
}; // body bone face_1: daPly_c::Render pins the head models to it

let X = null;            // wasm exports
let gidOf = null;        // path -> game file id
let pathOf = null;       // game file id -> path
const models = new Map(); // 'gid:palgid:paloff' -> decoded model (shared geometry/materials)
const bakes = new Map();  // 'modelgid:bcagid' -> {frames, nb, loop, m: Float32Array}
export const stats = { models: 0, bakes: 0, msModels: 0, msBakes: 0 };

let lastRom = null;
export async function initModels(rom) {
  if (X && gidOf && lastRom === rom) return { files: gidOf.size };
  lastRom = rom;
  X = await coreFor(rom);
  X.files();
  const list = JSON.parse(new TextDecoder().decode(new Uint8Array(X.memory.buffer, X.out_ptr(), X.out_len())));
  gidOf = new Map(); pathOf = new Map();
  for (const [g, p] of list) { if (!gidOf.has(p)) gidOf.set(p, g); pathOf.set(g, p); }
  models.clear(); bakes.clear();
  return { files: list.length };
}
export const fileId = p => gidOf?.get(p);
export const filePath = g => pathOf?.get(g);
const need = () => { if (!X) throw new Error('initModels(rom) d’abord'); };
const outCopy = () => new Uint8Array(X.memory.buffer, X.out_ptr(), X.out_len()).slice();

// ---- decoding (cached per file) ----
const toLin = new Float32Array(256).map((_, i) => { const c = i / 255; return c <= 0.04045 ? c / 12.92 : ((c + 0.055) / 1.055) ** 2.4; });
const col555 = h => { const f = v => { v &= 31; return (v << 3 | v >> 2) / 255; }; return new THREE.Color().setRGB(f(h), f(h >> 5), f(h >> 10), THREE.SRGBColorSpace); };
const IDENT = new THREE.Matrix4();

function setSwap(str) {
  const b = new TextEncoder().encode(str || '');
  const p = X.alloc(Math.max(1, b.length));
  new Uint8Array(X.memory.buffer, p, b.length).set(b);
  X.tex_swap(p, b.length);
  X.dealloc(p, Math.max(1, b.length));
}
function getModel(gid, pal, swap) {
  const key = gid + ':' + (pal ? pal.gid + ':' + pal.off : '-') + ':' + (swap || '');
  let M = models.get(key);
  if (M !== undefined) return M;
  const t0 = performance.now();
  M = null;
  if (swap) setSwap(swap);
  const ok = gid !== undefined && X.model(gid, pal ? pal.gid : 0xffffffff, pal ? pal.off : 0);
  if (swap) setSwap('');
  if (ok) {
    const blob = outCopy();
    const jl = new DataView(blob.buffer).getUint32(0, true);
    const J = JSON.parse(new TextDecoder().decode(blob.subarray(4, 4 + jl)));
    M = buildModel(J, blob.buffer, (4 + jl + 3) & ~3);
    M.gid = gid;
  }
  stats.models++; stats.msModels += performance.now() - t0;
  models.set(key, M);
  return M;
}

function buildModel(J, buf, base) {
  const f32 = (o, n) => new Float32Array(buf, base + o, n);
  const texs = J.textures.map(t => {
    const tx = new THREE.DataTexture(new Uint8Array(buf, base + t.off, t.w * t.h * 4), t.w, t.h, THREE.RGBAFormat);
    tx.magFilter = tx.minFilter = THREE.NearestFilter;
    tx.generateMipmaps = false;
    tx.colorSpace = THREE.SRGBColorSpace;
    tx.name = t.name;
    tx.userData.alpha = t.alpha;
    tx.needsUpdate = true;
    return tx;
  });
  const wrapped = new Map();
  const wrap = (rep, flip) => rep ? (flip ? THREE.MirroredRepeatWrapping : THREE.RepeatWrapping) : THREE.ClampToEdgeWrapping;
  const billboard = J.bones.map(b => (b.flags & 1) !== 0);
  const meshes = [];
  for (const m of J.meshes) {
    const pa = m.polyattr >>> 0, alpha = (pa >> 16) & 31, mode = (pa >> 4) & 3;
    const front = pa & 0x80, back = pa & 0x40;
    if ((!front && !back) || alpha === 0 || mode === 3) continue; // culled both ways, wireframe, shadow volume
    let map = null;
    const tp = m.texparam >>> 0;
    if (m.tex >= 0) {
      const ws = wrap(tp & 0x10000, tp & 0x40000), wt = wrap(tp & 0x20000, tp & 0x80000);
      const key = m.tex + ':' + ws + ':' + wt;
      map = wrapped.get(key);
      if (!map) { map = texs[m.tex].clone(); map.wrapS = ws; map.wrapT = wt; map.needsUpdate = true; wrapped.set(key, map); }
    }
    const ta = map ? map.userData.alpha : 0;
    const lit = (pa & 15) && m.nrm >= 0;
    let da = m.difamb >>> 0, se = m.speemi >>> 0;
    const mc = MAT_COLOR[m.mat];
    if (mc) { // [dif rgb, amb rgb, spe rgb, emi rgb] 0-31
      const c = (r, g, b) => r | g << 5 | b << 10;
      da = (c(mc[0], mc[1], mc[2]) | 0x8000 | c(mc[3], mc[4], mc[5]) << 16) >>> 0;
      se = (c(mc[6], mc[7], mc[8]) | c(mc[9], mc[10], mc[11]) << 16) >>> 0;
    }
    const opts = {
      map, side: front && back ? THREE.DoubleSide : front ? THREE.FrontSide : THREE.BackSide,
      transparent: alpha < 31 || ta === 2, opacity: alpha / 31, alphaTest: ta === 2 ? 0.02 : ta ? 0.5 : 0,
    };
    let mat;
    if ((tp >>> 30) === 2 && map) {
      // texcoords from the normal (sphere map): the metal / shiny materials
      opts.matcap = map; delete opts.map;
      mat = new THREE.MeshMatcapMaterial(opts);
    } else if (lit) {
      // DS lighting: texture × (emission + ambient + diffuse·N·L) with a white light; vertex colours
      // are replaced by it. The emission and ambient modulate the texture too (emissiveMap): added
      // over it they put a grey veil on every textured model. The scene's directional light is
      // DS_LIGHT (π: three's Lambert divides by π) and there is no ambient light (ambient is here).
      const dif = col555(da & 0x7fff), amb = col555((da >>> 16) & 0x7fff), emi = col555((se >>> 16) & 0x7fff);
      mat = new THREE.MeshLambertMaterial({ ...opts, color: dif, emissive: emi.add(amb), emissiveMap: map || null });
    } else {
      mat = new THREE.MeshBasicMaterial({ ...opts, vertexColors: true });
    }
    if (opts.transparent) mat.depthWrite = false;
    mat.name = m.mat;
    const bone = new Uint8Array(buf, base + m.bone, m.count);
    // a mesh drawn by a billboard bone faces the camera (BMD bone flag 1)
    let bb = -1;
    if (billboard.some(Boolean)) { const b0 = bone[0]; if (billboard[b0] && bone.every(b => b === b0)) bb = b0; }
    meshes.push({ m, mat, bone, bb, f32, buf, base, gStatic: null, gSkin: null, gLocal: null, transparent: opts.transparent });
  }
  return { J, bones: J.bones, meshes, textures: texs };
}

function colours(e) {
  const { m } = e;
  const c8 = new Uint8Array(e.buf, e.base + m.col, m.count * 4), col = new Float32Array(m.count * 3);
  for (let k = 0; k < m.count; k++) { col[k * 3] = toLin[c8[k * 4]]; col[k * 3 + 1] = toLin[c8[k * 4 + 1]]; col[k * 3 + 2] = toLin[c8[k * 4 + 2]]; }
  return new THREE.BufferAttribute(col, 3);
}
function geom(e, kind) { // 'static' (rest pose), 'local' (bone space), 'skin' (bone space + skin attributes)
  const k = kind === 'static' ? 'gStatic' : kind === 'local' ? 'gLocal' : 'gSkin';
  if (e[k]) return e[k];
  const { m, f32 } = e, n = m.count;
  const g = new THREE.BufferGeometry();
  g.setAttribute('position', new THREE.BufferAttribute(f32(kind === 'static' ? m.prest : m.pos, n * 3), 3));
  g.setAttribute('uv', new THREE.BufferAttribute(f32(m.uv, n * 2), 2));
  if (m.nrm >= 0) g.setAttribute('normal', new THREE.BufferAttribute(f32(kind === 'static' ? m.nrest : m.nrm, n * 3), 3));
  const other = e.gStatic || e.gLocal || e.gSkin;
  g.setAttribute('color', other ? other.getAttribute('color') : colours(e));
  if (kind === 'skin') {
    const si = new Uint16Array(n * 4), sw = new Float32Array(n * 4);
    for (let i = 0; i < n; i++) { si[i * 4] = e.bone[i]; sw[i * 4] = 1; }
    g.setAttribute('skinIndex', new THREE.Uint16BufferAttribute(si, 4));
    g.setAttribute('skinWeight', new THREE.BufferAttribute(sw, 4));
  }
  g.computeBoundingSphere();
  e[k] = g;
  return g;
}

function getBake(mgid, agid) {
  const key = mgid + ':' + agid;
  let B = bakes.get(key);
  if (B !== undefined) return B;
  const t0 = performance.now();
  B = null;
  if (X.bake(mgid, agid == null || agid === 65535 ? 0xffffffff : agid)) {
    const b = outCopy(), dv = new DataView(b.buffer);
    B = { frames: dv.getUint32(0, true), nb: dv.getUint32(4, true), loop: !!dv.getUint32(8, true), m: new Float32Array(b.buffer, 16) };
  }
  stats.bakes++; stats.msBakes += performance.now() - t0;
  bakes.set(key, B);
  return B;
}
const frameOf = (B, f) => {
  let i = Math.floor(+f || 0);
  if (B.loop) i = ((i % B.frames) + B.frames) % B.frames; else i = Math.max(0, Math.min(B.frames - 1, i));
  return i;
};

// static copy of a model: rest-pose geometry, billboards turned to the camera
const _v = new THREE.Vector3(), _s = new THREE.Vector3(), _q = new THREE.Quaternion(), _q2 = new THREE.Quaternion(), _m = new THREE.Matrix4(), _r = new THREE.Matrix4();
function staticMeshes(M, parent) {
  for (const e of M.meshes) {
    let mesh;
    if (e.bb >= 0) {
      mesh = new THREE.Mesh(geom(e, 'local'), e.mat);
      const rest = new THREE.Matrix4().fromArray(M.bones[e.bb].rest);
      mesh.matrixAutoUpdate = false;
      mesh.onBeforeRender = (r, s, cam) => {
        _m.multiplyMatrices(mesh.parent.matrixWorld, rest);
        _m.decompose(_v, _q, _s);
        cam.getWorldQuaternion(_q);
        mesh.matrixWorld.compose(_v, _q, _s);
      };
    } else {
      mesh = new THREE.Mesh(geom(e, 'static'), e.mat);
    }
    mesh.name = e.m.mat;
    if (e.transparent) mesh.renderOrder = 1;
    parent.add(mesh);
  }
}

// skinned copy: its own skeleton (bone matrices written straight from a bake)
function skinnedMeshes(M, parent) {
  const nb = Math.max(1, M.bones.length);
  const bones = Array.from({ length: nb }, () => new THREE.Bone());
  const sk = new THREE.Skeleton(bones, bones.map(() => new THREE.Matrix4()));
  let dirty = true;
  sk.update = function () { if (dirty && this.boneTexture) { this.boneTexture.needsUpdate = true; dirty = false; } };
  for (const e of M.meshes) {
    const mesh = new THREE.SkinnedMesh(geom(e, 'skin'), e.mat);
    mesh.bindMode = 'detached';
    mesh.bind(sk, IDENT);
    mesh.frustumCulled = false;
    mesh.name = e.m.mat;
    if (e.transparent) mesh.renderOrder = 1;
    parent.add(mesh);
  }
  let curB = null, curI = 0;
  const pose = (B, i) => {
    const n = Math.min(nb, B.nb) * 16;
    sk.boneMatrices.set(B.m.subarray(i * B.nb * 16, i * B.nb * 16 + n), 0);
    curB = B; curI = i;
    dirty = true;
  };
  // billboard bones (flag 1): their matrix turned to face the camera, at draw time
  const bbs = M.bones.map((b, i) => (b.flags & 1) && i < nb ? i : -1).filter(i => i >= 0);
  const first = parent.children.find(o => o.isSkinnedMesh);
  if (bbs.length && first) {
    first.onBeforeRender = (r, s, cam) => {
      if (!curB) return;
      cam.getWorldQuaternion(_q);
      _r.copy(first.matrixWorld).invert();
      for (const b of bbs) {
        if (b >= curB.nb) continue;
        _m.fromArray(curB.m, (curI * curB.nb + b) * 16).premultiply(first.matrixWorld);
        _m.decompose(_v, _q2, _s);
        _m.compose(_v, _q, _s).premultiply(_r);
        _m.toArray(sk.boneMatrices, b * 16);
      }
      if (sk.boneTexture) sk.boneTexture.needsUpdate = true;
    };
  }
  return { sk, pose };
}

// ---- characters ----
export function createCharacter(ch, opts = {}) {
  need();
  ch &= 3;
  const aid = (opts.aid ?? 0) & 3, metal = !!opts.metal, cap = opts.cap ?? true;
  const yoshiPal = ch === 3 && !metal ? { gid: fileId('data/player/yoshi_model.bmd'), off: aid * 32 } : null;
  const bodyGid = fileId(metal ? 'data/player/wario_metal_model.bmd' : `data/player/${BODY[ch]}.bmd`);
  // Luigi: the head's default texture is the dithered vanish-cap one (the BTP picks _1 normally)
  const vanish = ch === 1 && !!opts.vanish;
  const body = getModel(bodyGid, yoshiPal, vanish && !metal ? 'luigi_body_tr_1=luigi_body_tr_2' : '');
  if (!body) throw new Error('modèle introuvable pour le personnage ' + ch);
  const object = new THREE.Group();
  object.name = (metal ? 'metal_' : '') + BODY[ch] + '_p' + (aid + 1);
  const sk = skinnedMeshes(body, object);
  let head = null;
  if (!metal) {
    const H = getModel(fileId(`data/player/${(cap ? HEAD_CAP : HEAD_NOCAP)[ch]}.bmd`), yoshiPal,
      ch === 1 && !vanish ? 'luigi_head_2=luigi_head_1' : '');
    if (H) {
      head = new THREE.Group();
      head.name = 'head';
      head.matrixAutoUpdate = false;
      if (ch === 3) {
        // Yoshi's head has bones (mouth, tongue): its rest is Y_head_eat frame 0
        // (daPly_c::ResetYoshiMouthAnim, AnimFile 0x8043); its bind pose sticks the tongue out
        const hb = getBake(H.gid, fileId('data/player/Y_head_eat.bca'));
        const hs = skinnedMeshes(H, head);
        if (hb) hs.pose(hb, 0);
      } else staticMeshes(H, head);
      object.add(head);
    }
  }
  let curKey = null, curFrame = -1;
  function setPose(bca, frame) {
    const B = getBake(bodyGid, bca == null ? 65535 : bca) || getBake(bodyGid, 65535);
    if (!B) return;
    const i = frameOf(B, frame);
    if (B === curKey && i === curFrame) return;
    curKey = B; curFrame = i;
    sk.pose(B, i);
    if (head && B.nb > FACE_BONE) { head.matrix.fromArray(B.m, (i * B.nb + FACE_BONE) * 16); head.matrixWorldNeedsUpdate = true; }
  }
  setPose(65535, 0);
  return {
    object, setPose, bones: body.bones.map(b => b.name),
    frames: bca => getBake(bodyGid, bca)?.frames ?? 0,
    dispose() { object.removeFromParent(); sk.sk.dispose(); },
  };
}

// ---- actors ----
const SPIN = { 178: 0x800, 179: 0x800, 283: 0x800, 288: 0x800, 289: 0x800, 290: 0x800, 297: 0x400 };
// actors with no model of their own: triggers, managers, sound, camera... (the caller can skip them)
const INVISIBLE = new Set([0, 1, 2, 3, 4, 5, 6, 7, 8, 177, 191, 195, 287, 319, 320, 321, 322, 323, 324, 332, 333, 334, 335,
  346, 347, 348, 349, 350, 351, 352, 355, 356, 357, 358, 359, 360,
  // pas de Render (ou particules / effets seuls) : spawners, zones, flammes, souffles, bulles
  79, 86, 182, 196, 197, 211, 214, 243, 245, 247, 254, 264, 271, 275, 278, 280, 291, 316, 317, 318, 328, 329]);
// 'model' (createActor gives the game's model), 'player' (drawn with createCharacter),
// 'invisible' (no model in the game), 'unknown' (not mapped: draw a placeholder)
export function actorKind(id) {
  if (id === 191 || id === 195) return 'player';
  if (ACTORS[id]?.[2]?.length) return 'model';
  return INVISIBLE.has(id) || /^(MG_|CAMERA|CH_|SET_|SOUND|DEMO|ENEMY_|STAR_CREATE|SLIDER|KINOKO_TAG|BLK_.*_TAG|MUGEN)/.test(ACTORS[id]?.[0] || '') ? 'invisible' : 'unknown';
}
function treeFor(stage) {
  if (!stage) return 'bomb_tree';
  if (/snow|ex_w/.test(stage)) return 'yuki_tree';
  if (/castle|garden/.test(stage)) return 'castle_tree';
  if (/kaizoku|water|desert|ex_m/.test(stage)) return 'yashi_tree';
  return 'bomb_tree';
}
export function actorName(id) {
  const e = ACTORS[id];
  if (!e) return 'acteur ' + id;
  const f = FRIENDLY[id];
  return f ? `${f} (${e[1] || e[0]})` : `${e[0]}${e[1] ? ' (' + e[1] + ')' : ''}`;
}
export function listActors() {
  return Object.keys(ACTORS).map(Number).map(id => ({ id, profile: ACTORS[id][0], cls: ACTORS[id][1], name: actorName(id), model: !!ACTORS[id][2], paths: ACTORS[id][2] || [], anim: ACTORS[id][3] || null }));
}
// order of the class's mAngle x/y/z rotations (three.js Euler order; 'ZYX' = FromRotationXYZExt), for orient()
const EULER = Object.assign({},
  ...'Chair Clock ClockHuriko CtMecha03 CtRotateBlock Kurumajiku Fl_London FloatBoard WcObj01 WcObj06 Ki_Ita BlockS Book Jango Moray Sanbo Tgz Kpa Rc_Hane DossyCap C_Jugem C1_Trap Tatefuda KuriKing SmLift'
    .split(' ').map(c => ({ [c]: 'YXZ' })),
  { Feather: 'YZX', CvNewsLift: 'XZY', Onms: 'XZY' });
const eulerOf = cls => { const k = (cls || '').replace(/^da(Obj)?_?|_c$/g, ''); return EULER[k] || 'ZYX'; };
const A2R = Math.PI * 2 / 65536;
const _qy = new THREE.Quaternion(), _fw = new THREE.Vector3(), _mi = new THREE.Matrix4(), UPY = new THREE.Vector3(0, 1, 0);
const isDefault = f => f === THREE.Object3D.prototype.onBeforeRender;
// object (the caller's position + mAngle.y) > pivot (place: off / y, ry; noYaw cancels the object's
// rotation) > spin (SPIN) > one group per bmd (parts: y, ry, scale x s) > meshes
export function createActor(id, opts = {}) {
  need();
  const e = ACTORS[id];
  if (!e || !e[2] || !e[2].length) return null;
  const [, cls, defBmds, bca, , place = {}] = e, scale0 = e[4] ?? 1;
  let bmds = defBmds;
  if (place.byParam && opts.param1 != null) bmds = place.byParam(opts.param1 >>> 0);
  else if (id === 286) bmds = [`data/normal_obj/tree/${treeFor(opts.stage)}.bmd`];
  const object = new THREE.Group(), pivot = new THREE.Group(), spin = new THREE.Group();
  object.name = e[0];
  object.add(pivot); pivot.add(spin);
  const off = place.off || [0, 0, 0];
  pivot.position.set(off[0], off[1] + (place.y || 0), off[2]);
  const ry = (place.ry || 0) * A2R;
  pivot.rotation.y = ry;
  if (place.noYaw) {
    _qy.setFromAxisAngle(UPY, ry);
    const qy = _qy.clone();
    pivot.updateMatrix = function () {
      this.quaternion.copy(object.quaternion).invert().multiply(qy);
      THREE.Object3D.prototype.updateMatrix.call(this);
    };
  }
  const parts = [], anims = [];
  const build = list => list.forEach((p, i) => {
    const g = fileId(p), M = g !== undefined && getModel(g);
    if (!M) return;
    const pt = (place.parts && place.parts[i]) || {}, part = new THREE.Group();
    part.position.y = pt.y || 0;
    part.rotation.y = (pt.ry || 0) * A2R;
    parts.push({ part, s: pt.s || 1 });
    spin.add(part);
    const ag = bca ? fileId(bca) : undefined, still = place.still != null;
    // still: one frame of the class's animation is its rest pose (even on one bone); bonesOf0:
    // the other bmds take the first one's bone transforms (daDoor_c: Virtual10(door transforms))
    const B = ag !== undefined && (M.bones.length > 1 || still) ? (i && place.bonesOf0 && anims[0] ? anims[0].B : getBake(i && place.bonesOf0 ? fileId(list[0]) : g, ag)) : null;
    if (B && (B.frames > 1 || still)) {
      const sk = skinnedMeshes(M, part);
      if (!still) anims.push({ B, sk });
      else if (!anims.length && place.bonesOf0) anims.push({ B, sk, still: true });
      sk.pose(B, still ? frameOf(B, place.still) : 0);
    } else staticMeshes(M, part);
  });
  build(bmds);
  if (!parts.length && bmds !== defBmds) build(defBmds);
  if (!parts.length) return null;
  const setScale = (x, y = x, z = x) => { for (const { part, s } of parts) part.scale.set(x * s, y * s, z * s); };
  if (Array.isArray(scale0)) setScale(...scale0); else setScale(scale0);
  if (place.faceCam) {
    // daTree_c: yaw = the camera's, about the actor's position
    const cpos = new THREE.Vector3(), csc = new THREE.Vector3(), cq = new THREE.Quaternion(), cm = new THREE.Matrix4();
    object.traverse(o => {
      if (!o.isMesh || !isDefault(o.onBeforeRender)) return;
      o.onBeforeRender = (r, s, cam) => {
        pivot.matrixWorld.decompose(cpos, cq, csc);
        cam.getWorldDirection(_fw);
        cq.setFromAxisAngle(UPY, Math.atan2(-_fw.x, -_fw.z));
        cm.compose(cpos, cq, csc).multiply(_mi.copy(pivot.matrixWorld).invert());
        o.matrixWorld.multiplyMatrices(o.parent.matrixWorld, o.matrix).premultiply(cm); // idempotent (shadow pass)
      };
    });
  }
  const r = { object, frames: 0, dispose() { object.removeFromParent(); } };
  // dActor_c mScale (+0x80, fx32 / 4096) for the classes that render with it
  // mscale classes: Render(&mScale) is their only scale, so it replaces scale0 (scale0 = its usual mScale)
  r.setScale = setScale;
  r.mscale = !!place.mscale;
  // full mAngle (+0x8c x, +0x8e y, +0x90 z; s16) in the class's rotation order
  const order = eulerOf(cls);
  r.orient = (ax, ay, az) => { if (!place.noYaw) object.rotation.set(ax * A2R, ay * A2R, az * A2R, order); };
  let t = 0;
  if (anims.length && !anims[0].still) {
    r.frames = anims[0].B.frames;
    r.setFrame = f => { for (const a of anims) a.sk.pose(a.B, frameOf(a.B, f)); };
    r.tick = dt => { t += dt * 30; r.setFrame(t); };
  }
  if (SPIN[id]) {
    const tk = r.tick;
    r.tick = dt => { tk?.(dt); spin.rotation.y += dt * 30 * SPIN[id] * A2R; };
  }
  return r;
}

// ---- skybox ----
const SKY_OF_STAGE = Object.fromEntries(Object.entries(STAGE_OF_LEVEL).map(([l, s]) => [s, SKY_OF_LEVEL[l]]));
export function skyOf(levelId, stageName) {
  let n = SKY_OF_LEVEL[levelId];
  if (n === undefined || (stageName && STAGE_OF_LEVEL[levelId] !== stageName)) n = SKY_OF_STAGE[stageName] ?? n;
  return n || 0;
}
export function createSkybox(levelId, stageName) {
  need();
  const n = skyOf(levelId, stageName);
  if (!n) return null;
  const M = getModel(fileId(`data/vrbox/vr${String(n).padStart(2, '0')}.bmd`));
  if (!M) return null;
  const object = new THREE.Group();
  object.name = 'vr' + n;
  // its own copy of each material: drawn first, behind everything, no fog
  let radius = 1;
  for (const e of M.meshes) {
    const g = geom(e, 'static');
    radius = Math.max(radius, g.boundingSphere.center.length() + g.boundingSphere.radius);
  }
  for (const e of M.meshes) {
    const mat = e.mat.clone();
    mat.depthWrite = false; mat.depthTest = false; mat.fog = false;
    const mesh = new THREE.Mesh(geom(e, 'static'), mat);
    mesh.frustumCulled = false;
    mesh.renderOrder = -1000;
    mesh.matrixAutoUpdate = false;
    // centred on the camera (dScStage_c::Render: skybox translation = camera), scaled inside the far plane
    mesh.onBeforeRender = (r, s, cam) => {
      cam.getWorldPosition(_v);
      const k = Math.min(cam.far * 0.45 / radius, 64);
      mesh.matrixWorld.makeScale(k, k, k).setPosition(_v);
    };
    object.add(mesh);
  }
  object.userData.sky = n;
  return object;
}

// ---- any model by its path (the Assets view) ----
// createModel('data/enemy/kuribo/kuribo_model.bmd', {bca}) -> { object, frames, setFrame?, info } | null
export function createModel(path, opts = {}) {
  need();
  const g = fileId(path), M = g === undefined ? null : getModel(g);
  if (!M) return null;
  const object = new THREE.Group();
  object.name = path;
  const ag = opts.bca ? fileId(opts.bca) : undefined;
  const B = ag !== undefined && M.bones.length > 1 ? getBake(g, ag) : null;
  const r = { object, frames: 0, info: { bones: M.bones.length, meshes: M.meshes.length, textures: M.textures.length, tris: 0 } };
  if (B && B.frames > 1) {
    const sk = skinnedMeshes(M, object);
    sk.pose(B, 0);
    r.frames = B.frames;
    r.setFrame = f => sk.pose(B, frameOf(B, f));
  } else staticMeshes(M, object);
  for (const e of M.meshes) r.info.tris += (e.m.count / 3) | 0;
  return object.children.length ? r : null;
}
export const modelFiles = () => [...(gidOf?.keys() || [])];
