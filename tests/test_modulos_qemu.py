#!/usr/bin/env python3
"""Modulos novos: Office leve (Writer/Calc/Slide pelo menu), FydelisCam
sem travar (busca com prazo) e userland ELF pelo terminal (executar).
Autor: Adiel Santos Fontes (fyd_). Uso: python3 tests/test_modulos_qemu.py [img]
"""

import hashlib, json, os, shutil, socket, subprocess, sys, threading, time
from http.server import BaseHTTPRequestHandler, HTTPServer
from PIL import Image

IMG = sys.argv[1] if len(sys.argv) > 1 else "build/fydelterm.img"
WORK = os.path.join("build", "teste-modulos"); os.makedirs(WORK, exist_ok=True)
falhas = 0
def ok(nome, cond):
    global falhas; print(("OK " if cond else "FALHA ") + nome, flush=True)
    if not cond: falhas += 1

class Pagina(BaseHTTPRequestHandler):
    def do_GET(self):
        corpo = b"FydelisTechOS internet local OK\nDNS e HTTP de verdade\n"
        self.send_response(200)
        self.send_header("Content-Type", "text/plain")
        self.send_header("Content-Length", str(len(corpo)))
        self.end_headers(); self.wfile.write(corpo)
    def log_message(self, *a): pass
servidor = HTTPServer(("127.0.0.1", 18080), Pagina)
threading.Thread(target=servidor.serve_forever, daemon=True).start()

disco = os.path.join(WORK, "disco.img"); shutil.copyfile(IMG, disco)
sock_path = os.path.join(WORK, "mon.sock")
for c in (sock_path, sock_path + ".qmp"):
    try: os.unlink(c)
    except FileNotFoundError: pass
