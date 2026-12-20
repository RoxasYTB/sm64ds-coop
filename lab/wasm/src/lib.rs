//! levelcore: SM64DS level decoder for the Coop Lab (wasm32, no bindgen).
//!
//! JS protocol: `alloc(n)` gives a buffer, JS copies the ROM into it and calls
//! `set_rom(ptr, len)` (the core keeps it). Every other call writes its result
//! into one output buffer read through `out_ptr()` / `out_len()`.
//!   stages()            -> JSON  [{"name","kcl","bmd"}...]
//!   detect(ptr, len)    -> JSON  ["bombhei_map", ...] stages whose KCL is in that RAM
//!   load(i)             -> blob  u32 json_len, json, then 4-aligned binary chunks
//!                                (json offsets are from the start of the binary part,
//!                                 i.e. blob offset (4 + json_len + 3) & !3)
//! Units: everything comes out in game units (player mPos / 4096).
//!   BMD vertex = fx16 / 4096 * 2^scale_shift * 1000
//!   KCL point  = s32 / 64, normals s16 / 1024, prism length s32 / 65536

use std::collections::HashMap;
use std::fmt::Write;

mod model;

pub(crate) struct File {
    pub(crate) path: String,
    pub(crate) start: usize,
    pub(crate) end: usize,
    /// the game's file id: FAT id below 0x8000, archived files from 0x8000 up
    /// (g_archive_table: archive first id + index in the NARC)
    pub(crate) gid: u32,
}

struct Stage {
    name: String,
    kcl: Option<usize>, // index in files
    bmd: Option<usize>,
}

pub(crate) struct State {
    pub(crate) rom: Vec<u8>,
    pub(crate) files: Vec<File>,
    pub(crate) by_gid: HashMap<u32, usize>,
    pub(crate) by_path: HashMap<String, usize>,
    stages: Vec<Stage>,
    samples: Vec<([u8; 32], [u8; 32])>, // per stage (0-filled when no kcl)
    pub(crate) out: Vec<u8>,
}

static mut STATE: Option<State> = None;

pub(crate) fn st() -> &'static mut State {
    unsafe {
        let s = &mut *std::ptr::addr_of_mut!(STATE);
        s.get_or_insert_with(|| State {
            rom: Vec::new(), files: Vec::new(), by_gid: HashMap::new(), by_path: HashMap::new(),
            stages: Vec::new(), samples: Vec::new(), out: Vec::new(),
        })
    }
}

#[inline]
pub(crate) fn u16_(d: &[u8], o: usize) -> u32 {
    if o + 2 > d.len() { return 0; }
    d[o] as u32 | (d[o + 1] as u32) << 8
}
#[inline]
pub(crate) fn u32_(d: &[u8], o: usize) -> u32 {
    if o + 4 > d.len() { return 0; }
    u32::from_le_bytes([d[o], d[o + 1], d[o + 2], d[o + 3]])
}
#[inline]
pub(crate) fn s16_(d: &[u8], o: usize) -> i32 { u16_(d, o) as u16 as i16 as i32 }
#[inline]
pub(crate) fn s32_(d: &[u8], o: usize) -> i32 { u32_(d, o) as i32 }

pub(crate) fn cstr(d: &[u8], mut o: usize) -> String {
    let mut s = String::new();
    while o < d.len() && d[o] != 0 && s.len() < 64 {
        let c = d[o];
        if c == b'"' || c == b'\\' || c < 32 { s.push('_'); } else { s.push(c as char); }
        o += 1;
    }
    s
}

// ---------------- exports: memory ----------------

#[no_mangle]
pub extern "C" fn alloc(n: usize) -> *mut u8 {
    let mut v: Vec<u8> = Vec::with_capacity(n.max(1));
    let p = v.as_mut_ptr();
    std::mem::forget(v);
    p
}

#[no_mangle]
pub unsafe extern "C" fn dealloc(p: *mut u8, n: usize) {
    drop(Vec::from_raw_parts(p, 0, n.max(1)));
}

