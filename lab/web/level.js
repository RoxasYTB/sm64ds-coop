// Coop Lab: the level in real 3D. The ROM's stage model (BMD) and collision
// (KCL) are decoded by levelcore.wasm (Rust, wasm/), then built as three.js
// meshes. Everything is in GAME UNITS (1 three unit = 1 game unit = mPos/4096).
//
//   loadLevel({ rom, ram?, levelId?, name? }) -> Promise<{ group, collision, name, bounds, how, ms }>
//     group      THREE.Group, the textured model (collision is a hidden child)
//     collision  THREE.Mesh of the KCL triangles (hidden, DoubleSide: raycast on it);
//                geometry.userData.types = Uint16Array collision type per triangle
//     name       stage folder, e.g. 'bombhei_map'
//     how        'ram' (KCL found in the console's RAM), 'table' (levelId), 'name'
//     The result is cached per stage name: the same objects come back each time.
//   loadStage(rom, name) -> same, any stage by folder name (browsing)
//   listStages(rom)  -> Promise<[{name, kcl, bmd}]>
//   coreFor(rom)     -> the wasm exports holding that ROM (models.js)
//   detectStage(rom, ram) -> Promise<[names]> stages whose decompressed KCL is in that RAM
//   showCollision(level, on)  draws the KCL as a coloured wireframe overlay
import * as THREE from 'three';

// g_current_sublevel -> stage, read out of the ROM: g_level_info_table[level] is the
// level record in overlay 8 + level, its u16 at +8 the model's overlay-0 file
// id (s_asset_paths). 29, 42, 43 and 51 live in the vs1-vs4 NARCs.
export const STAGE_OF_LEVEL = {
  0: 'test_map', 1: 'main_castle', 2: 'castle_1f', 3: 'main_garden', 4: 'castle_b1', 5: 'castle_2f',
  6: 'bombhei_map', 7: 'battan_king_map', 8: 'kaizoku_irie', 9: 'kaizoku_ship', 10: 'snow_mt',
  11: 'snow_slider', 12: 'teresa_house', 13: 'cave', 14: 'fire_land', 15: 'fire_mt', 16: 'desert_land',
  17: 'desert_py', 18: 'water_land', 19: 'snow_land', 20: 'snow_kama', 21: 'water_city', 22: 'high_mt',
  23: 'high_slider', 24: 'tibi_deka_d', 25: 'tibi_deka_t', 26: 'tibi_deka_in', 27: 'clock_tower',
  28: 'rainbow_cruise', 29: 'peach_slider', 30: 'suisou', 31: 'habatake', 32: 'horisoko', 33: 'metal_switch',
  34: 'rainbow_mario', 35: 'koopa1_map', 36: 'koopa1_boss', 37: 'koopa2_map', 38: 'koopa2_boss',
  39: 'koopa3_map', 40: 'koopa3_boss', 41: 'test_map_b', 42: 'vs_cross', 43: 'vs_island', 44: 'ex_m_map',
  45: 'ex_mario', 46: 'ex_l_map', 47: 'ex_luigi', 48: 'ex_w_map', 49: 'ex_wario', 50: 'playroom', 51: 'vs_main',
};
// level record word 6 bits 4-8 (dScStage_c::GetSkyboxID): 0 none, n -> data/vrbox/vr0n.bmd
export const SKY_OF_LEVEL = [2, 1, 0, 1, 0, 0, 1, 2, 3, 0, 4, 0, 5, 0, 7, 0, 6, 0, 1, 4, 0, 8, 1, 0, 1, 1,
  0, 0, 2, 0, 2, 2, 0, 0, 2, 10, 10, 7, 7, 11, 11, 2, 1, 1, 9, 9, 0, 0, 4, 4, 0, 1];

let core = null;      // Promise<exports>
let romKey = null;    // the Uint8Array currently held by the core
let stageList = null; // [{name, kcl, bmd}]
const cache = new Map(); // name -> Promise<level>

