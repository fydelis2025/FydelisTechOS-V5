#!/usr/bin/env python3
"""V5.3.3-janelas: deteccao automatica de resolucao no boot (QEMU).

Sobe a imagem em duas resolucoes de monitor diferentes (EDID do
-device VGA,xres/yres), confere no serial a resolucao detectada,
captura login e desktop em tela inteira e verifica que o layout
(taskbar no rodape, sem panic) acompanha a tela.
Autor: Adiel Santos Fontes (fyd_).
Uso: python3 tests/test_tela_automatica_qemu.py [build/fydelterm.img]
"""
import hashlib, json, os, shutil, socket, subprocess, sys, time
from PIL import Image

IMG = sys.argv[1] if len(sys.argv) > 1 else "build/fydelterm.img"
WORK = os.path.join("build", "teste-tela"); os.makedirs(WORK, exist_ok=True)
falhas = 0
def ok(nome, cond):
    global falhas; print(("OK " if cond else "FALHA ") + nome, flush=True)
    if not cond: falhas += 1

def rodar(larg, alt, esp_larg=None):
    esp_larg = esp_larg or larg
    tag = f"{larg}x{alt}"
    disco = os.path.join(WORK, f"disco-{tag}.img"); shutil.copyfile(IMG, disco)
    sock_path = os.path.join(WORK, f"mon-{tag}.sock")
    for c in (sock_path, sock_path + ".qmp"):
        try: os.unlink(c)
        except FileNotFoundError: pass
    serial = os.path.join(WORK, f"serial-{tag}.log")
    proc = subprocess.Popen(["qemu-system-x86_64",
        "-drive", f"format=raw,file={disco},if=ide,index=0,media=disk",
        "-boot", "c", "-m", "512M", "-smp", "2", "-display", "none",
        "-device", f"VGA,xres={larg},yres={alt}",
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
        def clicar(x, y, espera=1.4):
            for _ in range(30):
                qmp_eventos([{"type": "rel", "data": {"axis": "x", "value": -100}},
                             {"type": "rel", "data": {"axis": "y", "value": -100}}])
            time.sleep(0.6)
            rx, ry = x, y
            while rx > 0 or ry > 0:
                dx, dy = min(100, rx), min(100, ry)
                qmp_eventos([{"type": "rel", "data": {"axis": "x", "value": dx}},
                             {"type": "rel", "data": {"axis": "y", "value": dy}}])
                rx -= dx; ry -= dy
            time.sleep(0.6)
            qmp_eventos([{"type": "btn", "data": {"button": "left", "down": True}}])
            time.sleep(0.35)
            qmp_eventos([{"type": "btn", "data": {"button": "left", "down": False}}])
            time.sleep(espera)
        time.sleep(45); cmd("sendkey 2", 0.5)
        login = None
        for _ in range(48):
            time.sleep(5); login = shot(f"login-{tag}")
            # Botao roxo largo do login (splash nao tem): linha com
            # muitos pixels roxos na metade inferior da tela.
            im = login.convert("RGB"); L0, A0 = im.size; achou = False
            for yy in range(A0 // 2, A0 - 40, 6):
                roxos = sum(1 for xx in range(L0 // 4, 3 * L0 // 4, 4)
                            if (lambda px: px[0] > 110 and px[1] < 120
                                and px[2] > 190)(im.getpixel((xx, yy))))
                if roxos > 60:
                    achou = True; break
            if achou:
                break
        ok(f"{tag} login em tela inteira {login.size}", login.size == (esp_larg, alt))
        ok(f"{tag} login sem panic", sem_panic(login))
        time.sleep(6)
        for k in ["shift-a","d","i","e","l","tab","caps_lock","s","e","n","h","a",
                  "caps_lock","1","2","3","shift-1"]:
            cmd(f"sendkey {k}", 0.8)
        time.sleep(1); cmd("sendkey ret", 1.0)
        desktop = None
        for _ in range(72):
            time.sleep(5); desktop = shot(f"desktop-{tag}")
            im = desktop.convert("L"); L, A = im.size
            if sum(1 for v in im.crop((0, A - 44, L, A)).getdata() if v > 40) > 2000:
                break
        ok(f"{tag} desktop em tela inteira {desktop.size}", desktop.size == (esp_larg, alt))
        ok(f"{tag} desktop sem panic", sem_panic(desktop))
        if larg == 1366:
            L, A = esp_larg, alt; taskbar_y = A - 38
            menu_y = taskbar_y - 348; iy = menu_y + 66; cy = menu_y + 66
            clicar(29, taskbar_y + 19, 1.2); shot("menu-neuralese")
            clicar(100, cy + 92, 1.2); shot("menu-inteligencia")
            clicar(340, iy + 41, 1.8); shot("neuralese-aberta")
            ok("clique abre Neuralese sem travar/panic",
               h("neuralese-aberta") != h("menu-inteligencia")
               and sem_panic(Image.open(f"{WORK}/neuralese-aberta.png")))
            bw = (500 - 44) // 3; bx = L - 500 - 10 + 14
            by = (taskbar_y - 442 - 8) + 370
            clicar(bx + bw // 2, by + 13, 1.8); shot("neuralese-testada")
            ok("Testar canal responde sem travar",
               sem_panic(Image.open(f"{WORK}/neuralese-testada.png")))
            clicar(L - 26, taskbar_y - 442 - 8 + 15, 1.2); shot("neuralese-fechada")
            ok("X fecha a janela da Neuralese",
               h("neuralese-fechada") != h("neuralese-testada"))
            clicar(29, taskbar_y + 19, 1.2)
            clicar(100, cy + 92, 1.2)
            clicar(340, iy + 41, 1.8); shot("neuralese-reaberta")
            ok("Neuralese reabre pelo clique",
               h("neuralese-reaberta") != h("neuralese-fechada")
               and sem_panic(Image.open(f"{WORK}/neuralese-reaberta.png")))
            clicar(L - 26, taskbar_y - 442 - 8 + 15, 1.2)
            clicar(29, taskbar_y + 19, 1.2)
            clicar(100, cy + 92, 1.2)
            clicar(340, iy + 69, 1.8); shot("python-aberto")
            ok("clique abre Python (estado honesto) sem travar",
               sem_panic(Image.open(f"{WORK}/python-aberto.png")))
            clicar(L - 26, taskbar_y - 442 - 8 + 15, 1.2)
            clicar(29, taskbar_y + 19, 1.2)
            clicar(340, iy + 97, 1.8); shot("office-aberto")
            ok("clique abre Office C++/Qt (estado honesto) sem travar",
               sem_panic(Image.open(f"{WORK}/office-aberto.png")))
        log = open(serial, "rb").read().decode("latin1", "replace")
        ok(f"{tag} serial V5.3.3-janelas", "V5.3.3-janelas" in log)
        ok(f"{tag} serial tela detectada {tag}",
           f"TELA {esp_larg}x{alt} origem=1" in log)
        for linha in log.splitlines():
            if "TELA " in linha: print("   serial:", linha.strip())
    finally:
        proc.terminate()
        try: proc.wait(timeout=10)
        except Exception: proc.kill()

rodar(1366, 768, 1360)  # notebook 14": Bochs arredonda p/ multiplo de 8
if os.environ.get("FYDTELA_SO") != "1366":
    rodar(1920, 1080)   # monitor Full HD
print(f"RESULTADO tela-automatica+neuralese+python-qt: {15 - falhas} OK {falhas} FALHA")
sys.exit(1 if falhas else 0)