#[no_mangle]
pub extern "C" fn out_ptr() -> *const u8 { st().out.as_ptr() }
#[no_mangle]
pub extern "C" fn out_len() -> usize { st().out.len() }

// ---------------- NDS filesystem ----------------

fn walk(rom: &[u8], fnt: usize, fat: usize, out: &mut Vec<File>, id: u32, path: &str, depth: u32) {
    if depth > 16 { return; }
    let e = fnt + ((id & 0xfff) as usize) * 8;
    let mut off = fnt + u32_(rom, e) as usize;
    let mut fid = u16_(rom, e + 4) as usize;
    loop {
        if off >= rom.len() { return; }
        let l = rom[off] as usize;
        off += 1;
        if l == 0 { break; }
        let n = (l & 0x7f).min(rom.len().saturating_sub(off));
        let name: String = rom[off..off + n].iter().map(|&c| c as char).collect();
        off += n;
        if l & 0x80 != 0 {
            let sub = u16_(rom, off);
            off += 2;
            walk(rom, fnt, fat, out, sub, &format!("{}{}/", path, name), depth + 1);
        } else {
            let s = u32_(rom, fat + fid * 8) as usize;
            let en = u32_(rom, fat + fid * 8 + 4) as usize;
            if s <= en && en <= rom.len() {
                out.push(File { path: format!("{}{}", path, name), start: s, end: en, gid: fid as u32 });
            }
            fid += 1;
        }
    }
}

/// Takes ownership of the ROM buffer (from `alloc`). Returns the number of stages.
#[no_mangle]
pub unsafe extern "C" fn set_rom(p: *mut u8, n: usize) -> i32 {
    let s = st();
    s.rom = Vec::from_raw_parts(p, n, n.max(1));
    s.files.clear();
    s.stages.clear();
    s.samples.clear();
    let rom = &s.rom;
    let fnt = u32_(rom, 0x40) as usize;
    let fat = u32_(rom, 0x48) as usize;
    if fnt >= rom.len() || fat >= rom.len() { return -1; }
    let mut files = Vec::new();
    walk(rom, fnt, fat, &mut files, 0xf000, "", 0);
    // the thirteen NARCs of g_archive_table (include/engine/file/archive_table.h)
    const ARCS: [(&str, u32); 13] = [
        ("arc0", 0x8000), ("en1", 0x8400), ("vs1", 0x8800), ("vs2", 0x8c00), ("vs3", 0x9000), ("vs4", 0x9400),
        ("c2d", 0x9800), ("ar1", 0x9c00), ("cee", 0xa000), ("cef", 0xa400), ("ceg", 0xa800), ("cei", 0xac00), ("ces", 0xb000),
    ];
    let mut arc_files = Vec::new();
    for f in &files {
        if let Some(n) = f.path.strip_prefix("ARCHIVE/").and_then(|x| x.strip_suffix(".narc")) {
            if let Some(&(_, base)) = ARCS.iter().find(|a| a.0 == n) {
                narc(rom, f.start, f.end, base, &mut arc_files);
            }
        }
    }
    files.extend(arc_files);
    let mut by_gid = HashMap::new();
    let mut by_path = HashMap::new();
    for (i, f) in files.iter().enumerate() {
        by_gid.entry(f.gid).or_insert(i);
        by_path.entry(f.path.clone()).or_insert(i);
    }
    let mut names: Vec<String> = Vec::new();
    for f in &files {
        if let Some(rest) = f.path.strip_prefix("data/stage/") {
            if let Some(slash) = rest.find('/') {
                let n = &rest[..slash];
                if !names.iter().any(|x| x == n) { names.push(n.to_string()); }
            }
        }
    }
    names.sort();
    for n in names {
        let find = |p: String| files.iter().position(|f| f.path == p);
        let kcl = find(format!("data/stage/{0}/{0}.kcl", n));
        let bmd = find(format!("data/stage/{0}/{0}_all.bmd", n));
        s.stages.push(Stage { name: n, kcl, bmd });
    }
    s.files = files;
    s.by_gid = by_gid;
    s.by_path = by_path;
    s.stages.len() as i32
}

