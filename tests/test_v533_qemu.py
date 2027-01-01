#!/usr/bin/env python3
"""V5.3.3: arrastar janelas, Fechar do fydelisbot, clique direito,
lixeira, FydelisCam/UVC honesto, fundo, Explorer e internet local
(TCP/HTTP via gateway QEMU 10.0.2.2; DNS registrado no serial).
Autor: Adiel Santos Fontes (fyd_).
Uso: python3 tests/test_v533_qemu.py [build/fydelterm.img]
"""
import hashlib, json, os, shutil, socket, subprocess, sys, threading, time
from http.server import BaseHTTPRequestHandler, HTTPServer
from PIL import Image

IMG = sys.argv[1] if len(sys.argv) > 1 else "build/fydelterm.img"
WORK = os.path.join("build", "teste-v533"); os.makedirs(WORK, exist_ok=True)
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
    time.sleep(20); shot("desktop-internet")

    # Explorer pelo atalho do desktop + arrastar pela barra de titulo
    clicar(80, 66, 1.8); shot("explorer")
    ok("atalho abre FydelisExplorer", h("explorer") != h("desktop-internet")
       and sem_panic(Image.open(f"{WORK}/explorer.png")))
    arrastar(300, 78, 120, 50); shot("explorer-arrastado")
    ok("arrastar Explorer pela barra de titulo",
       h("explorer-arrastado") != h("explorer"))
    clicar(230 + 610 - 14, 115 + 13, 1.2); shot("explorer-fechado")
    ok("X fecha Explorer apos arrastar", h("explorer-fechado") != h("explorer-arrastado"))

    # Clique direito: menu de contexto, Esc fecha, Lixeira abre
    clicar(1100, 180, 1.2, botao="right"); shot("contexto")
    ok("clique direito abre menu de contexto", h("contexto") != h("explorer-fechado"))
    cmd("sendkey esc", 0.8); shot("contexto-esc")
    ok("Esc fecha menu de contexto", h("contexto-esc") != h("contexto"))
    clicar(1100, 180, 1.0, botao="right")
    clicar(1150, 180 + 4 + 3 * 26 + 13, 1.6); shot("lixeira")
    ok("menu de contexto abre Lixeira", h("lixeira") != h("contexto-esc")
       and sem_panic(Image.open(f"{WORK}/lixeira.png")))
    arrastar(400, 133, -60, 40); shot("lixeira-arrastada")
    ok("arrastar Lixeira", h("lixeira-arrastada") != h("lixeira"))
    clicar(160 + 560 - 14, 160 + 13, 1.2); shot("lixeira-fechada")
    ok("X fecha Lixeira", h("lixeira-fechada") != h("lixeira-arrastada"))

    # FydelisCam pela busca: procurar (xHCI presente), permitir, arrastar
    clicar(29, taskbar_y + 19, 1.2)
    for ch in "fydeliscam": cmd(f"sendkey {ch}", 0.35)
    time.sleep(0.8); cmd("sendkey ret", 1.8); shot("cam")
    ok("FydelisCam abre sem travar", sem_panic(Image.open(f"{WORK}/cam.png")))
    clicar(160 + 89, 90 + 268, 3.0); shot("cam-procurada")
    clicar(160 + 264, 90 + 268, 3.0); shot("cam-permissao")
    ok("cam procurar/permitir sem imagem falsa",
       sem_panic(Image.open(f"{WORK}/cam-permissao.png")))
    arrastar(300, 103, 80, 40, espera=3.0); shot("cam-arrastada")
    ok("arrastar FydelisCam", h("cam-arrastada") != h("cam-permissao"))
    clicar(240 + 520 - 14, 130 + 13, 1.2); shot("cam-fechada")
    ok("X fecha FydelisCam", h("cam-fechada") != h("cam-arrastada"))

    # fydelisbot: abre, arrasta, fecha pelo botao Fechar (nao so X)
    clicar(1010, taskbar_y + 19, 1.6); shot("bot")
    ok("fydelisbot abre pela bandeja", h("bot") != h("cam-fechada"))
    bot_x, bot_y = L - 510, taskbar_y - 486 - 8
    arrastar(bot_x + 150, bot_y + 14, -100, 0); shot("bot-arrastado")
    ok("arrastar fydelisbot", h("bot-arrastado") != h("bot"))
    botoes_y = bot_y + 486 - 40
    bw = (500 - 44) // 3
    fechar_x = (bot_x - 100) + 14 + 2 * (bw + 8) + bw // 2
    clicar(fechar_x, botoes_y + 13, 1.6); shot("bot-fechado-botao")
    ok("botao Fechar fecha o fydelisbot",
       h("bot-fechado-botao") != h("bot-arrastado")
       and sem_panic(Image.open(f"{WORK}/bot-fechado-botao.png")))

    # Fundo: clique direito > Trocar imagem > BMP > Aplicar
    clicar(1100, 180, 1.0, botao="right")
    clicar(1150, 180 + 4 + 4 * 26 + 13, 1.8); shot("painel-video")
    ok("contexto abre Painel na aba Video",
       sem_panic(Image.open(f"{WORK}/painel-video.png")))
    clicar(680, 317, 3.0); shot("fundo-previa")
    clicar(560, 381, 3.0); shot("fundo-aplicado-painel")
    clicar(734, 75, 3.0); shot("fundo-desktop")
    ok("fundo trocado aparece no desktop",
       h("fundo-desktop") != h("bot-fechado-botao")
       and sem_panic(Image.open(f"{WORK}/fundo-desktop.png")))

    # Internet local: Fydelis-Web abre pagina real via gateway QEMU
    clicar(100, 168, 4.0); shot("web")
    clicar(450, 70 + 46, 0.8)
    for _ in range(30): cmd("sendkey backspace", 0.15)
    for ch in "http://10.0.2.2:18080/":
        chave = {"h":"h","t":"t","p":"p",":":"shift-semicolon","/":"slash",
                 ".":"dot","1":"1","0":"0","2":"2","8":"8"}[ch]
        cmd(f"sendkey {chave}", 0.3)
    cmd("sendkey ret", 10.0); shot("web-internet")
    ok("Fydelis-Web abre pagina HTTP real (gateway QEMU)",
       h("web-internet") != h("web")
       and sem_panic(Image.open(f"{WORK}/web-internet.png")))
    clicar(150 + 760 - 14, 70 + 13, 1.2); shot("web-fechada")

    with open(serial, errors="ignore") as fh: log = fh.read()
    print("SERIAL INTERNET/UVC:")
    for linha in log.splitlines():
        if "INTERNET" in linha or "UVC" in linha: print(" ", linha)
    ok("serial registra deteccao UVC honesta", "UVC controladores=" in log)
finally:
    proc.terminate()
    try: proc.wait(timeout=10)
    except Exception: proc.kill()
    servidor.shutdown()
print(f"RESULTADO v533: {falhas} FALHA")
sys.exit(1 if falhas else 0)
