//! Object / character models (BMD with bones) and bone animations (BCA).
//!
//! Units: game units (mPos / 4096). An object model is drawn with
//! Mobj (translation mPos >> 3) * bone * Scale(2^scaleShift) (ModelComponents::
//! DrawDisplayList), so one matrix unit is 8 game units:
//!   vertex  = fx16 / 4096 * 2^scaleShift * 8   (in its bone's space)
//!   bone translation = fx32 / 4096 * 8
//! Bone local matrix: T * Rz * Ry * Rx * S (Matrix4x3_FromRotationTranslation, row-vector SDK
//! matrices), world = parent world * local; angles 4096 = one turn.
//!
//! JS protocol (results in the shared output buffer, see lib.rs):
//!   model(gid, pal_gid, pal_off) -> blob  u32 json_len, json, 4-aligned binary
//!       pal_gid != 0xffffffff: every textured material reads its colours from
//!       palette 0 of that file, from byte pal_off on (Yoshi's VS colours:
//!       daPly_c::Render sets every body and head material's palette base to
//!       the body's + colour aid * 2, i.e. 32 bytes, one 16-colour palette)
//!   bake(model_gid, anim_gid) -> blob  u32 frames, u32 bones, u32 loop, pad,
//!       f32 [frames][bones][16] world matrices (column-major, game units).
//!       anim_gid 0xffffffff: the rest pose (1 frame).
//!   anim_info(gid) -> JSON {"frames","bones","loop"} or empty

use crate::*;
use std::fmt::Write;

type M4 = [f32; 16];

const ID: M4 = [1., 0., 0., 0., 0., 1., 0., 0., 0., 0., 1., 0., 0., 0., 0., 1.];

fn mul(a: &M4, b: &M4) -> M4 {
    let mut o = [0f32; 16];
    for c in 0..4 {
        for r in 0..4 {
            let mut s = 0.0;
            for k in 0..4 { s += a[k * 4 + r] * b[c * 4 + k]; }
            o[c * 4 + r] = s;
        }
    }
    o
}

/// T * Rz * Ry * Rx * S; angles in 1/4096 turns, translation already scaled.
fn srt(s: [f32; 3], r: [f32; 3], t: [f32; 3]) -> M4 {
    let k = std::f32::consts::PI * 2.0 / 4096.0;
    let (sx, cx) = (r[0] * k).sin_cos();
    let (sy, cy) = (r[1] * k).sin_cos();
    let (sz, cz) = (r[2] * k).sin_cos();
    // columns = rows of the SDK matrix (Matrix4x3_FromRotationTranslation)
    let c0 = [cy * cz, cy * sz, -sy];
    let c1 = [sy * sx * cz - cx * sz, cx * cz + sy * sx * sz, cy * sx];
    let c2 = [sx * sz + sy * cx * cz, sy * cx * sz - sx * cz, cy * cx];
    [
        c0[0] * s[0], c0[1] * s[0], c0[2] * s[0], 0.,
        c1[0] * s[1], c1[1] * s[1], c1[2] * s[1], 0.,
        c2[0] * s[2], c2[1] * s[2], c2[2] * s[2], 0.,
        t[0], t[1], t[2], 1.,
    ]
}

fn xf(m: &M4, p: [f32; 3]) -> [f32; 3] {
    [
        m[0] * p[0] + m[4] * p[1] + m[8] * p[2] + m[12],
        m[1] * p[0] + m[5] * p[1] + m[9] * p[2] + m[13],
        m[2] * p[0] + m[6] * p[1] + m[10] * p[2] + m[14],
    ]
}
fn xn(m: &M4, p: [f32; 3]) -> [f32; 3] {
    let v = [
        m[0] * p[0] + m[4] * p[1] + m[8] * p[2],
        m[1] * p[0] + m[5] * p[1] + m[9] * p[2],
        m[2] * p[0] + m[6] * p[1] + m[10] * p[2],
    ];
    let l = (v[0] * v[0] + v[1] * v[1] + v[2] * v[2]).sqrt();
    if l > 1e-6 { [v[0] / l, v[1] / l, v[2] / l] } else { p }
}