/// Files of a NARC at rom[start..end], their game ids from `base`.
fn narc(rom: &[u8], start: usize, end: usize, base: u32, out: &mut Vec<File>) {
    let d = &rom[start..end];
    if d.len() < 0x20 || &d[..4] != b"NARC" { return; }
    let o = 0x10;
    if &d[o..o + 4] != b"BTAF" { return; }
    let fatb = o + 12;
    let o2 = o + u32_(d, o + 4) as usize;
    if o2 + 8 > d.len() || &d[o2..o2 + 4] != b"BTNF" { return; }
    let fnt = o2 + 8;
    let o3 = o2 + u32_(d, o2 + 4) as usize;
    let img = o3 + 8;
    fn rec(d: &[u8], fnt: usize, fatb: usize, img: usize, start: usize, base: u32, dir: u32, path: &str, depth: u32, out: &mut Vec<File>) {
        if depth > 16 { return; }
        let e = fnt + ((dir & 0xfff) as usize) * 8;
        let mut off = fnt + u32_(d, e) as usize;
        let mut fi = u16_(d, e + 4) as usize;
        loop {
            if off >= d.len() { return; }
            let l = d[off] as usize;
            off += 1;
            if l == 0 { break; }
            let n = (l & 0x7f).min(d.len().saturating_sub(off));
            let name: String = d[off..off + n].iter().map(|&c| c as char).collect();
            off += n;
            if l & 0x80 != 0 {
                let sub = u16_(d, off);
                off += 2;
                rec(d, fnt, fatb, img, start, base, sub, &format!("{}{}/", path, name), depth + 1, out);
            } else {
                let a = u32_(d, fatb + fi * 8) as usize;
                let b = u32_(d, fatb + fi * 8 + 4) as usize;
                if a <= b && img + b <= d.len() {
                    out.push(File { path: format!("{}{}", path, name), start: start + img + a, end: start + img + b, gid: base + fi as u32 });
                }
                fi += 1;
            }
        }
    }
    rec(d, fnt, fatb, img, start, base, 0xf000, "", 0, out);
}

/// JSON [[gid, "path"], ...] of every file, archived ones included.
#[no_mangle]
pub extern "C" fn files() -> usize {
    let s = st();
    let mut j = String::with_capacity(s.files.len() * 48);
    j.push('[');
    for (i, f) in s.files.iter().enumerate() {
        if i > 0 { j.push(','); }
        let _ = write!(j, "[{},\"{}\"]", f.gid, f.path);
    }
    j.push(']');
    s.out = j.into_bytes();
    s.out.len()
}

#[no_mangle]
pub extern "C" fn stages() -> usize {
    let s = st();
    let mut j = String::from("[");
    for (i, g) in s.stages.iter().enumerate() {
        if i > 0 { j.push(','); }
        let _ = write!(j, "{{\"name\":\"{}\",\"kcl\":{},\"bmd\":{}}}", g.name, g.kcl.is_some(), g.bmd.is_some());
    }
    j.push(']');
    s.out = j.into_bytes();
    s.out.len()
}

// ---------------- LZ10 ----------------

fn lz10(d: &[u8], o: usize) -> Option<Vec<u8>> {
    if d.len() < o + 4 || d[o] != 0x10 { return None; }
    let n = d[o + 1] as usize | (d[o + 2] as usize) << 8 | (d[o + 3] as usize) << 16;
    if n == 0 || n > 1 << 24 { return None; }
    let mut out = vec![0u8; n];
    let mut i = o + 4;
    let mut p = 0usize;
    while p < n {
        let f = *d.get(i)?;
        i += 1;
        for b in 0..8 {
            if p >= n { break; }
            if f & (0x80 >> b) != 0 {
                if i + 1 >= d.len() { return None; }
                let x = (d[i] as usize) << 8 | d[i + 1] as usize;
                i += 2;
                let len = (x >> 12) + 3;
                let disp = (x & 0xfff) + 1;
                if disp > p { return None; }
                let end = (p + len).min(n);
                while p < end { out[p] = out[p - disp]; p += 1; }
            } else {
                out[p] = *d.get(i)?;
                i += 1;
                p += 1;
            }
        }
    }
    Some(out)
}

