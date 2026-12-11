#!/usr/bin/env python3
"""30 fps live video of a test display (default :98, coop pair) in a web page.
   videostream.py [DISPLAY] [HOST]  -> http://HOST:8100/  (any number of viewers)"""
import subprocess, threading, http.server, socketserver, sys, time
N = sys.argv[1] if len(sys.argv) > 1 else "98"
HOST = sys.argv[2] if len(sys.argv) > 2 else "100.109.97.82"
frame, cv = b"", threading.Condition()

def grab():
    global frame
    while True:
        p = subprocess.Popen(["nice", "-n", "10", "ffmpeg", "-loglevel", "error", "-f", "x11grab", "-framerate", "30",
            "-video_size", "1024x768", "-i", f":{N}", "-vf", "crop=524:440:0:0", "-q:v", "5",
            "-f", "image2pipe", "-c:v", "mjpeg", "-"], stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)
        buf = b""
        while d := p.stdout.read(65536):
            buf += d
            while (s := buf.find(b"\xff\xd8")) >= 0 and (e := buf.find(b"\xff\xd9", s + 2)) >= 0:
                with cv:
                    frame = buf[s:e + 2]; cv.notify_all()
                buf = buf[e + 2:]
        time.sleep(1)

PAGE = b"""<!doctype html><html><head><meta charset="utf-8"><title>Coop Live</title>
<style>body{margin:0;background:#111;display:flex;align-items:center;justify-content:center;height:100vh}
img{max-width:100vw;max-height:100vh;image-rendering:pixelated}</style></head>
<body><img src="/video"></body></html>"""

class Hd(http.server.BaseHTTPRequestHandler):
    def log_message(self, *a): pass
    def do_GET(self):
        if self.path == "/":
            self.send_response(200); self.send_header("Content-Type", "text/html; charset=utf-8")
            self.end_headers(); self.wfile.write(PAGE); return
        if self.path.startswith("/video"):
            self.send_response(200); self.send_header("Cache-Control", "no-store")
            self.send_header("Content-Type", "multipart/x-mixed-replace; boundary=fr"); self.end_headers()
            try:
                while True:
                    with cv:
                        cv.wait(2); f = frame
                    self.wfile.write(b"--fr\r\nContent-Type: image/jpeg\r\nContent-Length: %d\r\n\r\n" % len(f) + f + b"\r\n")
            except (BrokenPipeError, ConnectionResetError):
                return
        self.send_error(404)

class S(socketserver.ThreadingMixIn, http.server.HTTPServer):
    daemon_threads = True; allow_reuse_address = True
threading.Thread(target=grab, daemon=True).start()
S((HOST, 8100), Hd).serve_forever()