pub(crate) struct Bone {
    name: String,
    parent: i32,
    flags: u32,
    s: [f32; 3],
    r: [f32; 3],
    t: [f32; 3],
    pairs: Vec<(usize, usize)>, // (material, display list)
}

const UNIT: f32 = 8.0; // game units per matrix unit

fn bones_of(b: &[u8]) -> Vec<Bone> {
    let nb = (u32_(b, 4) as usize).min(256);
    let ob = u32_(b, 8) as usize;
    let mut v = Vec::with_capacity(nb);
    for i in 0..nb {
        let e = ob + i * 64;
        let po = s16_(b, e + 8);
        let parent = if po == 0 { -1 } else { i as i32 + po };
        let n = (u16_(b, e + 0x30) as usize).min(64);
        let om = u32_(b, e + 0x34) as usize;
        let od = u32_(b, e + 0x38) as usize;
        let mut pairs = Vec::new();
        for q in 0..n {
            if om + q < b.len() && od + q < b.len() { pairs.push((b[om + q] as usize, b[od + q] as usize)); }
        }
        v.push(Bone {
            name: cstr(b, u32_(b, e + 4) as usize),
            parent: if parent >= 0 && (parent as usize) < i { parent } else { -1 },
            flags: u32_(b, e + 0x3c),
            s: [s32_(b, e + 0x10) as f32 / 4096.0, s32_(b, e + 0x14) as f32 / 4096.0, s32_(b, e + 0x18) as f32 / 4096.0],
            r: [s16_(b, e + 0x1c) as f32, s16_(b, e + 0x1e) as f32, s16_(b, e + 0x20) as f32],
            t: [s32_(b, e + 0x24) as f32 / 4096.0 * UNIT, s32_(b, e + 0x28) as f32 / 4096.0 * UNIT, s32_(b, e + 0x2c) as f32 / 4096.0 * UNIT],
            pairs,
        });
    }
    v
}

fn world(bones: &[Bone], local: &[M4]) -> Vec<M4> {
    let mut w: Vec<M4> = Vec::with_capacity(bones.len());
    for (i, bn) in bones.iter().enumerate() {
        let m = if bn.parent >= 0 { mul(&w[bn.parent as usize], &local[i]) } else { local[i] };
        w.push(m);
    }
    w
}

fn rest(bones: &[Bone]) -> Vec<M4> {
    let l: Vec<M4> = bones.iter().map(|b| srt(b.s, b.r, b.t)).collect();
    world(bones, &l)
}

// ---------------- BCA ----------------

struct Bca<'a> {
    d: &'a [u8],
    bones: usize,
    frames: usize,
    looping: bool,
    os: usize,
    or: usize,
    ot: usize,
    oa: usize,
}

fn bca(d: &[u8]) -> Option<Bca<'_>> {
    if d.len() < 0x18 { return None; }
    let b = Bca {
        d,
        bones: u16_(d, 0) as usize,
        frames: (u16_(d, 2) as usize).max(1),
        looping: d[4] != 0,
        os: u32_(d, 8) as usize,
        or: u32_(d, 12) as usize,
        ot: u32_(d, 16) as usize,
        oa: u32_(d, 20) as usize,
    };
    if b.bones > 256 || b.oa >= d.len() { return None; }
    Some(b)
}