pub(crate) fn unpack(d: &[u8]) -> Vec<u8> {
    if d.len() > 8 && &d[..4] == b"LZ77" {
        if let Some(u) = lz10(d, 4) { return u; }
    }
    d.to_vec()
}

pub(crate) fn file_data(idx: usize) -> Vec<u8> {
    let s = st();
    let f = &s.files[idx];
    unpack(&s.rom[f.start..f.end])
}

// ---------------- stage detection in RAM ----------------

fn build_samples() {
    let s = st();
    if s.samples.len() == s.stages.len() { return; }
    let mut v = Vec::new();
    for i in 0..s.stages.len() {
        let mut a = [0u8; 32];
        let mut b = [0u8; 32];
        if let Some(k) = s.stages[i].kcl {
            let d = file_data(k);
            if d.len() >= 256 {
                let oa = (d.len() / 3) & !3;
                let ob = (d.len() * 2 / 3) & !3;
                a.copy_from_slice(&d[oa..oa + 32]);
                b.copy_from_slice(&d[ob..ob + 32]);
            }
        }
        v.push((a, b));
    }
    s.samples = v;
}

/// Searches a RAM dump for the decompressed KCL of every stage.
/// Writes a JSON array of the matching stage names (usually one).
#[no_mangle]
pub unsafe extern "C" fn detect(p: *const u8, n: usize) -> usize {
    build_samples();
    let s = st();
    let ram = std::slice::from_raw_parts(p, n);
    // first word -> (stage, which sample)
    let mut map: HashMap<u32, Vec<(usize, usize)>> = HashMap::new();
    for (i, (a, b)) in s.samples.iter().enumerate() {
        if a.iter().all(|&x| x == 0) { continue; }
        map.entry(u32_(a, 0)).or_default().push((i, 0));
        map.entry(u32_(b, 0)).or_default().push((i, 1));
    }
    let mut hit = vec![[false; 2]; s.samples.len()];
    let mut o = 0;
    while o + 32 <= ram.len() {
        let w = u32_(ram, o);
        if let Some(c) = map.get(&w) {
            for &(i, k) in c {
                let smp = if k == 0 { &s.samples[i].0 } else { &s.samples[i].1 };
                if &ram[o..o + 32] == smp { hit[i][k] = true; }
            }
        }
        o += 4;
    }
    let mut j = String::from("[");
    let mut first = true;
    for (i, h) in hit.iter().enumerate() {
        if h[0] && h[1] {
            if !first { j.push(','); }
            first = false;
            let _ = write!(j, "\"{}\"", s.stages[i].name);
        }
    }
    j.push(']');
    s.out = j.into_bytes();
    s.out.len()
}

// ---------------- output blob ----------------

pub(crate) struct Blob {
    pub(crate) bin: Vec<u8>,
}
impl Blob {
    pub(crate) fn put(&mut self, b: &[u8]) -> usize {
        while self.bin.len() % 4 != 0 { self.bin.push(0); }
        let o = self.bin.len();
        self.bin.extend_from_slice(b);
        o
    }
    pub(crate) fn f32s(&mut self, v: &[f32]) -> usize {
        let mut b = Vec::with_capacity(v.len() * 4);
        for x in v { b.extend_from_slice(&x.to_le_bytes()); }
        self.put(&b)
    }
}

// ---------------- textures ----------------

#[inline]
pub(crate) fn c555(h: u32) -> [u8; 3] {
    let r = h & 31;
    let g = (h >> 5) & 31;
    let b = (h >> 10) & 31;
    [(r << 3 | r >> 2) as u8, (g << 3 | g >> 2) as u8, (b << 3 | b >> 2) as u8]
}

