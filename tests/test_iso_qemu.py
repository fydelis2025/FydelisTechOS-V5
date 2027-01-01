#!/usr/bin/env python3
"""ISO bootavel + instalador a partir da ISO (QEMU).
Boota pelo CD (El Torito), cria admin, desktop, terminal `instalar`
detecta origem ISO + disco alvo, `instalar APAGAR` instala, e o disco
instalado boota sozinho ate o login. Autor: Adiel Santos Fontes (fyd_).
Uso: python3 tests/test_iso_qemu.py [build/fydelistechos.iso]
"""
import json, os, shutil, socket, subprocess, sys, time
from PIL import Image

ISO = sys.argv[1] if len(sys.argv) > 1 else "build/fydelistechos.iso"
WORK = os.path.join("build", "teste-iso"); os.makedirs(WORK, exist_ok=True)
falhas = 0
def ok(nome, cond):
    global falhas; print(("OK " if cond else "FALHA ") + nome, flush=True)
    if not cond: falhas += 1

alvo = os.path.join(WORK, "alvo.img")
with open(alvo, "wb") as fh:
    fh.truncate(256 * 1024 * 1024)

def boot(args_extra, serial_nome):
    sock = os.path.join(WORK, serial_nome + ".sock")
    for c in (sock, sock + ".qmp"):
        try: os.unlink(c)
        except FileNotFoundError: pass
    serial = os.path.join(WORK, serial_nome + ".log")
    proc = subprocess.Popen(["qemu-system-x86_64"] + args_extra + [
        "-m", "512M", "-smp", "2", "-display", "none",
        "-device", "VGA,xres=1366,yres=768",
        "-netdev", "user,id=net0", "-device", "e1000,netdev=net0",
        "-serial", f"file:{serial}",
        "-monitor", f"unix:{sock},server,nowait",
        "-qmp", f"unix:{sock}.qmp,server,nowait"],
        stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    for _ in range(100):
        if os.path.exists(sock): break
        time.sleep(0.1)
    s = socket.socket(socket.AF_UNIX); s.connect(sock); f = s.makefile("rb")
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
    def log():
        try:
            with open(serial, errors="ignore") as fh: return fh.read()
        except FileNotFoundError:
            return ""
    return proc, cmd, shot, log

def sem_panic(im):
    r, g, b = im.convert("RGB").getpixel((60, 20))[:3]
    return not (r > 120 and g < 70 and b < 70)

def esperar_login(cmd, shot, nome):
    for _ in range(48):
        time.sleep(5); im = shot(nome)
        rgb = im.convert("RGB"); L, A = rgb.size
        for yy in range(A // 2, A - 40, 6):
            roxos = sum(1 for xx in range(L // 4, 3 * L // 4, 4)
                        if (lambda px: px[0] > 110 and px[1] < 120
                            and px[2] > 190)(rgb.getpixel((xx, yy))))
            if roxos > 60:
                return im
    return shot(nome)

def entrar(cmd):
    for k in ["shift-a", "d", "i", "e", "l", "tab", "caps_lock", "s",
              "e", "n", "h", "a", "caps_lock", "1", "2", "3", "shift-1"]:
        cmd(f"sendkey {k}", 0.8)
    time.sleep(1); cmd("sendkey ret", 1.0)

def esperar_desktop(shot, nome):
    for _ in range(36):
        time.sleep(5); im = shot(nome)
        rgb = im.convert("RGB"); L, A = rgb.size
        roxos = sum(1 for px in rgb.crop((L//3, A//2, 2*L//3, A//2+90)).getdata()
                    if px[0] > 110 and px[1] < 120 and px[2] > 190)
        g = im.convert("L")
        if roxos < 3000 and sum(1 for v in g.crop((0, A - 44, L, A)).getdata()
                                if v > 40) > 2000:
            return im
    return shot(nome)

# 1) ISO boota ate a tela de login/criar admin (sessao ISO avisa)
proc, cmd, shot, log = boot([
    "-drive", f"format=raw,file={alvo},if=ide,index=0,media=disk",
    "-cdrom", ISO, "-boot", "d"], "iso")
try:
    time.sleep(30); cmd("sendkey 2", 0.5)
    login = esperar_login(cmd, shot, "iso-login")
    ok("ISO boota ate o login (El Torito)", sem_panic(login)
       and "V5.4.2-https-energia" in log())
    shutil.copyfile(f"{WORK}/iso-login.png", "captura-v542-iso-login.png")
finally:
    if proc.poll() is None:
        proc.terminate()
        try: proc.wait(timeout=10)
        except Exception: proc.kill()

# 2) ISO + terminal: instalar detecta origem ISO, APAGAR instala
proc, cmd, shot, log = boot([
    "-drive", f"format=raw,file={alvo},if=ide,index=0,media=disk",
    "-cdrom", ISO, "-boot", "d"], "iso-inst")
try:
    time.sleep(30); cmd("sendkey 1", 2.0)
    shot("iso-terminal")
    for ch in "instalar":
        cmd(f"sendkey {ch}", 0.35)
    cmd("sendkey ret", 10.0); shot("iso-instalar")
    for ch in "instalar":
        cmd(f"sendkey {ch}", 0.35)
    cmd("sendkey spc", 0.35)
    for ch in "APAGAR":
        cmd(f"sendkey shift-{ch.lower()}", 0.35)
    cmd("sendkey ret", 1.0)
    for _ in range(60):
        time.sleep(5)
        if "INSTALADOR OK" in log() or "INSTALADOR ERRO" in log():
            break
    shot("iso-instalado")
    for linha in log().splitlines():
        if "INSTALADOR" in linha or "ISO" in linha:
            print(" ", linha)
    ok("instalador a partir da ISO instala no disco alvo",
       "INSTALADOR OK" in log())
    shutil.copyfile(f"{WORK}/iso-instalado.png",
                    "captura-v542-iso-instalador.png")
finally:
    if proc.poll() is None:
        proc.terminate()
        try: proc.wait(timeout=10)
        except Exception: proc.kill()

# disco instalado boota sozinho
proc, cmd, shot, log = boot([
    "-drive", f"format=raw,file={alvo},if=ide,index=0,media=disk",
    "-boot", "c"], "instalado")
try:
    time.sleep(30); cmd("sendkey 2", 0.5)
    login = esperar_login(cmd, shot, "instalado-login")
    ok("disco instalado pela ISO boota ate o login",
       sem_panic(login) and "V5.4.2-https-energia" in log())
    shutil.copyfile(f"{WORK}/instalado-login.png",
                    "captura-v542-iso-disco-instalado.png")
    time.sleep(6); entrar(cmd)
    desktop = esperar_desktop(shot, "instalado-desktop")
    ok("disco instalado chega ao desktop", sem_panic(desktop))
    shutil.copyfile(f"{WORK}/instalado-desktop.png",
                    "captura-v542-iso-desktop.png")
finally:
    if proc.poll() is None:
        proc.terminate()
        try: proc.wait(timeout=10)
        except Exception: proc.kill()
print(f"RESULTADO iso: {falhas} FALHA")
sys.exit(1 if falhas else 0)