function getCore() {
  if (!core) core = (async () => {
    const url = new URL('levelcore.wasm', import.meta.url);
    let inst;
    try { inst = (await WebAssembly.instantiateStreaming(fetch(url), {})).instance; }
    catch { inst = (await WebAssembly.instantiate(await (await fetch(url)).arrayBuffer(), {})).instance; }
    return inst.exports;
  })();
  return core;
}
const outBytes = X => new Uint8Array(X.memory.buffer, X.out_ptr(), X.out_len());
const outJson = X => JSON.parse(new TextDecoder().decode(outBytes(X)));

async function withRom(rom) {
  const X = await getCore();
  if (romKey !== rom) {
    const p = X.alloc(rom.length);
    new Uint8Array(X.memory.buffer, p, rom.length).set(rom); // the core keeps it
    if (X.set_rom(p, rom.length) < 0) throw new Error('ROM illisible (FNT/FAT)');
    romKey = rom; cache.clear();
    X.stages(); stageList = outJson(X);
  }
  return X;
}

export async function listStages(rom) { await withRom(rom); return stageList; }

// The wasm core holding this ROM (shared with models.js: one copy of the ROM).
export async function coreFor(rom) { return withRom(rom); }

// Any stage by its folder name (data/stage/<name>/), without a console's RAM.
export async function loadStage(rom, stageName) { return loadLevel({ rom, name: stageName }); }

export async function detectStage(rom, ram) {
  const X = await withRom(rom);
  const p = X.alloc(ram.length);
  new Uint8Array(X.memory.buffer, p, ram.length).set(ram);
  X.detect(p, ram.length);
  X.dealloc(p, ram.length);
  return outJson(X);
}

export async function loadLevel(ctx) {
  const t0 = performance.now();
  const X = await withRom(ctx.rom);
  let name = ctx.name, how = 'name';
  if (!name && ctx.ram) {
    const found = await detectStage(ctx.rom, ctx.ram);
    const want = STAGE_OF_LEVEL[ctx.levelId];
    name = found.includes(want) ? want : found[0];
    if (name) how = 'ram';
  }
  if (!name) { name = STAGE_OF_LEVEL[ctx.levelId]; how = 'table'; }
  const idx = stageList.findIndex(s => s.name === name);
  if (idx < 0) throw new Error(`niveau ${ctx.levelId} : étape inconnue (${name})`);
  if (!cache.has(name)) cache.set(name, Promise.resolve().then(() => build(X, idx, name)));
  const lvl = await cache.get(name);
  lvl.how = how;
  lvl.ms.total = Math.round(performance.now() - t0);
  return lvl;
}

// ---- building the meshes ----
const toLin = new Float32Array(256).map((_, i) => { const c = i / 255; return c <= 0.04045 ? c / 12.92 : ((c + 0.055) / 1.055) ** 2.4; });

