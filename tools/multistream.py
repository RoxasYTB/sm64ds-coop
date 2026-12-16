#!/usr/bin/env python3
"""Grid view of every test display (Xvfb :90-:97 parallel tests, :98 coop pair) at
http://127.0.0.1:8099/ . One ffmpeg at 4 fps per live display (light on CPU/GPU).
Labels come from test/par/s<N>/label (written by partest.sh)."""
import subprocess, threading, http.server, socketserver, time, os, json, glob
P = "/home/yohan/Projets/sm64ds-coop/test/par"
DPYS = {n: (566, 440) for n in range(90, 98)}
DPYS[98] = (524, 440)
frames, procs = {}, {}

def alive(n):
    return os.path.exists(f"/tmp/.X11-unix/X{n}")

def grab(n):
    w, h = DPYS[n]
    while True:
        if not alive(n):
            frames.pop(n, None); time.sleep(2); continue
        size = "1024x768"
        p = subprocess.Popen(["nice", "-n", "15", "ffmpeg", "-loglevel", "error", "-f", "x11grab", "-framerate", "8",
                              "-video_size", size, "-i", f":{n}", "-vf", f"crop={w}:{h}:0:0", "-q:v", "6",
                              "-f", "image2pipe", "-c:v", "mjpeg", "-"], stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)
        buf = b""
        while True:
            d = p.stdout.read(32768)
            if not d: break
            buf += d
            while True:
                s = buf.find(b"\xff\xd8"); e = buf.find(b"\xff\xd9", s + 2)
                if s < 0 or e < 0: break
                frames[n] = buf[s:e + 2]; buf = buf[e + 2:]
        frames.pop(n, None); time.sleep(2)

PAGE = b"""<!doctype html><html><head><meta charset="utf-8"><title>Coop Tests</title>
<style>body{margin:0;background:#111;color:#eee;font-family:sans-serif}
#g{display:flex;flex-wrap:wrap;gap:8px;padding:8px;justify-content:center}
.t{background:#1c1c1c;border:2px solid #333;border-radius:6px;padding:4px;text-align:center}
.t img{display:block;image-rendering:pixelated}
.t b{display:block;font-size:13px;margin:3px}.CRASH{border-color:#d33}.OK{border-color:#3a3}
h1{font-size:15px;text-align:center;margin:8px;opacity:.7}</style></head><body>
<h1 id="h">tests en cours</h1><div id="g"></div><script>
const g=document.getElementById('g'),tiles={};
async function tick(){try{const s=await (await fetch('/status')).json();
 for(const k in tiles) if(!(k in s)){tiles[k].remove();delete tiles[k];}
 for(const k in s){let t=tiles[k];if(!t){t=document.createElement('div');t.className='t';
  t.innerHTML='<b></b><img>';g.appendChild(t);tiles[k]=t;}
  t.querySelector('b').textContent=s[k].label;t.className='t '+s[k].res;
  t.querySelector('img').src='/f/'+k+'?'+Date.now();}
 const n=Object.keys(s).length||1,W=innerWidth-20,H=innerHeight-50;let best=0,bw=0;
 for(let c=1;c<=n;c++){const r=Math.ceil(n/c);const w=Math.min(W/c-14,(H/r-30)*566/440);if(w>bw){bw=w;best=c;}}
 for(const k in tiles){const im=tiles[k].querySelector('img');im.style.width=Math.floor(bw)+'px';}
 document.getElementById('h').textContent=Object.keys(s).length+' test(s) en direct';}catch(e){}
 setTimeout(tick,300);}
tick();</script></body></html>"""

class Hd(http.server.BaseHTTPRequestHandler):
    def log_message(self, *a): pass
    def do_GET(self):
        if self.path == "/":
            self.send_response(200); self.send_header("Content-Type", "text/html"); self.end_headers(); self.wfile.write(PAGE); return
        if self.path == "/status":
            s = {}
            for n in sorted(frames):
                lab = f":{n}" if n != 98 else "paire coop (hôte | invité)"
                res = ""
                try: lab = open(f"{P}/s{n}/label").read().strip() or lab
                except OSError: pass
                try: res = open(f"{P}/s{n}/result").read().strip()
                except OSError: pass
                s[n] = {"label": (lab + (" — " + res if res else ""))[:80], "res": res}
            b = json.dumps(s).encode()
            self.send_response(200); self.send_header("Content-Type", "application/json"); self.end_headers(); self.wfile.write(b); return
        if self.path.startswith("/f/"):
            f = frames.get(int(self.path[3:].split("?")[0]), b"")
            self.send_response(200); self.send_header("Content-Type", "image/jpeg"); self.send_header("Cache-Control", "no-store")
            self.end_headers(); self.wfile.write(f); return
        self.send_error(404)

class S(socketserver.ThreadingMixIn, http.server.HTTPServer):
    daemon_threads = True; allow_reuse_address = True
for n in DPYS: threading.Thread(target=grab, args=(n,), daemon=True).start()
S((os.environ.get("MS_HOST", "127.0.0.1"), 8099), Hd).serve_forever()