/// DS texture -> RGBA8 rows top first. `alpha`: 0 opaque, 1 cutout, 2 translucent.
pub(crate) fn decode_tex(fmt: u32, w: usize, h: usize, tex: &[u8], pal: &[u16], c0t: bool) -> (Vec<u8>, u32) {
    let mut px = vec![0u8; w * h * 4];
    let pc = |k: usize| -> u32 { *pal.get(k).unwrap_or(&0) as u32 };
    let tb = |k: usize| -> u8 { *tex.get(k).unwrap_or(&0) };
    let mut put = |p: usize, c: [u8; 3], a: u8| {
        px[p * 4] = c[0];
        px[p * 4 + 1] = c[1];
        px[p * 4 + 2] = c[2];
        px[p * 4 + 3] = a;
    };
    let mut alpha = 0u32;
    match fmt {
        1 => {
            alpha = 2;
            for p in 0..w * h { let o = tb(p) as usize; put(p, c555(pc(o & 31)), (((o >> 5) * 255) / 7) as u8); }
        }
        6 => {
            alpha = 2;
            for p in 0..w * h { let o = tb(p) as usize; put(p, c555(pc(o & 7)), (((o >> 3) * 255) / 31) as u8); }
        }
        2 | 3 | 4 => {
            if c0t { alpha = 1; }
            for p in 0..w * h {
                let o = match fmt {
                    2 => (tb(p >> 2) >> ((p & 3) * 2)) & 3,
                    3 => (tb(p >> 1) >> ((p & 1) * 4)) & 15,
                    _ => tb(p),
                } as usize;
                put(p, c555(pc(o)), if o == 0 && c0t { 0 } else { 255 });
            }
        }
        7 => {
            alpha = 1;
            for p in 0..w * h {
                let o = u16_(tex, p * 2);
                put(p, c555(o), if o & 0x8000 != 0 { 255 } else { 0 });
            }
        }
        5 => {
            alpha = 1;
            let bw = w >> 2;
            let pidx0 = (w * h) >> 2;
            let mix = |a: u32, b: u32, wa: u32, wb: u32, s: u32| -> [u8; 3] {
                let (x, y) = (c555(a), c555(b));
                [0, 1, 2].map(|k| ((x[k] as u32 * wa + y[k] as u32 * wb) / s) as u8)
            };
            for by in 0..(h >> 2) {
                for bx in 0..bw {
                    let blk = by * bw + bx;
                    let word = u32_(tex, blk * 4);
                    let pi = u16_(tex, pidx0 + blk * 2);
                    let po = ((pi & 0x3fff) * 2) as usize;
                    let mode = pi >> 14;
                    let c0 = pc(po);
                    let c1 = pc(po + 1);
                    let mut cs = [(c555(c0), 255u8), (c555(c1), 255), ([0; 3], 0), ([0; 3], 0)];
                    match mode {
                        0 => cs[2] = (c555(pc(po + 2)), 255),
                        1 => cs[2] = (mix(c0, c1, 1, 1, 2), 255),
                        2 => { cs[2] = (c555(pc(po + 2)), 255); cs[3] = (c555(pc(po + 3)), 255); }
                        _ => { cs[2] = (mix(c0, c1, 5, 3, 8), 255); cs[3] = (mix(c0, c1, 3, 5, 8), 255); }
                    }
                    for y in 0..4 {
                        for x in 0..4 {
                            let c = cs[((word >> ((y * 4 + x) * 2)) & 3) as usize];
                            put((by * 4 + y) * w + bx * 4 + x, c.0, c.1);
                        }
                    }
                }
            }
        }
        _ => {
            for p in 0..w * h { put(p, [255, 255, 255], 255); }
        }
    }
    // a cutout texture without any transparent texel is opaque
    if alpha == 1 && px.chunks(4).all(|c| c[3] == 255) { alpha = 0; }
    (px, alpha)
}

// ---------------- BMD ----------------

#[derive(Clone, Copy, Default)]
struct V {
    p: [f32; 3],
    uv: [f32; 2],
    c: [u8; 3],
    n: [f32; 3],
}