function build(X, idx, name) {
  const t0 = performance.now();
  const n = X.load(idx);
  if (!n) throw new Error('décodage impossible : ' + name);
  const blob = outBytes(X).slice(); // own copy: the wasm memory can move
  const t1 = performance.now();
  const jl = new DataView(blob.buffer).getUint32(0, true);
  const J = JSON.parse(new TextDecoder().decode(blob.subarray(4, 4 + jl)));
  const base = (4 + jl + 3) & ~3, buf = blob.buffer;
  const f32 = (o, len) => new Float32Array(buf, base + o, len);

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
  const wrapped = new Map(); // 'tex:wrapS:wrapT' -> texture
  const wrap = (rep, flip) => rep ? (flip ? THREE.MirroredRepeatWrapping : THREE.RepeatWrapping) : THREE.ClampToEdgeWrapping;

  const group = new THREE.Group();
  group.name = name;
  for (const m of J.meshes) {
    const pa = m.polyattr >>> 0, alpha = (pa >> 16) & 31, mode = (pa >> 4) & 3;
    const front = pa & 0x80, back = pa & 0x40;
    if (!front && !back) continue;
    const g = new THREE.BufferGeometry();
    g.setAttribute('position', new THREE.BufferAttribute(f32(m.pos, m.count * 3), 3));
    g.setAttribute('uv', new THREE.BufferAttribute(f32(m.uv, m.count * 2), 2));
    const c8 = new Uint8Array(buf, base + m.col, m.count * 4), col = new Float32Array(m.count * 3);
    for (let k = 0; k < m.count; k++) { col[k * 3] = toLin[c8[k * 4]]; col[k * 3 + 1] = toLin[c8[k * 4 + 1]]; col[k * 3 + 2] = toLin[c8[k * 4 + 2]]; }
    g.setAttribute('color', new THREE.BufferAttribute(col, 3));
    const lit = m.nrm >= 0 && (pa & 15);
    if (m.nrm >= 0) g.setAttribute('normal', new THREE.BufferAttribute(f32(m.nrm, m.count * 3), 3));
    let map = null;
    if (m.tex >= 0) {
      // one texture object per wrap mode (several materials can share a texture)
      const tp = m.texparam >>> 0;
      const ws = wrap(tp & 0x10000, tp & 0x40000), wt = wrap(tp & 0x20000, tp & 0x80000);
      const key = m.tex + ':' + ws + ':' + wt;
      map = wrapped.get(key);
      if (!map) {
        map = texs[m.tex].clone();
        map.wrapS = ws; map.wrapT = wt; map.needsUpdate = true;
        wrapped.set(key, map);
      }
    }
    const ta = map ? map.userData.alpha : 0;
    const opts = {
      map, vertexColors: true,
      side: front && back ? THREE.DoubleSide : front ? THREE.FrontSide : THREE.BackSide,
      transparent: alpha < 31 || ta === 2,
      opacity: alpha ? alpha / 31 : 1,
      alphaTest: ta ? 0.5 : 0,
    };
    if (ta === 2) opts.alphaTest = 0.02;
    const mat = lit ? new THREE.MeshLambertMaterial(opts) : new THREE.MeshBasicMaterial(opts);
    if (opts.transparent) mat.depthWrite = false;
    mat.name = m.mat;
    const mesh = new THREE.Mesh(g, mat);
    mesh.name = m.mat;
    if (alpha === 0 || mode === 3) mesh.visible = false; // DS wireframe / shadow volume
    if (opts.transparent) mesh.renderOrder = 1;
    group.add(mesh);
  }
  const bounds = new THREE.Box3().setFromObject(group);

  let collision = null;
  if (J.kcl) {
    const g = new THREE.BufferGeometry();
    g.setAttribute('position', new THREE.BufferAttribute(f32(J.kcl.pos, J.kcl.tris * 9), 3));
    g.userData.types = new Uint16Array(buf, base + J.kcl.types, J.kcl.tris);
    g.computeBoundingBox(); g.computeBoundingSphere();
    collision = new THREE.Mesh(g, new THREE.MeshBasicMaterial({ side: THREE.DoubleSide, visible: false }));
    collision.name = name + '.kcl';
    group.add(collision);
    if (bounds.isEmpty()) bounds.copy(g.boundingBox);
  }
  const t2 = performance.now();
  return { group, collision, name, bounds, how: '', ms: { wasm: Math.round((t1 - t0) * 10) / 10, build: Math.round((t2 - t1) * 10) / 10 }, info: { textures: J.textures.length, meshes: J.meshes.length, kclTris: J.kcl ? J.kcl.tris : 0 } };
}

export function showCollision(lvl, on) {
  const c = lvl.collision;
  if (!c) return;
  if (on && !c.userData.wire) {
    const g = c.geometry, types = g.userData.types, n = types.length;
    const col = new Float32Array(n * 9), tmp = new THREE.Color();
    for (let k = 0; k < n; k++) { tmp.setHSL(((types[k] * 0.137) % 1), 0.7, 0.55); for (let v = 0; v < 3; v++) tmp.toArray(col, k * 9 + v * 3); }
    const wg = new THREE.BufferGeometry();
    wg.setAttribute('position', g.getAttribute('position'));
    wg.setAttribute('color', new THREE.BufferAttribute(col, 3));
    const w = new THREE.Mesh(wg, new THREE.MeshBasicMaterial({ vertexColors: true, wireframe: true, transparent: true, opacity: 0.6, depthTest: false }));
    w.renderOrder = 2; w.raycast = () => {};
    c.parent.add(w); c.userData.wire = w;
  }
  if (c.userData.wire) c.userData.wire.visible = !!on;
}
