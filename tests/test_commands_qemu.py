#!/usr/bin/env python3
"""Commands profissional no terminal: ajuda por categoria/comando,
erro com sugestao e comandos principais. Autor: Adiel Santos Fontes (fyd_).
Uso: PATH=build/fydbin:$PATH python3 tests/test_commands_qemu.py [img]
"""
import hashlib, os, shutil, socket, subprocess, sys, time
from PIL import Image
IMG = sys.argv[1] if len(sys.argv) > 1 else "build/fydelterm.img"
WORK = os.path.join("build", "teste-commands"); os.makedirs(WORK, exist_ok=True)
falhas = 0
def ok(nome, cond):
    global falhas; print(("OK " if cond else "FALHA ") + nome, flush=True)
    if not cond: falhas += 1
disco = os.path.join(WORK, "disco.img"); shutil.copyfile(IMG, disco)
sock_path = os.path.join(WORK, "mon.sock")
try: os.unlink(sock_path)
except FileNotFoundError: pass
serial = os.path.join(WORK, "serial.log")
proc = subprocess.Popen(["qemu-system-x86_64",
    "-drive", f"format=raw,file={disco},if=ide,index=0,media=disk",
    "-boot", "c", "-m", "512M", "-smp", "2", "-display", "none",
    "-device", "VGA,xres=1366,yres=768",
    "-netdev", "user,id=net0", "-device", "e1000,netdev=net0",
    "-serial", f"file:{serial}",
    "-monitor", f"unix:{sock_path},server,nowait"],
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
    def digitar(texto, espera=0.32):
        mapa = {" ": "spc", "/": "slash", "_": "shift-minus", ".": "dot"}
        for ch in texto:
            chave = mapa.get(ch, ch)
            if ch.isupper(): chave = "shift-" + ch.lower()
            cmd(f"sendkey {chave}", espera)
        cmd("sendkey ret", 1.6)
    def hash_png(nome):
        with open(f"{WORK}/{nome}.png", "rb") as fh:
            return hashlib.sha256(fh.read()).hexdigest()
    time.sleep(45); cmd("sendkey 1", 1.0); time.sleep(8)
    shot("terminal")
    casos = [("ajuda", "ajuda-categorias"), ("ajuda rede", "ajuda-rede"),
             ("ajuda internet", "ajuda-internet"), ("ajudaa", "ajuda-erro"),
             ("versao", "versao"), ("listar /fyd", "listar")]
    hashes = []
    for texto, nome in casos:
        digitar(texto); time.sleep(1.5); im = shot(nome)
        r, g, b = im.convert("RGB").getpixel((60, 20))[:3]
        ok(f"terminal respondeu: {texto}", not (r > 120 and g < 70 and b < 70))
        hashes.append(hash_png(nome))
    ok("telas de ajuda diferentes entre si", len(set(hashes[:4])) == 4)
    with open(serial, errors="ignore") as fh: log = fh.read()
    for texto, _ in casos:
        ok(f"serial registrou CMD {texto}", f" {texto.split()[0]}" in log)
    shutil.copyfile(f"{WORK}/ajuda-categorias.png", "captura-v541-ajuda.png")
    shutil.copyfile(f"{WORK}/ajuda-rede.png", "captura-v541-ajuda-rede.png")
    shutil.copyfile(f"{WORK}/ajuda-internet.png", "captura-v541-ajuda-internet.png")
    shutil.copyfile(f"{WORK}/ajuda-erro.png", "captura-v541-ajuda-erro.png")
finally:
    proc.terminate()
    try: proc.wait(timeout=10)
    except Exception: proc.kill()
print(f"RESULTADO commands QEMU: {falhas} FALHA")
sys.exit(1 if falhas else 0)