#[derive(Default)]
struct Mesh {
    pos: Vec<f32>,
    uv: Vec<f32>,
    col: Vec<u8>,
    nrm: Vec<f32>,
    has_normal: bool,
}
impl Mesh {
    fn push(&mut self, v: &V) {
        self.pos.extend_from_slice(&v.p);
        self.uv.extend_from_slice(&v.uv);
        self.col.extend_from_slice(&[v.c[0], v.c[1], v.c[2], 255]);
        self.nrm.extend_from_slice(&v.n);
    }
    fn tri(&mut self, a: &V, b: &V, c: &V) { self.push(a); self.push(b); self.push(c); }
}

pub(crate) fn gx_params(c: u32) -> usize {
    match c {
        0x10 | 0x12 | 0x13 | 0x14 => 1,
        0x16 | 0x18 => 16,
        0x17 | 0x19 => 12,
        0x1a => 9,
        0x1b | 0x1c => 3,
        0x20..=0x2b => if c == 0x23 { 2 } else { 1 },
        0x30..=0x33 => 1,
        0x34 => 32,
        0x40 => 1,
        0x50 | 0x60 => 1,
        0x70 => 3,
        0x71 => 2,
        0x72 => 1,
        _ => 0,
    }
}

struct MatInfo {
    name: String,
    tex: u32,
    pal: u32,
    sc: [f32; 2],
    tr: [f32; 2],
    texparam: u32,
    polyattr: u32,
    difamb: u32,
}

