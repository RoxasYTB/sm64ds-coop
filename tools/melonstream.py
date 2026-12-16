#!/usr/bin/env python3
"""Live view of the test emulators (Xvfb :99) at http://127.0.0.1:8099/ -- low
latency MJPEG, plus input: click/drag on either window (touch screen and menus)
and keyboard forwarded to the window last clicked."""
import sys
DPY = sys.argv[1] if len(sys.argv) > 1 else ":99"
import subprocess, threading, http.server, socketserver, time, os, urllib.parse

W, H = 566, 440  # the region both melonDS windows sit in (melonsess.sh)
PAGE = b"""<!doctype html><html><head><meta charset="utf-8"><title>Coop Live</title>
<style>body{margin:0;background:#111;color:#eee;font-family:sans-serif;text-align:center}
#v{width:min(98vw,1132px);margin-top:10px;border:2px solid #333;image-rendering:pixelated;
cursor:crosshair;touch-action:none;user-select:none}p{opacity:.7;margin:6px}</style></head>
<body><p>H&ocirc;te (gauche) &middot; Invit&eacute; (droite) &mdash; clic/glisser = tactile,
clavier = fen&ecirc;tre cliqu&eacute;e en dernier (h&ocirc;te : x=A z=B a=Y w=R s=Start, fl&egrave;ches)</p>
<img id="v" draggable="false">
<script>
const v=document.getElementById('v');let down=false,last=0;
function pos(e){const r=v.getBoundingClientRect();
 return [Math.round((e.clientX-r.left)*566/r.width),Math.round((e.clientY-r.top)*440/r.height)];}
function send(a,p){fetch('/in?a='+a+'&x='+p[0]+'&y='+p[1],{method:'POST'}).catch(()=>{});}
v.addEventListener('pointerdown',e=>{down=true;v.setPointerCapture(e.pointerId);send('down',pos(e));e.preventDefault();});
v.addEventListener('pointermove',e=>{if(!down)return;const t=performance.now();if(t-last<30)return;last=t;send('move',pos(e));});
v.addEventListener('pointerup',e=>{if(!down)return;down=false;send('up',pos(e));});
const held=new Set();
function key(a,e){if(e.ctrlKey||e.metaKey||e.altKey)return;const k=e.key;
 if(a==='kd'){if(held.has(k))return;held.add(k);}else held.delete(k);
 fetch('/in?a='+a+'&k='+encodeURIComponent(k),{method:'POST'}).catch(()=>{});e.preventDefault();}
addEventListener('keydown',e=>key('kd',e));addEventListener('keyup',e=>key('ku',e));
let url=null;
async function loop(){for(;;){try{const r=await fetch('/frame?'+Date.now(),{cache:'no-store'});
 const b=await r.blob();const u=URL.createObjectURL(b);
 await new Promise(ok=>{v.onload=ok;v.onerror=ok;v.src=u;});if(url)URL.revokeObjectURL(url);url=u;}
 catch(e){await new Promise(ok=>setTimeout(ok,500));}}}
loop();
</script></body></html>"""

KEYMAP = {"ArrowUp": "Up", "ArrowDown": "Down", "ArrowLeft": "Left", "ArrowRight": "Right",
          "Enter": "Return", "Backspace": "BackSpace", "Shift": "Shift_L", " ": "space"}

frame = b""
cond = threading.Condition()

def grabber():
    global frame
    while True:
        p = subprocess.Popen(["ffmpeg", "-loglevel", "error", "-f", "x11grab", "-framerate", "30",
                              "-video_size", "1024x768", "-i", DPY, "-vf", f"crop={W}:{H}:0:0",
                              "-q:v", "4", "-f", "image2pipe", "-c:v", "mjpeg", "-"],
                             stdout=subprocess.PIPE)
        buf = b""
        while True:
            d = p.stdout.read(65536)
            if not d:
                break
            buf += d
            while True:
                s = buf.find(b"\xff\xd8")
                e = buf.find(b"\xff\xd9", s + 2)
                if s < 0 or e < 0:
                    break
                with cond:
                    frame = buf[s:e + 2]
                    cond.notify_all()
                buf = buf[e + 2:]
        time.sleep(2)  # no display yet / restarted: retry

def xdo(*args):
    subprocess.run(["xdotool", *args], env=dict(os.environ, DISPLAY=DPY),
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)

def window_at(x):
    name = "[p1]" if x < 280 else "[p2]"
    r = subprocess.run(["xdotool", "search", "--name", name.replace("[", "\\[").replace("]", "\\]")],
                       env=dict(os.environ, DISPLAY=DPY), capture_output=True, text=True)
    return (r.stdout.split() or [None])[0]

focus = {"win": None}

class Hd(http.server.BaseHTTPRequestHandler):
    def log_message(self, *a): pass
    def do_GET(self):
        if self.path in ("/", "/index.html"):
            self.send_response(200); self.send_header("Content-Type", "text/html"); self.end_headers()
            self.wfile.write(PAGE); return
        if self.path.startswith("/frame"):
            with cond:
                cond.wait(timeout=0.1)  # the next frame (or the current one)
                f = frame
            self.send_response(200); self.send_header("Content-Type", "image/jpeg")
            self.send_header("Content-Length", str(len(f))); self.send_header("Cache-Control", "no-store")
            self.end_headers(); self.wfile.write(f); return
        if self.path.startswith("/stream"):
            self.send_response(200)
            self.send_header("Content-Type", "multipart/x-mixed-replace; boundary=f")
            self.send_header("Cache-Control", "no-cache"); self.end_headers()
            last = None
            try:
                while True:
                    with cond:
                        cond.wait_for(lambda: frame is not last, timeout=2)
                        f = last = frame
                    if not f:
                        continue
                    self.wfile.write(b"--f\r\nContent-Type: image/jpeg\r\nContent-Length: %d\r\n\r\n" % len(f))
                    self.wfile.write(f); self.wfile.write(b"\r\n")
            except Exception:
                return
        self.send_error(404)
    def do_POST(self):
        q = urllib.parse.parse_qs(urllib.parse.urlparse(self.path).query)
        a = q.get("a", [""])[0]
        if a in ("down", "move", "up"):
            x = max(0, min(W - 1, int(q["x"][0]))); y = max(0, min(H - 1, int(q["y"][0])))
            if a == "down":
                w = window_at(x)
                if w and w != focus["win"]:
                    xdo("windowactivate", w); focus["win"] = w
                xdo("mousemove", str(x), str(y), "mousedown", "1")
            elif a == "move":
                xdo("mousemove", str(x), str(y))
            else:
                xdo("mousemove", str(x), str(y), "mouseup", "1")
        elif a in ("kd", "ku"):
            k = q.get("k", [""])[0]
            k = KEYMAP.get(k, k if len(k) == 1 else "")
            if k:
                xdo("keydown" if a == "kd" else "keyup", k)
        self.send_response(204); self.end_headers()

class S(socketserver.ThreadingMixIn, http.server.HTTPServer):
    daemon_threads = True

threading.Thread(target=grabber, daemon=True).start()
S(("127.0.0.1", 8099), Hd).serve_forever()
