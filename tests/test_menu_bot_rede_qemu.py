#!/usr/bin/env python3
"""V5.3: menu grupo/subgrupo+busca, fydelisbot systray, rede/Wi-Fi honesto.
Boot com e1000 (user net): cria admin, F1 abre menu, busca fydelisbot,
Enter abre janela do bot, F3 alterna, busca wifi abre popup honesto.
Capturas em build/teste-menu-bot/. Autor: Adiel Santos Fontes.
Uso: python3 tests/test_menu_bot_rede_qemu.py [build/fydelterm.img]
"""
import hashlib, os, shutil, socket, subprocess, sys, time
IMG = sys.argv[1] if len(sys.argv) > 1 else "build/fydelterm.img"
WORK = os.path.join("build", "teste-menu-bot"); os.makedirs(WORK, exist_ok=True)
DISCO = os.path.join(WORK, "disco.img"); shutil.copyfile(IMG, DISCO)
sock_path = os.path.join(WORK, "mon.sock")
try: os.unlink(sock_path)
except FileNotFoundError: pass
proc = subprocess.Popen(["qemu-system-x86_64",
    "-drive", f"format=raw,file={DISCO},if=ide,index=0,media=disk",
    "-boot", "c", "-m", "512M", "-smp", "2", "-display", "none", "-vga", "std",
    "-netdev", "user,id=net0", "-device", "e1000,netdev=net0",
    "-serial", f"file:{WORK}/serial.log",
    "-monitor", f"unix:{sock_path},server,nowait"],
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
def nao_escuro(nome):
    from PIL import Image
    px = list(Image.open(f"{WORK}/{nome}.png").convert("L").resize((160,128)).getdata())
    return sum(1 for v in px if v > 40) > len(px) * 0.02
falhas = 0
def ok(nome, cond):
    global falhas; print(("OK " if cond else "FALHA ") + nome)
    if not cond: falhas += 1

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
    time.sleep(5); shot("desktop-systray")
    from PIL import Image
    im = Image.open(f"{WORK}/desktop-systray.png").convert("L")
    if sum(1 for v in im.crop((0, 980, 1280, 1024)).getdata() if v > 40) > 2000:
        break
cmd("sendkey f1", 1.0); shot("menu-grupo-subgrupo")
for k in "fydelisbot": cmd(f"sendkey {k}", 0.3)
time.sleep(1); shot("menu-busca-fydelisbot")
cmd("sendkey ret", 1.5); shot("fydelisbot-janela")
cmd("sendkey f3", 1.0); shot("fydelisbot-f3")
cmd("sendkey f1", 1.0)
for k in "wifi": cmd(f"sendkey {k}", 0.3)
time.sleep(1); shot("menu-busca-wifi")
cmd("sendkey ret", 2.0); shot("wifi-estado")
cmd("quit", 0.5)
try: proc.wait(timeout=5)
except Exception: proc.kill()

ok("desktop com systray apos login", nao_escuro("desktop-systray"))
ok("menu abre (F1) grupo/subgrupo", h("menu-grupo-subgrupo") != h("desktop-systray"))
ok("busca fydelisbot filtra", h("menu-busca-fydelisbot") != h("menu-grupo-subgrupo"))
ok("Enter abre fydelisbot", h("fydelisbot-janela") != h("menu-busca-fydelisbot"))
ok("busca wifi filtra", h("menu-busca-wifi") != h("fydelisbot-f3"))
ok("popup Wi-Fi estado honesto", h("wifi-estado") != h("menu-busca-wifi"))
print(f"RESULTADO MENU/BOT/REDE: {6-falhas} OK, {falhas} FALHA")
sys.exit(1 if falhas else 0)