impl<'a> Bca<'a> {
    /// channel c (0..9: scale xyz, rotation xyz, translation xyz) of bone i at frame f
    fn chan(&self, i: usize, c: usize, f: usize) -> f32 {
        let e = self.oa + i * 0x24 + c * 4;
        let shift = self.d.get(e).copied().unwrap_or(0) as usize;
        let animated = self.d.get(e + 1).copied().unwrap_or(0) != 0;
        let idx = u16_(self.d, e + 2) as usize;
        let val = |k: usize| -> f32 {
            match c / 3 {
                0 => s32_(self.d, self.os + k * 4) as f32 / 4096.0,
                1 => s16_(self.d, self.or + k * 2) as f32,
                _ => s32_(self.d, self.ot + k * 4) as f32 / 4096.0 * UNIT,
            }
        };
        if !animated { return val(idx); }
        if shift == 0 { return val(idx + f); }
        let shift = shift.min(8);
        let k = f >> shift;
        let rem = f & ((1 << shift) - 1);
        let a = val(idx + k);
        if rem == 0 { return a; }
        // the last key of a non-multiple length: no key after it
        let step = 1usize << shift;
        let nkeys = (self.frames - 1 + step - 1) / step + 1;
        if k + 1 >= nkeys { return a; }
        let b = val(idx + k + 1);
        let t = rem as f32 / (1 << shift) as f32;
        if c / 3 == 1 {
            let mut dlt = (b - a) % 4096.0;
            if dlt > 2048.0 { dlt -= 4096.0; }
            if dlt < -2048.0 { dlt += 4096.0; }
            a + dlt * t
        } else {
            a + (b - a) * t
        }
    }
}

fn find(gid: u32) -> Option<Vec<u8>> {
    let s = st();
    let i = *s.by_gid.get(&gid)?;
    Some(file_data(i))
}

fn finish(j: String, blob: Blob) -> usize {
    let s = st();
    let jb = j.into_bytes();
    let head = (4 + jb.len() + 3) & !3;
    let mut out = Vec::with_capacity(head + blob.bin.len());
    out.extend_from_slice(&(jb.len() as u32).to_le_bytes());
    out.extend_from_slice(&jb);
    while out.len() < head { out.push(b' '); }
    out.extend_from_slice(&blob.bin);
    s.out = out;
    s.out.len()
}

#[no_mangle]
pub extern "C" fn anim_info(gid: u32) -> usize {
    let s = st();
    s.out.clear();
    let Some(d) = find(gid) else { return 0 };
    let Some(a) = bca(&d) else { return 0 };
    let j = format!("{{\"frames\":{},\"bones\":{},\"loop\":{}}}", a.frames, a.bones, a.looping);
    let s = st();
    s.out = j.into_bytes();
    s.out.len()
}

/// Bakes the world matrices of model `mg`'s bones for every frame of `ag`.
#[no_mangle]
pub extern "C" fn bake(mg: u32, ag: u32) -> usize {
    st().out.clear();
    let Some(md) = find(mg) else { return 0 };
    let bones = bones_of(&md);
    let nb = bones.len();
    let ad = if ag == 0xffff_ffff { None } else { find(ag) };
    let a = ad.as_deref().and_then(bca);
    let (frames, looping) = a.as_ref().map(|a| (a.frames, a.looping)).unwrap_or((1, false));
    let mut out: Vec<u8> = Vec::with_capacity(16 + frames * nb * 64);
    out.extend_from_slice(&(frames as u32).to_le_bytes());
    out.extend_from_slice(&(nb as u32).to_le_bytes());
    out.extend_from_slice(&(looping as u32).to_le_bytes());
    out.extend_from_slice(&0u32.to_le_bytes());
    let mut local: Vec<M4> = vec![ID; nb];
    for f in 0..frames {
        for (i, bn) in bones.iter().enumerate() {
            local[i] = match &a {
                Some(a) if i < a.bones => {
                    let v: Vec<f32> = (0..9).map(|c| a.chan(i, c, f)).collect();
                    srt([v[0], v[1], v[2]], [v[3], v[4], v[5]], [v[6], v[7], v[8]])
                }
                _ => srt(bn.s, bn.r, bn.t),
            };
        }
        for m in world(&bones, &local) {
            for x in m { out.extend_from_slice(&x.to_le_bytes()); }
        }
    }
    let s = st();
    s.out = out;
    s.out.len()
}

// ---------------- the model itself ----------------

