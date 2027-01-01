#!/usr/bin/env python3
"""V5.3.3-janelas: cliques reais de mouse (coordenadas) no QEMU.

Cria o admin, clica no botao [F], abre Calculadora/FydelNotes/
FydelisExplorer/Fydelis-Web pelo menu, usa, fecha no X, reabre,
clica no fydelisbot da bandeja e na janela de configuracoes.
Nenhum kernel panic pode aparecer. Capturas em build/teste-clique/.
Autor: Adiel Santos Fontes (fyd_).
Uso: python3 tests/test_clique_apps_qemu.py [build/fydelterm.img]
"""
import hashlib, json, os, shutil, socket, subprocess, sys, time
IMG = sys.argv[1] if len(sys.argv) > 1 else "build/fydelterm.img"
WORK = os.path.join("build", "teste-clique"); os.makedirs(WORK, exist_ok=True)
DISCO = os.path.join(WORK, "disco.img"); shutil.copyfile(IMG, DISCO)
sock_path = os.path.join(WORK, "mon.sock")
qmp_path = os.path.join(WORK, "qmp.sock")
for caminho in (sock_path, qmp_path):
    try: os.unlink(caminho)
    except FileNotFoundError: pass
proc = subprocess.Popen(["qemu-system-x86_64",
    "-drive", f"format=raw,file={DISCO},if=ide,index=0,media=disk",
    "-boot", "c", "-m", "512M", "-smp", "2", "-display", "none", "-vga", "std",
    "-netdev", "user,id=net0", "-device", "e1000,netdev=net0",
    "-serial", f"file:{WORK}/serial.log",
    "-monitor", f"unix:{sock_path},server,nowait",
    "-qmp", f"unix:{qmp_path},server,nowait"],
    stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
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
    from PIL import Image
    Image.open(f"{WORK}/{nome}.ppm").save(f"{WORK}/{nome}.png")
    os.unlink(f"{WORK}/{nome}.ppm")
def h(nome):
    with open(f"{WORK}/{nome}.png", "rb") as fh: return hashlib.sha256(fh.read()).hexdigest()
def sem_panic(nome):
    from PIL import Image
    im = Image.open(f"{WORK}/{nome}.png").convert("RGB")
    r, g, b = im.getpixel((60, 20))[:3]
    return not (r > 120 and g < 70 and b < 70)  # faixa vermelha do panic
falhas = 0
def ok(nome, cond):
    global falhas; print(("OK " if cond else "FALHA ") + nome)
    if not cond: falhas += 1

_qmp = None
def qmp_eventos(eventos):
    global _qmp
    if _qmp is None:
        _qmp = socket.socket(socket.AF_UNIX); _qmp.connect(qmp_path)
        qf = _qmp.makefile("rb"); qf.readline()
        _qmp.sendall(b'{"execute":"qmp_capabilities"}\n'); time.sleep(0.3)
        _qmp.settimeout(0.2)
        try:
            while qf.read1(65536): pass
        except Exception: pass
        _qmp.settimeout(None)
    _qmp.sendall((json.dumps({"execute": "input-send-event",
                  "arguments": {"events": eventos}}) + "\n").encode())
    time.sleep(0.12)

def clicar(x, y, espera=1.4):
    """Clique esquerdo real via QMP: canto superior esquerdo, depois o alvo
    em pedacos de ate 100px (pacote PS/2 nao aceita delta gigante)."""
    for _ in range(30):
        qmp_eventos([{"type": "rel", "data": {"axis": "x", "value": -100}},
                     {"type": "rel", "data": {"axis": "y", "value": -100}}])
    time.sleep(0.6)
    resto_x, resto_y = x, y
    while resto_x > 0 or resto_y > 0:
        dx = min(100, resto_x); dy = min(100, resto_y)
        qmp_eventos([{"type": "rel", "data": {"axis": "x", "value": dx}},
                     {"type": "rel", "data": {"axis": "y", "value": dy}}])
        resto_x -= dx; resto_y -= dy
    time.sleep(0.6)
    qmp_eventos([{"type": "btn", "data": {"button": "left", "down": True}}])
    time.sleep(0.35)
    qmp_eventos([{"type": "btn", "data": {"button": "left", "down": False}}])
    time.sleep(espera)

time.sleep(45); cmd("sendkey 2", 0.5)
for _ in range(36):
    time.sleep(5); shot("login")
    from PIL import Image
    if sum(Image.open(f"{WORK}/login.png").getpixel((360, 340))[:3]) > 150:
        break
for k in ["shift-a","d","i","e","l","tab","caps_lock","s","e","n","h","a",
          "caps_lock","1","2","3","shift-1","ret"]:
    cmd(f"sendkey {k}")
for _ in range(72):
    time.sleep(5); shot("desktop")
    from PIL import Image
    im = Image.open(f"{WORK}/desktop.png").convert("L")
    if sum(1 for v in im.crop((0, im.size[1]-44, im.size[0], im.size[1])).getdata() if v > 40) > 2000:
        break
from PIL import Image
L, A = Image.open(f"{WORK}/desktop.png").size
taskbar_y = A - 38
menu_y = taskbar_y - 348
iy = menu_y + 66            # primeira linha de itens do menu
cy = menu_y + 66            # primeira categoria
print(f"tela {L}x{A}, taskbar_y={taskbar_y}, menu_y={menu_y}")
shot("desktop-aviso")
toast = Image.open(f"{WORK}/desktop-aviso.png").convert("RGB").crop((L-318, taskbar_y-66, L-10, taskbar_y-10))
verdes = sum(1 for r,g,b in toast.getdata() if g > 150 and r < 120)
ok("aviso fydelisbot ativo junto ao systray", verdes > 30)

def abrir_menu(nome):
    clicar(29, taskbar_y + 19, 1.2)
    shot(nome)

# 1) menu pelo clique no [F] e Calculadora pelo clique no item
abrir_menu("menu-clique")
clicar(340, iy + 41, 1.6); shot("calculadora")
ok("clique no [F] abre o menu", h("menu-clique") != h("desktop"))
ok("clique abre a Calculadora sem panic",
   h("calculadora") != h("menu-clique") and sem_panic("calculadora"))
# 7 + 8 = 15 clicando nos botoes
for bx, by in [(386, 229), (611, 373), (461, 229), (536, 373)]:
    clicar(bx, by, 0.8)
shot("calculadora-15")
ok("botoes da calculadora respondem (7+8=)", h("calculadora-15") != h("calculadora"))
clicar(646, 134, 1.2); shot("calculadora-fechada")
ok("X fecha a Calculadora", h("calculadora-fechada") != h("calculadora-15")
   and sem_panic("calculadora-fechada"))
abrir_menu("menu-2")
clicar(340, iy + 41, 1.6); shot("calculadora-reaberta")
ok("Calculadora reabre pelo clique", h("calculadora-reaberta") != h("menu-2")
   and sem_panic("calculadora-reaberta"))
clicar(646, 134, 1.2)

# 2) FydelNotes: abre, digita, fecha, reabre
abrir_menu("menu-3")
clicar(340, iy + 13, 1.8); shot("fydnotes")
ok("clique abre o FydelNotes sem panic", h("fydnotes") != h("menu-3")
   and sem_panic("fydnotes"))
clicar(320, 260, 0.8)
for k in "ola": cmd(f"sendkey {k}", 0.3)
cmd("sendkey spc", 0.3)
for k in "fydelis": cmd(f"sendkey {k}", 0.3)
time.sleep(1); shot("fydnotes-texto")
ok("FydelNotes recebe texto", h("fydnotes-texto") != h("fydnotes"))
clicar(746, 84, 1.2); shot("fydnotes-fechado")
abrir_menu("menu-4")
clicar(340, iy + 13, 1.8); shot("fydnotes-reaberto")
ok("FydelNotes fecha no X e reabre", h("fydnotes-reaberto") != h("menu-4")
   and sem_panic("fydnotes-reaberto"))
clicar(746, 84, 1.2)

# 3) FydelisExplorer: categoria Arquivos & Rede, item Explorer
abrir_menu("menu-5")
clicar(100, cy + 46, 1.2); shot("menu-arquivos")
clicar(340, iy + 13, 1.8); shot("fydexplorer")
ok("clique na categoria troca os itens", h("menu-arquivos") != h("menu-5"))
ok("clique abre o FydelisExplorer sem panic", h("fydexplorer") != h("menu-arquivos")
   and sem_panic("fydexplorer"))
clicar(706, 79, 1.2); shot("fydexplorer-fechado")
ok("X fecha o Explorer", h("fydexplorer-fechado") != h("fydexplorer"))

# 4) Fydelis-Web: Arquivos & Rede > Navegador > Fydelis-Web
abrir_menu("menu-6")
clicar(100, cy + 46, 1.2)
clicar(340, iy + 87, 1.8); shot("fydelis-web")
ok("clique abre o Fydelis-Web sem panic", h("fydelis-web") != h("menu-6")
   and sem_panic("fydelis-web"))
clicar(896, 84, 1.2); shot("fydelis-web-fechado")
ok("X fecha o Fydelis-Web", h("fydelis-web-fechado") != h("fydelis-web"))

# 5) fydelisbot na bandeja e janela de configuracoes com X alinhado
clicar(L - 322 - 8 + 24, taskbar_y + 19, 1.4); shot("fydelisbot-clique")
ok("clique no bot da bandeja abre o fydelisbot",
   h("fydelisbot-clique") != h("fydelis-web-fechado") and sem_panic("fydelisbot-clique"))
clicar(80, 134, 1.6); shot("janela-config")
ok("clique em Configuracoes abre a janela", h("janela-config") != h("fydelisbot-clique")
   and sem_panic("janela-config"))

cmd("quit", 0.5)
try: proc.wait(timeout=5)
except Exception: proc.kill()
serial = open(f"{WORK}/serial.log", errors="ignore").read()
ok("serial mostra V5.3.3-janelas", "V5.3.3-janelas" in serial)
print(f"RESULTADO CLIQUE/APPS: {15-falhas} OK, {falhas} FALHA")
sys.exit(1 if falhas else 0)
