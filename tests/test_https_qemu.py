#!/usr/bin/env python3
"""HTTPS/TLS 1.3 no Fydelis-Web (QEMU user-net).

Sobe servidor TLS local no host (certificado com SAN IP:10.0.2.2,
assinado por CA de teste cuja raiz vai para /fyd/seguranca/raiz.der
na imagem de teste), abre o Fydelis-Web, digita o endereco HTTPS e
confere no serial "WEB OK https://10.0.2.2 codigo=200".
Depois digita fydelistechos.com.br (criterio da live): nesta VM a
saida publica pode estar bloqueada, entao aceita WEB OK ou WEB ERRO
com etapa clara (DNS/TCP/TLS), nunca travamento/panic.
Autor: Adiel Santos Fontes (fyd_).
Uso: python3 tests/test_https_qemu.py [build/fydelterm.img]
"""
import hashlib, json, os, shutil, socket, ssl, subprocess, sys
import threading, time
from PIL import Image

IMG = sys.argv[1] if len(sys.argv) > 1 else "build/fydelterm.img"
WORK = os.path.join("build", "teste-https"); os.makedirs(WORK, exist_ok=True)
falhas = 0
def ok(nome, cond):
    global falhas; print(("OK " if cond else "FALHA ") + nome, flush=True)
    if not cond: falhas += 1

# --- certificados de teste ---
def sh(*args):
    subprocess.run(args, check=True, capture_output=True)
ca_key, ca_crt = f"{WORK}/ca.key", f"{WORK}/ca.crt"
if not os.path.exists(ca_crt):
    sh("openssl", "req", "-x509", "-newkey", "rsa:2048", "-keyout", ca_key,
       "-out", ca_crt, "-days", "3650", "-nodes",
       "-subj", "/CN=Fydelis CA Teste",
       "-addext", "basicConstraints=critical,CA:TRUE")
    sh("openssl", "x509", "-in", ca_crt, "-outform", "DER",
       "-out", f"{WORK}/ca.der")
    sh("openssl", "req", "-newkey", "ec", "-pkeyopt",
       "ec_paramgen_curve:prime256v1", "-keyout", f"{WORK}/folha.key",
       "-out", f"{WORK}/folha.csr", "-nodes", "-subj", "/CN=10.0.2.2")
    with open(f"{WORK}/ext.cnf", "w") as fh:
        fh.write("subjectAltName=IP:10.0.2.2,DNS:localhost\n"
                 "extendedKeyUsage=serverAuth\nbasicConstraints=CA:FALSE")
    sh("openssl", "x509", "-req", "-in", f"{WORK}/folha.csr",
       "-CA", ca_crt, "-CAkey", ca_key, "-CAcreateserial",
       "-out", f"{WORK}/folha.crt", "-days", "365",
       "-extfile", f"{WORK}/ext.cnf")

ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
ctx.minimum_version = ssl.TLSVersion.TLSv1_3
ctx.maximum_version = ssl.TLSVersion.TLSv1_3
ctx.load_cert_chain(f"{WORK}/folha.crt", f"{WORK}/folha.key")
srv = socket.socket(); srv.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
srv.bind(("127.0.0.1", 18443)); srv.listen(5)
def atende(c):
    try:
        s = ctx.wrap_socket(c, server_side=True)
        print("servidor TLS:", s.version(), s.cipher()[0], flush=True)
        s.recv(4096)
        corpo = b"FydelisTechOS HTTPS OK\nPagina segura de verdade\n"
        s.sendall(b"HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\n"
                  b"Content-Length: " + str(len(corpo)).encode() +
                  b"\r\nConnection: close\r\n\r\n" + corpo)
        s.close()
    except Exception as e:
        print("servidor TLS erro:", e, flush=True)
def loop_srv():
    while True:
        try: c, _ = srv.accept()
        except Exception: return
        threading.Thread(target=atende, args=(c,), daemon=True).start()
threading.Thread(target=loop_srv, daemon=True).start()

# --- imagem de teste com raiz do dono ---
disco = os.path.join(WORK, "disco.img"); shutil.copyfile(IMG, disco)
offset = 40960 * 512
# FAT do kernel usa nomes 8.3 maiusculos truncados (SEGURANC)
for args in (["mmd", "-i", f"{disco}@@{offset}", "::/FYD"],
             ["mmd", "-i", f"{disco}@@{offset}", "::/FYD/SEGURANC"],
             ["mcopy", "-i", f"{disco}@@{offset}", f"{WORK}/ca.der",
              "::/FYD/SEGURANC/RAIZ.DER"]):
    r = subprocess.run(args, capture_output=True, text=True)
    print(" ".join(args[:3]), r.returncode, r.stderr.strip()[:120])