#[derive(Clone, Copy, Default)]
struct V {
    p: [f32; 3],
    uv: [f32; 2],
    c: [u8; 3],
    n: [f32; 3],
    bone: u8,
}

#[derive(Default)]
struct Mesh {
    v: Vec<V>,
    has_normal: bool,
}
impl Mesh {
    fn tri(&mut self, a: &V, b: &V, c: &V) { self.v.push(*a); self.v.push(*b); self.v.push(*c); }
}

static mut SWAP: Vec<(String, String)> = Vec::new();

/// Texture swaps for the next model() calls: "from=to,from2=to2" (texture names;
/// the palette follows as "<to>_pl" when there is one). Empty string: none.
/// The game swaps them with texture-pattern animations (BTP), e.g. Luigi's
/// head defaults to luigi_head_2, the dithered vanish-cap one.
#[no_mangle]
pub unsafe extern "C" fn tex_swap(p: *const u8, n: usize) {
    let s = std::str::from_utf8(std::slice::from_raw_parts(p, n)).unwrap_or("");
    let v = &mut *std::ptr::addr_of_mut!(SWAP);
    v.clear();
    for kv in s.split(',') {
        if let Some((a, b)) = kv.split_once('=') { v.push((a.trim().to_string(), b.trim().to_string())); }
    }
}

#[no_mangle]
pub extern "C" fn model(gid: u32, pal_gid: u32, pal_off: u32) -> usize {
    st().out.clear();
    let Some(b) = find(gid) else { return 0 };
    let pal_override: Option<Vec<u16>> = if pal_gid == 0xffff_ffff { None } else {
        find(pal_gid).and_then(|p| {
            if u32_(&p, 0x1c) == 0 { return None; }
            let pe = u32_(&p, 0x20) as usize;
            let po = u32_(&p, pe + 4) as usize + pal_off as usize;
            let ps = (u32_(&p, pe + 8) as usize).saturating_sub(pal_off as usize).max(32);
            Some((0..ps / 2).map(|q| u16_(&p, po + q * 2) as u16).collect())
        })
    };
    let mut blob = Blob { bin: Vec::new() };
    let mut j = String::from("{");
    if decode(&b, pal_override.as_deref(), &mut blob, &mut j).is_none() { return 0; }
    j.push('}');
    finish(j, blob)
}