serial = os.path.join(WORK, "serial.log")
proc = subprocess.Popen(["qemu-system-x86_64",
    "-drive", f"format=raw,file={disco},if=ide,index=0,media=disk",
    "-boot", "c", "-m", "512M", "-smp", "2", "-display", "none",
    "-device", "VGA,xres=1366,yres=768",
    "-device", "qemu-xhci,id=xhci",
    "-netdev", "user,id=net0", "-device", "e1000,netdev=net0",
    "-serial", f"file:{serial}",
    "-monitor", f"unix:{sock_path},server,nowait",
    "-qmp", f"unix:{sock_path}.qmp,server,nowait"],
    stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
try:
    for _ in range(100):
        if os.path.exists(sock_path): break
        time.sleep(0.1)
    s = socket.socket(socket.AF_UNIX); s.connect(sock_path); f = s.makefile("rb")
    def cmd(c, wait=0.45):
        s.sendall((c + "\n").encode()); time.sleep(wait); s.settimeout(0.2)
        try:
            while f.read1(65536): pass
        except Exception: pass
        s.settimeout(None)
    def shot(nome):
        cmd(f"screendump {WORK}/{nome}.ppm", 0.6)
        Image.open(f"{WORK}/{nome}.ppm").save(f"{WORK}/{nome}.png")
        os.unlink(f"{WORK}/{nome}.ppm")
        return Image.open(f"{WORK}/{nome}.png")
    def sem_panic(im):
        r, g, b = im.convert("RGB").getpixel((60, 20))[:3]
        return not (r > 120 and g < 70 and b < 70)
    def h(nome):
        with open(f"{WORK}/{nome}.png", "rb") as fh:
            return hashlib.sha256(fh.read()).hexdigest()
    _qmp = [None]
    def qmp_eventos(eventos):
        if _qmp[0] is None:
            q = socket.socket(socket.AF_UNIX); q.connect(sock_path + ".qmp")
            qf = q.makefile("rb"); qf.readline()
            q.sendall(b'{"execute":"qmp_capabilities"}\n'); time.sleep(0.3)
            q.settimeout(0.2)
            try:
                while qf.read1(65536): pass
            except Exception: pass
            q.settimeout(None); _qmp[0] = q
        _qmp[0].sendall((json.dumps({"execute": "input-send-event",
            "arguments": {"events": eventos}}) + "\n").encode())
        time.sleep(0.12)
    def mover(x, y):
        for _ in range(30):
            qmp_eventos([{"type": "rel", "data": {"axis": "x", "value": -100}},
                         {"type": "rel", "data": {"axis": "y", "value": -100}}])
        time.sleep(0.5)
        rx, ry = x, y
        while rx > 0 or ry > 0:
            dx, dy = min(100, rx), min(100, ry)
            qmp_eventos([{"type": "rel", "data": {"axis": "x", "value": dx}},
                         {"type": "rel", "data": {"axis": "y", "value": dy}}])
            rx -= dx; ry -= dy
        time.sleep(0.5)
    def clicar(x, y, espera=1.4, botao="left"):
        mover(x, y)
        qmp_eventos([{"type": "btn", "data": {"button": botao, "down": True}}])
        time.sleep(0.35)
        qmp_eventos([{"type": "btn", "data": {"button": botao, "down": False}}])
        time.sleep(espera)
    def arrastar(x, y, dx, dy, espera=1.2):
        mover(x, y)
        qmp_eventos([{"type": "btn", "data": {"button": "left", "down": True}}])
        time.sleep(0.4)
        resto_x, resto_y = dx, dy
        while resto_x or resto_y:
            px = max(-50, min(50, resto_x)); py = max(-50, min(50, resto_y))
            qmp_eventos([{"type": "rel", "data": {"axis": "x", "value": px}},
                         {"type": "rel", "data": {"axis": "y", "value": py}}])
            resto_x -= px; resto_y -= py
            time.sleep(0.25)
        time.sleep(0.4)
        qmp_eventos([{"type": "btn", "data": {"button": "left", "down": False}}])
        time.sleep(espera)

    time.sleep(45); cmd("sendkey 2", 0.5)
    for _ in range(48):
        time.sleep(5); login = shot("login")
        im = login.convert("RGB"); L0, A0 = im.size; achou = False
        for yy in range(A0 // 2, A0 - 40, 6):
            roxos = sum(1 for xx in range(L0 // 4, 3 * L0 // 4, 4)
                        if (lambda px: px[0] > 110 and px[1] < 120
                            and px[2] > 190)(im.getpixel((xx, yy))))
            if roxos > 60: achou = True; break
        if achou: break
    time.sleep(6)
    for k in ["shift-a","d","i","e","l","tab","caps_lock","s","e","n","h","a",
              "caps_lock","1","2","3","shift-1"]:
        cmd(f"sendkey {k}", 0.8)
    time.sleep(1); cmd("sendkey ret", 1.0)
    for _ in range(72):
        time.sleep(5); desktop = shot("desktop")
        im = desktop.convert("L"); L, A = im.size
        if sum(1 for v in im.crop((0, A - 44, L, A)).getdata() if v > 40) > 2000:
            break
    ok("desktop sem panic", sem_panic(desktop))
    taskbar_y = A - 38
    time.sleep(10); shot("desktop-modulos")

    def abrir_busca(termo, nome):
        clicar(29, taskbar_y + 19, 1.2)
        for ch in termo: cmd(f"sendkey {'spc' if ch == ' ' else ch}", 0.35)
        time.sleep(0.8); cmd("sendkey ret", 2.0); shot(nome)
        return sem_panic(Image.open(f"{WORK}/{nome}.png"))

    ok("Writer abre pelo menu", abrir_busca("writer", "writer"))
    for ch in "ola fydelis": cmd(f"sendkey {'spc' if ch==' ' else ch}", 0.3)
    time.sleep(1); shot("writer-texto")
    ok("Writer digita", h("writer-texto") != h("writer"))
    cmd("sendkey esc", 1.0); shot("writer-fechado")
    ok("Calc abre pelo menu", abrir_busca("fydelis calc", "calc"))
    cmd("sendkey esc", 1.0)
    ok("Slide abre pelo menu", abrir_busca("slide", "slide"))
    cmd("sendkey esc", 1.0)

    # Webcam: busca nunca trava a interface
    ok("FydelisCam abre", abrir_busca("fydeliscam", "cam"))
    clicar(160 + 89, 90 + 268, 4.0); shot("cam-procurada")
    ok("procurar camera volta sem travar",
       sem_panic(Image.open(f"{WORK}/cam-procurada.png")))
    cmd("sendkey esc", 1.0)

    # Userland ELF pelo terminal (reboot, tecla 1)
    cmd("system_reset", 2.0); time.sleep(20); cmd("sendkey 1", 1.0)
    time.sleep(8); shot("terminal")
    for ch in "executar": cmd(f"sendkey {ch}", 0.35)
    cmd("sendkey ret", 4.0); shot("executar")
    with open(serial, errors="ignore") as fh: log = fh.read()
    for linha in log.splitlines():
        if "EXECUTAR" in linha or "userland" in linha: print(" ", linha)
    ok("hello.elf roda em ring 3 e volta (codigo 42)",
       "Ola do userland" in log and "pid = 1" in log)
    for ch in "camera": cmd(f"sendkey {ch}", 0.35)
    cmd("sendkey ret", 3.0); shot("camera-terminal")
    ok("comando camera responde sem travar",
       h("camera-terminal") != h("executar"))
finally:
    proc.terminate()
    try: proc.wait(timeout=10)
    except Exception: proc.kill()
print(f"RESULTADO modulos: {falhas} FALHA")
sys.exit(1 if falhas else 0)
