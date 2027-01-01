#!/usr/bin/env python3
"""Estrutura de pastas carregada no boot (QEMU, disco real da imagem).

Boot 1 (imagem nova): serial ESTRUTURA com pastas criadas e falhas=0;
terminal `estrutura`, cria pasta do dono e copia um arquivo dele.
Reinicia no MESMO disco: serial ESTRUTURA criadas=0, tudo preservado;
confere no FAT32 (mdir) pasta/arquivo do dono e os padroes
(sistema.fcfg, desktop.json, menu .fydmenu, lixeira/indice.json).
Autor: Adiel Santos Fontes (fyd_).
Uso: python3 tests/test_estrutura_qemu.py [build/fydelterm.img]
"""
import os, re, shutil, socket, subprocess, sys, time
from PIL import Image

IMG = sys.argv[1] if len(sys.argv) > 1 else "build/fydelterm.img"
WORK = os.path.join("build", "teste-estrutura"); os.makedirs(WORK, exist_ok=True)
falhas = 0
def ok(nome, cond):
    global falhas; print(("OK " if cond else "FALHA ") + nome, flush=True)
    if not cond: falhas += 1

disco = os.path.join(WORK, "boot.img"); shutil.copyfile(IMG, disco)
sock_path = os.path.join(WORK, "mon-est.sock")
serial = os.path.join(WORK, "serial.log")
for c in (sock_path, serial):
    try: os.unlink(c)
    except FileNotFoundError: pass

proc = subprocess.Popen(
    ["qemu-system-x86_64", "-boot", "c", "-m", "512M", "-smp", "2",
     "-display", "none", "-device", "VGA,xres=1366,yres=768",
     "-netdev", "user,id=net0", "-device", "e1000,netdev=net0",
     "-serial", f"file:{serial}",
     "-monitor", f"unix:{sock_path},server,nowait",
     "-drive", f"format=raw,file={disco},if=ide,index=0,media=disk"],
    stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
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
    def digitar(texto, espera=0.35):
        mapa = {" ": "spc", "/": "kp_divide", ".": "dot", "_": "shift-minus",
                "-": "minus"}
        for ch in texto:
            chave = mapa.get(ch, ch)
            if ch.isupper(): chave = "shift-" + ch.lower()
            cmd(f"sendkey {chave}", espera)
        cmd("sendkey ret", 1.2)
    def linhas_estrutura():
        try:
            with open(serial, errors="ignore") as fh:
                return re.findall(
                    r"ESTRUTURA pastas=(\d+) criadas=(\d+) preservadas=(\d+) "
                    r"arquivos_criados=(\d+) arquivos_preservados=(\d+) "
                    r"falhas=(\d+)", fh.read())
        except FileNotFoundError:
            return []
    def esperar_estrutura(n, limite=240):
        fim = time.time() + limite
        while time.time() < fim:
            linhas = linhas_estrutura()
            if len(linhas) >= n: return linhas
            time.sleep(3)
        return linhas_estrutura()

    # Boot 1: terminal (tecla 1 no menu de boot)
    linhas = esperar_estrutura(1)
    ok("boot carrega estrutura (serial ESTRUTURA)", len(linhas) >= 1)
    if linhas:
        total, criadas, _p, arq_c, _ap, fal = map(int, linhas[0])
        ok(f"estrutura completa no boot ({total} pastas)", total >= 40)
        ok(f"pastas que faltavam criadas ({criadas})", criadas > 0)
        ok(f"arquivos padrao criados ({arq_c})", arq_c >= 4)
        ok("sem falha ao montar estrutura", fal == 0)
    time.sleep(20); cmd("sendkey 1", 1.0); time.sleep(8)
    digitar("estrutura", 0.35); time.sleep(3); shot("estrutura-boot1")
    digitar("criar_pasta /fyd/usuario/projetos/meuteste", 0.3); time.sleep(2)
    digitar("copiar /fyd/config/desktop.json /fyd/usuario/documentos/meu.json",
            0.3); time.sleep(2)
    digitar("listar /fyd/usuario/documentos", 0.35); time.sleep(2)
    shot("documentos-boot1")

    # Reinicia no mesmo disco: nada pode ser apagado/sobrescrito
    cmd("system_reset", 2.0)
    linhas = esperar_estrutura(2)
    ok("reboot carrega estrutura de novo", len(linhas) >= 2)
    if len(linhas) >= 2:
        total, criadas, preservadas, arq_c, arq_p, fal = map(int, linhas[1])
        ok(f"reboot nao recria pasta (criadas={criadas})", criadas == 0)
        ok(f"todas as pastas preservadas ({preservadas}/{total})",
           preservadas == total)
        ok(f"arquivos padrao preservados ({arq_p}), nenhum sobrescrito",
           arq_p >= 4 and arq_c == 0)
        ok("reboot sem falha de estrutura", fal == 0)
    time.sleep(20); cmd("sendkey 1", 1.0); time.sleep(8)
    digitar("estrutura", 0.35); time.sleep(3); shot("estrutura-reboot")
    digitar("listar /fyd/usuario/projetos", 0.35); time.sleep(2)
    shot("projetos-reboot")
    digitar("listar /fyd", 0.35); time.sleep(2); shot("fyd-reboot")
finally:
    proc.terminate()
    try: proc.wait(timeout=10)
    except Exception: proc.kill()

# Confere direto no FAT32 da imagem (particao em 40960*512)
offset = 40960 * 512
def mdir(caminho):
    r = subprocess.run(["mdir", "-i", f"{disco}@@{offset}", "-b", caminho],
                       capture_output=True, text=True)
    return r.stdout.upper()
ok("pasta do dono preservada no disco (meuteste)",
   "MEUTESTE" in mdir("::/FYD/USUARIO/PROJETOS"))
ok("arquivo do dono preservado no disco (meu.json)",
   "MEU" in mdir("::/FYD/USUARIO/DOCUMENT"))
cfg = mdir("::/FYD/CONFIG")
ok("config com sistema.fcfg + desktop.json + menu no disco",
   "SISTEMA" in cfg and "DESKTOP" in cfg and "MENU_PRI" in cfg)
ok("lixeira com indice.json no disco",
   "INDICE" in mdir("::/FYD/LIXEIRA"))
ok("pastas do usuario no disco",
   all(n in mdir("::/FYD/USUARIO")
       for n in ("DOCUMENT", "IMAGENS", "MUSICA", "DOWNLOAD", "PROJETOS")))

print(f"RESULTADO estrutura: {falhas} FALHA")
sys.exit(1 if falhas else 0)