fn decode_bmd(b: &[u8], blob: &mut Blob, j: &mut String) -> Option<()> {
    let shift = u32_(b, 0).min(8);
    let k = (1u32 << shift) as f32 * 1000.0 / 4096.0;
    let (nb, ob) = (u32_(b, 4) as usize, u32_(b, 8) as usize);
    let (nd, od) = (u32_(b, 0xc) as usize, u32_(b, 0x10) as usize);
    let (nt, ot) = (u32_(b, 0x14) as usize, u32_(b, 0x18) as usize);
    let (np, op) = (u32_(b, 0x1c) as usize, u32_(b, 0x20) as usize);
    let (nm, om) = (u32_(b, 0x24) as usize, u32_(b, 0x28) as usize);
    if nb > 1024 || nd > 4096 || nt > 1024 || np > 1024 || nm > 1024 { return None; }
    let mut mats = Vec::new();
    for i in 0..nm {
        let e = om + i * 48;
        mats.push(MatInfo {
            name: cstr(b, u32_(b, e) as usize),
            tex: u32_(b, e + 4),
            pal: u32_(b, e + 8),
            sc: [s32_(b, e + 12) as f32 / 4096.0, s32_(b, e + 16) as f32 / 4096.0],
            tr: [s32_(b, e + 24) as f32 / 4096.0, s32_(b, e + 28) as f32 / 4096.0],
            texparam: u32_(b, e + 32),
            polyattr: u32_(b, e + 36),
            difamb: u32_(b, e + 40),
        });
    }
    // display list -> material, through the bones
    let mut dl_mat = vec![usize::MAX; nd];
    for i in 0..nb {
        let e = ob + i * 64;
        let n = u32_(b, e + 0x30) as usize;
        let om_ = u32_(b, e + 0x34) as usize;
        let od_ = u32_(b, e + 0x38) as usize;
        for q in 0..n.min(256) {
            let m = *b.get(om_ + q)? as usize;
            let d = *b.get(od_ + q)? as usize;
            if d < nd && m < nm { dl_mat[d] = m; }
        }
    }
    // textures (decoded per texture/palette pair)
    let mut tex_json = String::from("[");
    let mut tex_ids: HashMap<(u32, u32), usize> = HashMap::new();
    let mut tex_count = 0usize;
    let mut tex_info = Vec::new(); // (w, h)
    let mut mat_tex = vec![-1i32; nm];
    for (mi, m) in mats.iter().enumerate() {
        if m.tex == 0xffffffff || (m.tex as usize) >= nt { continue; }
        let key = (m.tex, m.pal);
        if let Some(&t) = tex_ids.get(&key) { mat_tex[mi] = t as i32; continue; }
        let e = ot + m.tex as usize * 20;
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
        // 4x4: the size covers the texels only, the palette indices follow (size / 2)
        let size = if fmt == 5 { size + size / 2 } else { size };
        if w > 1024 || h > 1024 || off + size > b.len() { continue; }
        let mut pal: Vec<u16> = Vec::new();
        if m.pal != 0xffffffff && (m.pal as usize) < np {
            let pe = op + m.pal as usize * 16;
            let po = u32_(b, pe + 4) as usize;
            let ps = u32_(b, pe + 8) as usize;
            if po + ps <= b.len() {
                for q in 0..ps / 2 { pal.push(u16_(b, po + q * 2) as u16); }
            }
        }
        let (px, alpha) = decode_tex(fmt, w, h, &b[off..off + size], &pal, c0t);
        let o = blob.put(&px);
        if tex_count > 0 { tex_json.push(','); }
        let _ = write!(tex_json, "{{\"name\":\"{}\",\"w\":{},\"h\":{},\"fmt\":{},\"alpha\":{},\"off\":{}}}", name, w, h, fmt, alpha, o);
        tex_ids.insert(key, tex_count);
        tex_info.push((w, h));
        mat_tex[mi] = tex_count as i32;
        tex_count += 1;
    }
    tex_json.push(']');

    // geometry, one mesh per material
    let mut meshes: Vec<Mesh> = (0..nm.max(1)).map(|_| Mesh::default()).collect();
    for d in 0..nd {
        let mi = if dl_mat[d] == usize::MAX { 0 } else { dl_mat[d] };
        if mi >= meshes.len() { continue; }
        let (tw, th) = if mat_tex.get(mi).copied().unwrap_or(-1) >= 0 { tex_info[mat_tex[mi] as usize] } else { (1, 1) };
        let mat = mats.get(mi);
        let (sc, tr) = mat.map(|m| (m.sc, m.tr)).unwrap_or(([1.0, 1.0], [0.0, 0.0]));
        let sc = [if sc[0] == 0.0 { 1.0 } else { sc[0] }, if sc[1] == 0.0 { 1.0 } else { sc[1] }];
        let mesh = &mut meshes[mi];
        let hdr = u32_(b, od + d * 8 + 4) as usize;
        let size = u32_(b, hdr + 8) as usize;
        let mut o = u32_(b, hdr + 12) as usize;
        let end = (o + size).min(b.len());
        let mut cur = V { c: [255, 255, 255], ..Default::default() };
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
                strip.push(cur);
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
    let _ = write!(j, "\"shift\":{},\"textures\":{},\"meshes\":[", shift, tex_json);
    let mut first = true;
    for (mi, m) in meshes.iter().enumerate() {
        let n = m.pos.len() / 3;
        if n == 0 { continue; }
        let po = blob.f32s(&m.pos);
        let uo = blob.f32s(&m.uv);
        let co = blob.put(&m.col);
        let no = if m.has_normal { blob.f32s(&m.nrm) as i64 } else { -1 };
        if !first { j.push(','); }
        first = false;
        let (name, texparam, polyattr, difamb) = mats.get(mi).map(|m| (m.name.clone(), m.texparam, m.polyattr, m.difamb)).unwrap_or_default();
        let _ = write!(
            j,
            "{{\"mat\":\"{}\",\"tex\":{},\"texparam\":{},\"polyattr\":{},\"difamb\":{},\"count\":{},\"pos\":{},\"uv\":{},\"col\":{},\"nrm\":{}}}",
            name, mat_tex.get(mi).copied().unwrap_or(-1), texparam, polyattr, difamb, n, po, uo, co, no
        );
    }
    j.push(']');
    Some(())
}

// ---------------- KCL ----------------

fn decode_kcl(d: &[u8], blob: &mut Blob, j: &mut String) {
    let po = u32_(d, 0) as usize;
    let no = u32_(d, 4) as usize;
    let pr = u32_(d, 8) as usize + 0x10;
    let oc = u32_(d, 12) as usize;
    let nprism = if oc > pr { (oc - pr) / 16 } else { 0 };
    let pt = |i: usize| -> [f64; 3] {
        let o = po + i * 12;
        [s32_(d, o) as f64 / 64.0, s32_(d, o + 4) as f64 / 64.0, s32_(d, o + 8) as f64 / 64.0]
    };
    let nr = |i: usize| -> [f64; 3] {
        let o = no + i * 6;
        [s16_(d, o) as f64 / 1024.0, s16_(d, o + 2) as f64 / 1024.0, s16_(d, o + 4) as f64 / 1024.0]
    };
    let cross = |a: [f64; 3], b: [f64; 3]| [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]];
    let dot = |a: [f64; 3], b: [f64; 3]| a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
    let mut pos: Vec<f32> = Vec::with_capacity(nprism * 9);
    let mut types: Vec<u8> = Vec::with_capacity(nprism * 2);
    for i in 0..nprism {
        let e = pr + i * 16;
        let len = s32_(d, e) as f64 / 65536.0;
        let p = pt(u16_(d, e + 4) as usize);
        let f = nr(u16_(d, e + 6) as usize);
        let (n1, n2, n3) = (nr(u16_(d, e + 8) as usize), nr(u16_(d, e + 10) as usize), nr(u16_(d, e + 12) as usize));
        let ca = cross(n1, f);
        let cb = cross(n2, f);
        let (da, db) = (dot(ca, n3), dot(cb, n3));
        if da.abs() < 1e-6 || db.abs() < 1e-6 { continue; }
        let v2: Vec<f64> = (0..3).map(|q| p[q] + cb[q] * (len / db)).collect();
        let v3: Vec<f64> = (0..3).map(|q| p[q] + ca[q] * (len / da)).collect();
        if v2.iter().chain(v3.iter()).any(|x| !x.is_finite() || x.abs() > 1e6) { continue; }
        for q in 0..3 { pos.push(p[q] as f32); }
        for q in 0..3 { pos.push(v2[q] as f32); }
        for q in 0..3 { pos.push(v3[q] as f32); }
        types.extend_from_slice(&(u16_(d, e + 14) as u16).to_le_bytes());
    }
    let ntri = pos.len() / 9;
    let o = blob.f32s(&pos);
    let t = blob.put(&types);
    let _ = write!(j, "\"kcl\":{{\"tris\":{},\"pos\":{},\"types\":{}}}", ntri, o, t);
}

