#!/usr/bin/env python3
"""Apps do Adiel convertidos + visualizador BMP/PNG/JPG + Paint (QEMU).
Abre cada um pela busca do menu, clica nos botoes principais, captura
e fecha no X. Autor: Adiel Santos Fontes (fyd_).
Uso: python3 tests/test_apps_adiel_qemu.py [build/fydelterm.img]
"""
import hashlib, json, os, shutil, socket, subprocess, sys, time
from PIL import Image

IMG = sys.argv[1] if len(sys.argv) > 1 else "build/fydelterm.img"
WORK = os.path.join("build", "teste-apps"); os.makedirs(WORK, exist_ok=True)
falhas = 0
def ok(nome, cond):
    global falhas; print(("OK " if cond else "FALHA ") + nome, flush=True)
    if not cond: falhas += 1

disco = os.path.join(WORK, "disco-apps.img"); shutil.copyfile(IMG, disco)
sock_path = os.path.join(WORK, "mon-apps.sock")
for c in (sock_path, sock_path + ".qmp"):
    try: os.unlink(c)
    except FileNotFoundError: pass
serial = os.path.join(WORK, "serial-apps.log")
proc = subprocess.Popen(["qemu-system-x86_64",
    "-drive", f"format=raw,file={disco},if=ide,index=0,media=disk",
    "-boot", "c", "-m", "512M", "-smp", "2", "-display", "none",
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
    def clicar(x, y, espera=1.4):
        mover(x, y)
        qmp_eventos([{"type": "btn", "data": {"button": "left", "down": True}}])
        time.sleep(0.35)
        qmp_eventos([{"type": "btn", "data": {"button": "left", "down": False}}])
        time.sleep(espera)

    time.sleep(45); cmd("sendkey 2", 0.5)
    for _ in range(48):
        time.sleep(5); login = shot("login-apps")
        im = login.convert("RGB"); L0, A0 = im.size; achou = False
        for yy in range(A0 // 2, A0 - 40, 6):
            roxos = sum(1 for xx in range(L0 // 4, 3 * L0 // 4, 4)
                        if (lambda px: px[0] > 110 and px[1] < 120
                            and px[2] > 190)(im.getpixel((xx, yy))))
            if roxos > 60:
                achou = True; break
        if achou: break
    time.sleep(6)
    for k in ["shift-a","d","i","e","l","tab","caps_lock","s","e","n","h","a",
              "caps_lock","1","2","3","shift-1"]:
        cmd(f"sendkey {k}", 0.8)
    time.sleep(1); cmd("sendkey ret", 1.0)
    for _ in range(72):
        time.sleep(5); desktop = shot("desktop-apps")
        im = desktop.convert("L"); L, A = im.size
        if sum(1 for v in im.crop((0, A - 44, L, A)).getdata() if v > 40) > 2000:
            break
    ok("desktop sem panic", sem_panic(desktop))
    taskbar_y = 768 - 38

    def abrir_pela_busca(termo, nome_shot):
        clicar(29, taskbar_y + 19, 1.2)
        for ch in termo:
            cmd(f"sendkey {ch}", 0.35)
        time.sleep(0.8); shot(nome_shot + "-busca")
        cmd("sendkey ret", 1.6)
        shot(nome_shot)
        return sem_panic(Image.open(f"{WORK}/{nome_shot}.png"))

    # (termo busca, janela x,y,w) p/ fechar no X
    apps = [
        ("conversor", "app-conversor", (120, 90, 460)),
        ("asm", "app-asm-studio", (140, 100, 520)),
        ("fydeliscam", "app-cam", (160, 90, 520)),
        ("capture", "app-capture", (180, 80, 440)),
        ("monitor", "app-monitor", (200, 110, 520)),
        ("visualizador", "app-imagem", (110, 70, 560)),
        ("paint", "app-paint", (90, 60, 700)),
    ]
    for termo, nome, (wx, wy, ww) in apps:
        ok(f"abre {nome} pela busca sem travar", abrir_pela_busca(termo, nome))
        if nome == "app-conversor":
            for k in ["backspace","backspace","backspace","4","2"]:
                cmd(f"sendkey {k}", 0.4)
            time.sleep(0.8); shot("app-conversor-42")
            ok("conversor digita 42", h("app-conversor-42") != h(nome))
        elif nome == "app-asm-studio":
            clicar(wx + 79, wy + 136, 1.2); shot("app-asm-conferido")
            ok("asm studio conferir responde", sem_panic(Image.open(f"{WORK}/app-asm-conferido.png")))
        elif nome == "app-cam":
            clicar(wx + 104, wy + 252, 1.2); shot("app-cam-procurado")
            ok("cam estado honesto sem travar", sem_panic(Image.open(f"{WORK}/app-cam-procurado.png")))
        elif nome == "app-capture":
            clicar(wx + 104, wy + 306, 1.6); shot("app-capture-feita")
            ok("capture captura tela real", h("app-capture-feita") != h(nome))
        elif nome == "app-monitor":
            clicar(wx + 89, wy + 154, 1.2); shot("app-monitor-atualizado")
            ok("monitor atualizar responde", sem_panic(Image.open(f"{WORK}/app-monitor-atualizado.png")))
        elif nome == "app-imagem":
            for rot, bx in [("bmp", 49), ("png", 127), ("jpg", 205)]:
                clicar(wx + bx, wy + 54, 1.6); shot(f"app-imagem-{rot}")
                im = Image.open(f"{WORK}/app-imagem-{rot}.png").convert("RGB")
                # amostra 64x42 ajustada: circulo amarelo no centro da area
                cores = im.crop((wx + 14, wy + 84, wx + 300, wy + 300)).getcolors(100000)
                amarelos = sum(n for n, px in cores if px[0] > 200 and px[1] > 170 and px[2] < 90)
                ok(f"visualizador abre {rot.upper()} real (amarelo={amarelos})",
                   amarelos > 200 and sem_panic(im))
            clicar(wx + 421, wy + 54, 1.2); shot("app-imagem-zoom")
            ok("visualizador zoom/ajuste responde", sem_panic(Image.open(f"{WORK}/app-imagem-zoom.png")))
        elif nome == "app-paint":
            clicar(wx + 200, wy + 200, 0.8)
            clicar(wx + 260, wy + 240, 0.8)
            clicar(wx + 320, wy + 280, 1.2); shot("app-paint-desenhado")
            ok("paint desenha com mouse", h("app-paint-desenhado") != h(nome))
            clicar(wx + 89, wy + 520 - 28, 1.6); shot("app-paint-salvo")
            ok("paint gera BMP e rele sem travar", sem_panic(Image.open(f"{WORK}/app-paint-salvo.png")))
            clicar(wx + 257, wy + 520 - 28, 1.6); shot("app-paint-amostra")
            ok("paint abre amostra BMP", h("app-paint-amostra") != h("app-paint-salvo"))
        clicar(wx + ww - 14, wy + 13, 1.2)
        shot(nome + "-fechado")
        ok(f"X fecha {nome}", h(nome + "-fechado") != h(nome))
finally:
    proc.terminate()
    try: proc.wait(timeout=10)
    except Exception: proc.kill()
print(f"RESULTADO apps-adiel: {25 - falhas} OK {falhas} FALHA")
sys.exit(1 if falhas else 0)
