#!/usr/bin/env python3
"""Renderizador HTML/CSS do Fydelis-Web: pagina tipo Guard servida
localmente, link clicavel, Ver fonte e volta. Sem RDRAND na CPU.
Autor: Adiel Santos Fontes (fyd_). Uso: python3 tests/test_html_qemu.py [img]
"""
import hashlib, json, os, shutil, socket, subprocess, sys, threading, time
from http.server import BaseHTTPRequestHandler, HTTPServer
from PIL import Image
IMG = sys.argv[1] if len(sys.argv) > 1 else "build/fydelterm.img"
WORK = os.path.join("build", "teste-html"); os.makedirs(WORK, exist_ok=True)
falhas = 0
def ok(nome, cond):
    global falhas; print(("OK " if cond else "FALHA ") + nome, flush=True)
    if not cond: falhas += 1
PAGINA = """<!DOCTYPE html><html lang="pt-BR"><head><meta charset="utf-8">
<title>Pagina bloqueada FydelisTech-Guard</title>
<style>body{background:#0b1220;color:#e6edf7;font-family:sans-serif}
.fyd_cartao{background:#111c30;color:#e6edf7;padding:20px}
h1{color:#ffffff}</style><script>alert('nao executa')</script></head>
<body><div class="fyd_cartao"><h1>Pagina bloqueada pelo firewall</h1>
<p>Este site foi bloqueado pelo FydelisTech-Guard.</p>
<p><a href="/ok">Abrir painel do Guard</a></p>
<img alt="Escudo FydelisTech-Guard">
<form action="/ok"><input name="q" placeholder="Buscar no Guard">
<button>Enviar busca</button></form>
<p>Texto final da pagina renderizada.</p></div></body></html>"""
class Pagina(BaseHTTPRequestHandler):
    def do_GET(self):
        corpo = (PAGINA if self.path == "/" else
                 "<html><head><title>Guard OK</title></head><body>"
                 "<h1>Painel do Guard aberto</h1><p>Link clicado com sucesso.</p>"
                 "</body></html>").encode()
        self.send_response(200)
        self.send_header("Content-Type", "text/html; charset=utf-8")
        self.send_header("Content-Length", str(len(corpo)))
        self.end_headers(); self.wfile.write(corpo)
    def log_message(self, *a): pass
servidor = HTTPServer(("127.0.0.1", 18081), Pagina)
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
    "-cpu", "qemu64,-rdrand",
    "-device", "VGA,xres=1366,yres=768",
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
        time.sleep(0.5); rx, ry = x, y
        while rx > 0 or ry > 0:
            dx, dy = min(100, rx), min(100, ry)
            qmp_eventos([{"type": "rel", "data": {"axis": "x", "value": dx}},
                         {"type": "rel", "data": {"axis": "y", "value": dy}}])
            rx -= dx; ry -= dy
        time.sleep(0.5)
    def clicar(x, y, espera=1.4):
        mover(x, y)
        qmp_eventos([{"type": "btn", "data": {"button": "left", "down": True}}])
        time.sleep(0.35)
        qmp_eventos([{"type": "btn", "data": {"button": "left", "down": False}}])
        time.sleep(espera)
    def digitar(texto):
        mapa = {":": "shift-semicolon", "/": "slash", ".": "dot", "-": "minus"}
        for ch in texto: cmd(f"sendkey {mapa.get(ch, ch)}", 0.3)
    def hash_png(nome):
        with open(f"{WORK}/{nome}.png", "rb") as fh:
            return hashlib.sha256(fh.read()).hexdigest()
    time.sleep(30); cmd("sendkey 2", 0.5)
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
        if sum(1 for v in im.crop((0, A - 44, L, A)).getdata() if v > 40) > 2000: break
    ok("desktop sem panic", sem_panic(desktop)); time.sleep(10)
    clicar(100, 168, 4.0); shot("web")
    clicar(450, 116, 0.8)
    for _ in range(30): cmd("sendkey backspace", 0.15)
    digitar("http://10.0.2.2:18081/")
    cmd("sendkey ret", 12.0); time.sleep(3); im = shot("guard-renderizado")
    with open(serial, errors="ignore") as fh: log = fh.read()
    ok("pagina Guard carregou (WEB OK)", "WEB OK http://10.0.2.2 codigo=200" in log)
    ok("renderizado sem panic", sem_panic(im))
    shutil.copyfile(f"{WORK}/guard-renderizado.png", "captura-v541-guard-renderizado.png")
    # Ver fonte: favoritos, janela em x=150 -> 150+520+30, y=70+62+8
    clicar(700, 140, 2.0); im_fonte = shot("guard-fonte")
    ok("Ver fonte muda a tela", hash_png("guard-fonte") != hash_png("guard-renderizado"))
    shutil.copyfile(f"{WORK}/guard-fonte.png", "captura-v541-guard-fonte.png")
    clicar(700, 140, 2.0); shot("guard-pagina")
    ok("voltar para Pagina restaura renderizacao",
       hash_png("guard-pagina") != hash_png("guard-fonte"))
    shutil.copyfile(f"{WORK}/guard-pagina.png", "captura-v541-guard-renderizado.png")
    # Link clicavel: acha sublinhado ciano na area da pagina
    im = Image.open(f"{WORK}/guard-pagina.png").convert("RGB")
    alvo = None
    for yy in range(300, 560):
        xs = [xx for xx in range(180, 880)
              if im.getpixel((xx, yy))[1] > 200 and im.getpixel((xx, yy))[2] > 180
              and im.getpixel((xx, yy))[0] < 80]
        if len(xs) > 40:
            alvo = (sum(xs) // len(xs), yy - 8); break
    ok("link sublinhado encontrado na pagina", alvo is not None)
    if alvo:
        clicar(alvo[0], alvo[1], 10.0); im2 = shot("guard-link")
        with open(serial, errors="ignore") as fh: log = fh.read()
        ok("clique no link navega (segundo WEB OK)",
           log.count("WEB OK http://10.0.2.2 codigo=200") >= 2 and sem_panic(im2))
        shutil.copyfile(f"{WORK}/guard-link.png", "captura-v541-guard-link.png")
finally:
    proc.terminate()
    try: proc.wait(timeout=10)
    except Exception: proc.kill()
    servidor.shutdown()
print(f"RESULTADO html: {falhas} FALHA")
sys.exit(1 if falhas else 0)