/// Decodes stage `i` (BMD + KCL). Returns the blob length (0 on error).
#[no_mangle]
pub extern "C" fn load(i: usize) -> usize {
    let s = st();
    if i >= s.stages.len() { s.out.clear(); return 0; }
    let (name, bmd, kcl) = (s.stages[i].name.clone(), s.stages[i].bmd, s.stages[i].kcl);
    let mut blob = Blob { bin: Vec::new() };
    let mut j = format!("{{\"name\":\"{}\",", name);
    if let Some(bi) = bmd {
        let d = file_data(bi);
        if decode_bmd(&d, &mut blob, &mut j).is_none() { j.push_str("\"meshes\":[],\"textures\":[]"); }
    } else {
        j.push_str("\"meshes\":[],\"textures\":[]");
    }
    j.push(',');
    if let Some(ki) = kcl {
        let d = file_data(ki);
        decode_kcl(&d, &mut blob, &mut j);
    } else {
        j.push_str("\"kcl\":null");
    }
    j.push('}');
    // blob = u32 json length, json, pad, binary (offsets shifted by the header)
    let jb = j.into_bytes();
    let head = (4 + jb.len() + 3) & !3;
    // the json holds offsets relative to the binary part: JS adds `head`
    let mut out = Vec::with_capacity(head + blob.bin.len());
    out.extend_from_slice(&(jb.len() as u32).to_le_bytes());
    out.extend_from_slice(&jb);
    while out.len() < head { out.push(b' '); }
    out.extend_from_slice(&blob.bin);
    s.out = out;
    s.out.len()
}
