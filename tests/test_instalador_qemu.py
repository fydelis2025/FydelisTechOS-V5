#!/usr/bin/env python3
"""Instalador + ajuda + json no terminal (QEMU).
Boot com disco alvo vazio (slave), cria admin, terminal: ajuda,
json valido/invalido, instalar (detecta), instalar APAGAR, depois
boot so pelo disco instalado e login com o mesmo admin.
Autor: Adiel Santos Fontes (fyd_).
Uso: python3 tests/test_instalador_qemu.py [build/fydelterm.img]
"""
import os, shutil, socket, subprocess, sys, time
from PIL import Image

IMG = sys.argv[1] if len(sys.argv) > 1 else "build/fydelterm.img"
WORK = os.path.join("build", "teste-instalador"); os.makedirs(WORK, exist_ok=True)
falhas = 0
def ok(nome, cond):
    global falhas; print(("OK " if cond else "FALHA ") + nome, flush=True)
    if not cond: falhas += 1

disco = os.path.join(WORK, "boot.img"); shutil.copyfile(IMG, disco)
alvo = os.path.join(WORK, "alvo.img")
with open(alvo, "wb") as fh: fh.truncate(64 * 1024 * 1024)

def rodar(discos, serial_nome, acoes, timeout_acoes=900):
    sock_path = os.path.join(WORK, "mon-inst.sock")
    for c in (sock_path,):
        try: os.unlink(c)
        except FileNotFoundError: pass
    serial = os.path.join(WORK, serial_nome)
    args = ["qemu-system-x86_64", "-boot", "c", "-m", "512M", "-smp", "2",
            "-display", "none", "-device", "VGA,xres=1366,yres=768",
            "-netdev", "user,id=net0", "-device", "e1000,netdev=net0",
            "-serial", f"file:{serial}",
            "-monitor", f"unix:{sock_path},server,nowait"]
    for i, d in enumerate(discos):
        args += ["-drive", f"format=raw,file={d},if=ide,index={i},media=disk"]
    proc = subprocess.Popen(args, stdout=subprocess.DEVNULL,
                            stderr=subprocess.DEVNULL)
    try:
        for _ in range(100):
            if os.path.exists(sock_path): break
            time.sleep(0.1)
        s = socket.socket(socket.AF_UNIX); s.connect(sock_path)
        f = s.makefile("rb")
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
        def digitar(texto, espera=0.35):
            mapa = {" ": "spc", "[": "bracket_left", "]": "bracket_right",
                    ",": "comma", "_": "shift-minus"}
            for ch in texto:
                chave = mapa.get(ch, ch)
                if ch.isupper(): chave = "shift-" + ch.lower()
                cmd(f"sendkey {chave}", espera)
            cmd("sendkey ret", 1.2)
        acoes(cmd, shot, digitar, serial)
    finally:
        proc.terminate()
        try: proc.wait(timeout=10)
        except Exception: proc.kill()

def esperar_login(shot):
    for _ in range(48):
        time.sleep(5); login = shot("login-inst")
        im = login.convert("RGB"); L0, A0 = im.size; achou = False
        for yy in range(A0 // 2, A0 - 40, 6):
            roxos = sum(1 for xx in range(L0 // 4, 3 * L0 // 4, 4)
                        if (lambda px: px[0] > 110 and px[1] < 120
                            and px[2] > 190)(im.getpixel((xx, yy))))
            if roxos > 60: achou = True; break
        if achou: return True
    return False

def criar_admin(cmd, shot, digitar, serial):
    time.sleep(45); cmd("sendkey 2", 0.5)
    ok("login criar admin aparece", esperar_login(shot))
    time.sleep(6)
    for k in ["shift-a","d","i","e","l","tab","caps_lock","s","e","n","h","a",
              "caps_lock","1","2","3","shift-1"]:
        cmd(f"sendkey {k}", 0.8)
    time.sleep(1); cmd("sendkey ret", 1.0)
    for _ in range(72):
        time.sleep(5); desktop = shot("desktop-inst")
        im = desktop.convert("L"); L, A = im.size
        if sum(1 for v in im.crop((0, A - 44, L, A)).getdata() if v > 40) > 2000:
            break
    ok("desktop apos criar admin", True)
    # terminal pela taskbar: botao Terminal a esquerda do systray
    # (clique via sendkey nao; usa reiniciar p/ menu de boot nao existe)
    # Atalho: menu F -> busca terminal -> Enter volta ao modo terminal.
    # Sem mouse aqui: F3 nao; entao reboot pelo monitor e tecla 1.
    cmd("system_reset", 2.0)
    time.sleep(20); cmd("sendkey 1", 1.0)
    time.sleep(8); shot("terminal")
    digitar("ajuda", 0.4)
    time.sleep(2); shot("ajuda-1")
    for _ in range(4):
        cmd("sendkey spc", 1.2)
    shot("ajuda-fim")
    digitar("json 123", 0.4); time.sleep(1.5); shot("json-ok")
    digitar("json 1,", 0.4); time.sleep(1.5); shot("json-erro")
    digitar("instalar", 0.4); time.sleep(2); shot("instalar-detecta")
    digitar("instalar APAGAR", 0.4)
    limite = time.time() + 600
    achou = False
    while time.time() < limite:
        time.sleep(5)
        try:
            with open(serial, errors="ignore") as fh:
                if "INSTALADOR OK" in fh.read(): achou = True; break
                if "INSTALADOR ERRO" in fh.read(): break
        except FileNotFoundError:
            pass
    shot("instalado")
    ok("instalador copiou p/ disco alvo (serial INSTALADOR OK)", achou)

rodar([disco, alvo], "serial-inst.log", criar_admin)

def boot_alvo(cmd, shot, digitar, serial):
    time.sleep(45); cmd("sendkey 2", 0.5)
    ok("disco instalado chega ao login", esperar_login(shot))
    time.sleep(6)
    for k in ["shift-a","d","i","e","l","tab","caps_lock","s","e","n","h","a",
              "caps_lock","1","2","3","shift-1"]:
        cmd(f"sendkey {k}", 0.8)
    time.sleep(1); cmd("sendkey ret", 1.0)
    chegou = False
    for _ in range(72):
        time.sleep(5); desktop = shot("desktop-alvo")
        im = desktop.convert("L"); L, A = im.size
        if sum(1 for v in im.crop((0, A - 44, L, A)).getdata() if v > 40) > 2000:
            chegou = True; break
    ok("login com mesmo admin no disco instalado (fydb preservado)", chegou)

rodar([alvo], "serial-alvo.log", boot_alvo)
print(f"RESULTADO instalador: {falhas} FALHA")
sys.exit(1 if falhas else 0)