fn decode(b: &[u8], pal_override: Option<&[u16]>, blob: &mut Blob, j: &mut String) -> Option<()> {
    let shift = u32_(b, 0) & 0xff;
    let shift = shift.min(12);
    let k = (1u32 << shift) as f32 / 4096.0 * UNIT;
    let bones = bones_of(b);
    let nb = bones.len();
    let (nd, od) = (u32_(b, 0xc) as usize, u32_(b, 0x10) as usize);
    let (nt, ot) = (u32_(b, 0x14) as usize, u32_(b, 0x18) as usize);
    let (np, op) = (u32_(b, 0x1c) as usize, u32_(b, 0x20) as usize);
    let (nm, om) = (u32_(b, 0x24) as usize, u32_(b, 0x28) as usize);
    let tmap = u32_(b, 0x2c) as usize;
    if nd > 4096 || nt > 1024 || np > 1024 || nm > 1024 { return None; }
    let rest_m = rest(&bones);

    // materials
    struct Mat { name: String, tex: u32, pal: u32, sc: [f32; 2], tr: [f32; 2], texparam: u32, polyattr: u32, difamb: u32, speemi: u32 }
    let mut mats: Vec<Mat> = Vec::new();
    for i in 0..nm {
        let e = om + i * 48;
        mats.push(Mat {
            name: cstr(b, u32_(b, e) as usize),
            tex: u32_(b, e + 4),
            pal: u32_(b, e + 8),
            sc: [s32_(b, e + 12) as f32 / 4096.0, s32_(b, e + 16) as f32 / 4096.0],
            tr: [s32_(b, e + 24) as f32 / 4096.0, s32_(b, e + 28) as f32 / 4096.0],
            texparam: u32_(b, e + 32),
            polyattr: u32_(b, e + 36),
            difamb: u32_(b, e + 40),
            speemi: u32_(b, e + 44),
        });
    }
    // texture swaps by name
    let swap = unsafe { &*std::ptr::addr_of!(SWAP) };
    if !swap.is_empty() {
        let tname = |i: usize| cstr(b, u32_(b, ot + i * 20) as usize);
        let pname = |i: usize| cstr(b, u32_(b, op + i * 16) as usize);
        for m in mats.iter_mut() {
            let ti = (m.tex & 0xffff) as usize;
            if ti >= nt { continue; }
            let cur = tname(ti);
            if let Some((_, to)) = swap.iter().find(|(f, _)| *f == cur) {
                if let Some(nti) = (0..nt).find(|&i| tname(i) == *to) {
                    m.tex = nti as u32;
                    if let Some(npi) = (0..np).find(|&i| pname(i) == format!("{}_pl", to)) { m.pal = npi as u32; }
                }
            }
        }
    }
    // textures, per texture/palette pair
    let mut tex_json = String::from("[");
    let mut tex_ids: HashMap<(u32, u32), usize> = HashMap::new();
    let mut tex_info: Vec<(usize, usize)> = Vec::new();
    let mut mat_tex = vec![-1i32; nm];
    for (mi, m) in mats.iter().enumerate() {
        if (m.tex & 0xffff) as usize >= nt || m.tex == 0xffff_ffff { continue; }
        let ti = m.tex & 0xffff;
        let key = (ti, m.pal);
        if let Some(&t) = tex_ids.get(&key) { mat_tex[mi] = t as i32; continue; }
        let e = ot + ti as usize * 20;
        let name = cstr(b, u32_(b, e) as usize);
        let off = u32_(b, e + 4) as usize;
        let size = u32_(b, e + 8) as usize;
        let par = u32_(b, e + 16);
        let mut w = u16_(b, e + 12) as usize;
        let mut h = u16_(b, e + 14) as usize;
        if w == 0 { w = 8 << ((par >> 20) & 7); }
        if h == 0 { h = 8 << ((par >> 23) & 7); }
        let fmt = (par >> 26) & 7;
        let c0t = (par >> 29) & 1 != 0;
        let size = if fmt == 5 { size + size / 2 } else { size };
        if w > 1024 || h > 1024 || off + size > b.len() { continue; }
        let mut pal: Vec<u16> = Vec::new();
        if let Some(p) = pal_override {
            pal.extend_from_slice(p);
        } else if m.pal != 0xffff_ffff && ((m.pal & 0xffff) as usize) < np {
            let pe = op + (m.pal & 0xffff) as usize * 16;
            let po = u32_(b, pe + 4) as usize;
            let ps = u32_(b, pe + 8) as usize;
            if po + ps <= b.len() {
                for q in 0..ps / 2 { pal.push(u16_(b, po + q * 2) as u16); }
            }
        }
        let (px, alpha) = decode_tex(fmt, w, h, &b[off..off + size], &pal, c0t);
        let o = blob.put(&px);
        if !tex_info.is_empty() { tex_json.push(','); }
        let _ = write!(tex_json, "{{\"name\":\"{}\",\"w\":{},\"h\":{},\"fmt\":{},\"alpha\":{},\"off\":{}}}", name, w, h, fmt, alpha, o);
        tex_ids.insert(key, tex_info.len());
        mat_tex[mi] = tex_info.len() as i32;
        tex_info.push((w, h));
    }
    tex_json.push(']');

    // geometry, one mesh per material, in the order the bones draw them
    let mut meshes: Vec<Mesh> = (0..nm.max(1)).map(|_| Mesh::default()).collect();
    let mut order: Vec<usize> = Vec::new();
    let mut weighted = 0usize;
    let mut pairs: Vec<(usize, usize)> = Vec::new();
    for bn in &bones { pairs.extend_from_slice(&bn.pairs); }
    for &(mi, d) in &pairs {
        if d >= nd || mi >= meshes.len() { continue; }
        if !order.contains(&mi) { order.push(mi); }
        let (tw, th) = if mat_tex.get(mi).copied().unwrap_or(-1) >= 0 { tex_info[mat_tex[mi] as usize] } else { (1, 1) };
        let mat = mats.get(mi);
        let (sc, tr) = mat.map(|m| (m.sc, m.tr)).unwrap_or(([1.0, 1.0], [0.0, 0.0]));
        let sc = [if sc[0] == 0.0 { 1.0 } else { sc[0] }, if sc[1] == 0.0 { 1.0 } else { sc[1] }];
        let hdr = u32_(b, od + d * 8 + 4) as usize;
        let nslot = (u32_(b, hdr) as usize).min(32);
        let slots_o = u32_(b, hdr + 4) as usize;
        let slot_bone = |sl: usize| -> u8 {
            if sl >= nslot { return 0; }
            let m = *b.get(slots_o + sl).unwrap_or(&0) as usize;
            let t = u16_(b, tmap + m * 2) as usize;
            if t < nb { t as u8 } else { 0xff }
        };
        let size = u32_(b, hdr + 8) as usize;
        let mut o = u32_(b, hdr + 12) as usize;
        let end = (o + size).min(b.len());
        let mesh = &mut meshes[mi];
        let mut cur = V { c: [255, 255, 255], ..Default::default() };
        cur.bone = slot_bone(0);
        if let Some(m) = mat {
            if m.difamb & 0x8000 != 0 { cur.c = c555(m.difamb & 0x7fff); }
        }
        let mut raw = [0i32; 3];
        let mut prim = 0u32;
        let mut strip: Vec<V> = Vec::new();
        while o + 4 <= end {
            let w = u32_(b, o);
            o += 4;
            for q in 0..4 {
                let c = (w >> (q * 8)) & 0xff;
                let n = gx_params(c);
                let p0 = u32_(b, o);
                let p1 = u32_(b, o + 4);
                o += n * 4;
                let s10 = |x: u32| -> i32 { let x = (x & 1023) as i32; if x & 0x200 != 0 { x - 1024 } else { x } };
                let lo = |x: u32| (x & 0xffff) as u16 as i16 as i32;
                let hi = |x: u32| (x >> 16) as u16 as i16 as i32;
                let mut vtx = true;
                match c {
                    0x14 => { cur.bone = slot_bone((p0 & 31) as usize); vtx = false; }
                    0x20 => { cur.c = c555(p0 & 0x7fff); vtx = false; }
                    0x21 => {
                        cur.n = [s10(p0) as f32 / 512.0, s10(p0 >> 10) as f32 / 512.0, s10(p0 >> 20) as f32 / 512.0];
                        mesh.has_normal = true;
                        vtx = false;
                    }
                    0x22 => {
                        let s = lo(p0) as f32 / 16.0;
                        let t = hi(p0) as f32 / 16.0;
                        cur.uv = [(s * sc[0] + tr[0]) / tw as f32, (t * sc[1] + tr[1]) / th as f32];
                        vtx = false;
                    }
                    0x23 => raw = [lo(p0), hi(p0), lo(p1)],
                    0x24 => raw = [s10(p0) << 6, s10(p0 >> 10) << 6, s10(p0 >> 20) << 6],
                    0x25 => { raw[0] = lo(p0); raw[1] = hi(p0); }
                    0x26 => { raw[0] = lo(p0); raw[2] = hi(p0); }
                    0x27 => { raw[1] = lo(p0); raw[2] = hi(p0); }
                    0x28 => { raw[0] += s10(p0); raw[1] += s10(p0 >> 10); raw[2] += s10(p0 >> 20); }
                    0x40 => { prim = p0 & 3; strip.clear(); vtx = false; }
                    0x41 => { strip.clear(); vtx = false; }
                    _ => vtx = false,
                }
                if !vtx { continue; }
                cur.p = [raw[0] as f32 * k, raw[1] as f32 * k, raw[2] as f32 * k];
                let mut v = cur;
                if v.bone == 0xff { weighted += 1; v.bone = 0; }
                strip.push(v);
                let l = strip.len();
                match prim {
                    0 => if l == 3 { mesh.tri(&strip[0], &strip[1], &strip[2]); strip.clear(); },
                    1 => if l == 4 {
                        mesh.tri(&strip[0], &strip[1], &strip[2]);
                        mesh.tri(&strip[0], &strip[2], &strip[3]);
                        strip.clear();
                    },
                    2 => if l >= 3 {
                        let i = l - 3;
                        if i & 1 == 0 { mesh.tri(&strip[i], &strip[i + 1], &strip[i + 2]); }
                        else { mesh.tri(&strip[i + 1], &strip[i], &strip[i + 2]); }
                    },
                    _ => if l >= 4 && l % 2 == 0 {
                        let i = l - 4;
                        mesh.tri(&strip[i], &strip[i + 1], &strip[i + 3]);
                        mesh.tri(&strip[i], &strip[i + 3], &strip[i + 2]);
                    },
                }
            }
        }
    }

    let _ = write!(j, "\"shift\":{},\"weighted\":{},\"bones\":[", shift, weighted);
    for (i, bn) in bones.iter().enumerate() {
        if i > 0 { j.push(','); }
        let _ = write!(j, "{{\"name\":\"{}\",\"parent\":{},\"flags\":{},\"rest\":[", bn.name, bn.parent, bn.flags);
        for (q, x) in rest_m[i].iter().enumerate() {
            if q > 0 { j.push(','); }
            let _ = write!(j, "{}", x);
        }
        j.push_str("]}");
    }
    let _ = write!(j, "],\"textures\":{},\"meshes\":[", tex_json);
    let mut first = true;
    for &mi in &order {
        let m = &meshes[mi];
        let n = m.v.len();
        if n == 0 { continue; }
        let mut pos = Vec::with_capacity(n * 3);
        let mut prest = Vec::with_capacity(n * 3);
        let mut uv = Vec::with_capacity(n * 2);
        let mut col = Vec::with_capacity(n * 4);
        let mut nrm = Vec::with_capacity(n * 3);
        let mut nrest = Vec::with_capacity(n * 3);
        let mut bone = Vec::with_capacity(n);
        for v in &m.v {
            pos.extend_from_slice(&v.p);
            let r = &rest_m[(v.bone as usize).min(nb.max(1) - 1).min(rest_m.len().saturating_sub(1))];
            prest.extend_from_slice(&xf(r, v.p));
            uv.extend_from_slice(&v.uv);
            col.extend_from_slice(&[v.c[0], v.c[1], v.c[2], 255]);
            nrm.extend_from_slice(&v.n);
            nrest.extend_from_slice(&xn(r, v.n));
            bone.push(v.bone);
        }
        let po = blob.f32s(&pos);
        let pr = blob.f32s(&prest);
        let uo = blob.f32s(&uv);
        let co = blob.put(&col);
        let (no, nr) = if m.has_normal { (blob.f32s(&nrm) as i64, blob.f32s(&nrest) as i64) } else { (-1, -1) };
        let bo = blob.put(&bone);
        if !first { j.push(','); }
        first = false;
        let mt = &mats[mi];
        let _ = write!(
            j,
            "{{\"mat\":\"{}\",\"tex\":{},\"texparam\":{},\"polyattr\":{},\"difamb\":{},\"speemi\":{},\"count\":{},\"pos\":{},\"prest\":{},\"uv\":{},\"col\":{},\"nrm\":{},\"nrest\":{},\"bone\":{}}}",
            mt.name, mat_tex.get(mi).copied().unwrap_or(-1), mt.texparam, mt.polyattr, mt.difamb, mt.speemi, n, po, pr, uo, co, no, nr, bo
        );
    }
    j.push(']');
    Some(())
}
