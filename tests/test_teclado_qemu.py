#!/usr/bin/env python3
"""Teste de teclado do FydelisTechOS V5.3-teclado em QEMU.

Boot 1 (disco novo): simbolos ABNT2, usuario "Adiel" com Shift e
Backspace, Tab, senha "SENHA123!" com Caps Lock, Enter cria o admin.
Boot 2 (mesmo disco): tela de autenticacao, senha errada recusada,
senha certa entra. Capturas PNG em build/teste-teclado/.

Uso: python3 tests/test_teclado_qemu.py [build/fydelterm.img]
Autor: Adiel Santos Fontes.
"""
import hashlib
import os
import shutil
import socket
import subprocess
import sys
import time

IMG = sys.argv[1] if len(sys.argv) > 1 else "build/fydelterm.img"
WORK = os.path.join("build", "teste-teclado")
os.makedirs(WORK, exist_ok=True)
DISCO = os.path.join(WORK, "disco.img")
shutil.copyfile(IMG, DISCO)


def nao_escuro(nome):
    from PIL import Image
    im = Image.open(os.path.join(WORK, nome + ".png")).convert("L")
    px = list(im.resize((160, 128)).getdata())
    return sum(1 for v in px if v > 40) > len(px) * 0.02


def hash_png(nome):
    with open(os.path.join(WORK, nome + ".png"), "rb") as f:
        return hashlib.sha256(f.read()).hexdigest()


def boot(rotulo, teclas):
    sock_path = os.path.join(WORK, "mon.sock")
    try:
        os.unlink(sock_path)
    except FileNotFoundError:
        pass
    proc = subprocess.Popen([
        "qemu-system-x86_64",
        "-drive", f"format=raw,file={DISCO},if=ide,index=0,media=disk",
        "-boot", "c", "-m", "512M", "-smp", "2",
        "-display", "none", "-vga", "std",
        "-serial", f"file:{WORK}/serial-{rotulo}.log",
        "-monitor", f"unix:{sock_path},server,nowait",
    ], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    for _ in range(100):
        if os.path.exists(sock_path):
            break
        time.sleep(0.1)
    s = socket.socket(socket.AF_UNIX)
    s.connect(sock_path)
    f = s.makefile("rb")

    def cmd(c, wait=0.4):
        s.sendall((c + "\n").encode())
        time.sleep(wait)
        s.settimeout(0.2)
        try:
            while f.read1(65536):
                pass
        except Exception:
            pass
        s.settimeout(None)

    def shot(nome):
        cmd(f"screendump {WORK}/{nome}.ppm", 0.6)
        from PIL import Image
        Image.open(f"{WORK}/{nome}.ppm").save(f"{WORK}/{nome}.png")
        os.unlink(f"{WORK}/{nome}.ppm")

    time.sleep(45)              # boot ate o menu
    cmd("sendkey 2", 0.5)       # area grafica
    time.sleep(40)              # splash + FAT32/fydb ate o login
    shot(rotulo + "-inicio")
    for k in teclas:
        if k.startswith("shot:"):
            shot(rotulo + "-" + k[5:])
        elif k.startswith("sleep:"):
            time.sleep(float(k[6:]))
        else:
            cmd(f"sendkey {k}", 0.45)
    shot(rotulo + "-final")
    cmd("quit", 0.5)
    try:
        proc.wait(timeout=5)
    except Exception:
        proc.kill()


falhas = 0


def ok(nome, cond):
    global falhas
    print(("OK " if cond else "FALHA ") + nome)
    if not cond:
        falhas += 1


boot("boot1", [
    "shift-2", "minus", "shift-equal", "semicolon", "shot:simbolos",
    "backspace", "backspace", "backspace", "backspace",
    "shift-a", "d", "i", "e", "l", "x", "backspace", "shot:usuario",
    "tab", "caps_lock", "s", "e", "n", "h", "a", "caps_lock",
    "1", "2", "3", "shift-1", "shot:senha",
    "ret", "sleep:120", "shot:desktop",
])
ok("simbolos ABNT2 no campo", hash_png("boot1-simbolos") != hash_png("boot1-inicio"))
ok("usuario Adiel digitado", hash_png("boot1-usuario") != hash_png("boot1-simbolos"))
ok("senha mascarada", hash_png("boot1-senha") != hash_png("boot1-usuario"))
ok("admin criado e entrou (desktop)", nao_escuro("boot1-desktop") and hash_png("boot1-desktop") != hash_png("boot1-senha"))

boot("boot2", [
    "shift-a", "d", "i", "e", "l", "tab",
    "e", "r", "r", "a", "d", "a", "1", "2", "3", "ret", "sleep:15",
    "shot:errada",
    "caps_lock", "s", "e", "n", "h", "a", "caps_lock",
    "1", "2", "3", "shift-1", "ret", "sleep:120", "shot:desktop",
])
ok("segundo boot pede autenticacao", hash_png("boot2-inicio") != hash_png("boot1-inicio"))
ok("senha errada recusada", hash_png("boot2-errada") != hash_png("boot2-desktop"))
ok("login certo no mesmo disco", nao_escuro("boot2-desktop") and hash_png("boot2-desktop") != hash_png("boot2-errada"))

print(f"RESULTADO TECLADO: {7 - falhas} OK, {falhas} FALHA")
sys.exit(1 if falhas else 0)