sock_path = os.path.join(WORK, "mon.sock")
for c in (sock_path, sock_path + ".qmp"):
    try: os.unlink(c)
    except FileNotFoundError: pass
serial = os.path.join(WORK, "serial.log")
proc = subprocess.Popen(["qemu-system-x86_64",
    "-drive", f"format=raw,file={disco},if=ide,index=0,media=disk",
    "-boot", "c", "-m", "512M", "-smp", "2", "-display", "none",
    "-cpu", "qemu64,-rdrand",  # regressao: sem RDRAND nao pode dar #UD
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
    def digitar(texto):
        mapa = {":": "shift-semicolon", "/": "slash", ".": "dot",
                "-": "minus"}
        for ch in texto:
            cmd(f"sendkey {mapa.get(ch, ch)}", 0.3)

    time.sleep(30); cmd("sendkey 2", 0.5)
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
    for k in ["shift-a", "d", "i", "e", "l", "tab", "caps_lock", "s", "e",
              "n", "h", "a", "caps_lock", "1", "2", "3", "shift-1"]:
        cmd(f"sendkey {k}", 0.8)
    time.sleep(1); cmd("sendkey ret", 1.0)
    for _ in range(72):
        time.sleep(5); desktop = shot("desktop")
        im = desktop.convert("L"); L, A = im.size
        if sum(1 for v in im.crop((0, A - 44, L, A)).getdata() if v > 40) > 2000:
            break
    ok("desktop sem panic", sem_panic(desktop))
    time.sleep(15)

    # Fydelis-Web pelo atalho, digita HTTPS local
    clicar(100, 168, 4.0); shot("web")
    clicar(450, 70 + 46, 0.8)
    for _ in range(30): cmd("sendkey backspace", 0.15)
    digitar("https://10.0.2.2:18443/")
    cmd("sendkey ret", 12.0); im = shot("web-https")
    with open(serial, errors="ignore") as fh: log = fh.read()
    print("SERIAL WEB:")
    for linha in log.splitlines():
        if "WEB" in linha or "INTERNET" in linha: print(" ", linha)
    ok("HTTPS local abre (WEB OK codigo=200)",
       "WEB OK https://10.0.2.2 codigo=200" in log and sem_panic(im))

    # Endereco do panic de Adiel: HTTPS completo, sem RDRAND na CPU
    clicar(450, 70 + 46, 0.8)
    for _ in range(40): cmd("sendkey backspace", 0.12)
    digitar("https://www.adielfontes.com.br")
    cmd("sendkey ret", 65.0); im = shot("web-adielfontes")
    with open(serial, errors="ignore") as fh: log = fh.read()
    for linha in log.splitlines():
        if "WEB" in linha: print(" ", linha)
    ok("https://www.adielfontes.com.br abre ou erro por etapa (sem panic)",
       ("WEB OK https://www.adielfontes.com.br" in log or
        "WEB ERRO www.adielfontes.com.br" in log) and sem_panic(im))
    shutil.copyfile(f"{WORK}/web-adielfontes.png", "captura-v541-adielfontes.png")

    # Criterio da live: digitar fydelistechos.com.br
    clicar(450, 70 + 46, 0.8)
    for _ in range(40): cmd("sendkey backspace", 0.12)
    digitar("fydelistechos.com.br")
    cmd("sendkey ret", 65.0); im = shot("web-site")
    with open(serial, errors="ignore") as fh: log = fh.read()
    for linha in log.splitlines():
        if "WEB" in linha: print(" ", linha)
    ok("digitar fydelistechos.com.br abre ou erro por etapa (sem travar)",
       ("WEB OK https://fydelistechos.com.br" in log or
        "WEB ERRO fydelistechos.com.br" in log) and sem_panic(im))
    shutil.copyfile(f"{WORK}/web-site.png", "captura-v541-fydelistechos.png")
finally:
    proc.terminate()
    try: proc.wait(timeout=10)
    except Exception: proc.kill()
    srv.close()
print(f"RESULTADO https: {falhas} FALHA")
sys.exit(1 if falhas else 0)
