#!/usr/bin/env python3
"""V5.4.2: HTTPS digitado + energia sem travar (QEMU, cliques reais).

- Fydelis-Web: https://10.0.2.2:18443/ (TLS local) abre codigo=200;
  https://www.adielfontes.com.br e fydelistechos.com.br abrem ou dao
  erro por etapa (DNS/TCP/TLS/HTTP), nunca a mensagem antiga nem panic.
- Menu: Reiniciar -> Cancelar; Desligar -> Cancelar; Bloquear volta ao
  login; entra de novo; Desligar -> Desligar agora encerra o QEMU
  (ACPI _S5_ de verdade, sem tela congelada).
Autor: Adiel Santos Fontes (fyd_).
Uso: python3 tests/test_v542_qemu.py [build/fydelterm.img]
"""
import hashlib, json, os, shutil, socket, ssl, subprocess, sys
import threading, time
from PIL import Image

IMG = sys.argv[1] if len(sys.argv) > 1 else "build/fydelterm.img"
WORK = os.path.join("build", "teste-v542"); os.makedirs(WORK, exist_ok=True)
falhas = 0
def ok(nome, cond):
    global falhas; print(("OK " if cond else "FALHA ") + nome, flush=True)
    if not cond: falhas += 1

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
        corpo = b"<html><head><title>HTTPS OK</title></head><body>" \
                b"<h1>FydelisTechOS HTTPS OK</h1></body></html>\n"
        s.sendall(b"HTTP/1.1 200 OK\r\nContent-Type: text/html\r\n"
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

disco = os.path.join(WORK, "disco.img"); shutil.copyfile(IMG, disco)
offset = 40960 * 512
subprocess.run(["python3", "scripts/injetar_fat32.py", disco,
                str(offset), f"{WORK}/ca.der",
                "/FYD/SEGURANC/RAIZ.DER"], check=True)

sock_path = os.path.join(WORK, "mon.sock")
for c in (sock_path, sock_path + ".qmp"):
    try: os.unlink(c)
    except FileNotFoundError: pass
serial = os.path.join(WORK, "serial.log")
proc = subprocess.Popen(["qemu-system-x86_64",
    "-drive", f"format=raw,file={disco},if=ide,index=0,media=disk",
    "-boot", "c", "-m", "512M", "-smp", "2", "-display", "none",
    "-cpu", "qemu64,-rdrand",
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
    def log_serial():
        try:
            with open(serial, errors="ignore") as fh: return fh.read()
        except FileNotFoundError:
            return ""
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
    def desktop_ok(im):
        rgb = im.convert("RGB"); L, A = rgb.size
        # botao roxo grande do login = ainda nao e desktop
        roxos = sum(1 for px in rgb.crop((L//3, A//2, 2*L//3, A//2+90)).getdata()
                    if px[0] > 110 and px[1] < 120 and px[2] > 190)
        g = im.convert("L")
        barra = sum(1 for v in g.crop((0, A - 44, L, A)).getdata() if v > 40)
        return barra > 2000 and roxos < 3000
    def esperar_desktop(nome, tentativas=72):
        for _ in range(tentativas):
            time.sleep(5); im = shot(nome)
            if desktop_ok(im):
                return im
        return shot(nome)
    def entrar():
        for k in ["shift-a", "d", "i", "e", "l", "tab", "caps_lock", "s",
                  "e", "n", "h", "a", "caps_lock", "1", "2", "3", "shift-1"]:
            cmd(f"sendkey {k}", 0.8)
        time.sleep(1); cmd("sendkey ret", 1.0)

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
    ok("login mostra versao nova no serial",
       "V5.4.2-https-energia" in log_serial())
    time.sleep(6); entrar()
    desktop = esperar_desktop("desktop")
    ok("desktop sem panic", sem_panic(desktop))
    L, A = desktop.size; taskbar_y = A - 38
    time.sleep(15)

    def navegar(url, marcador, nome, limite=100):
        clicar(450, 70 + 46, 0.8)
        for _ in range(40): cmd("sendkey backspace", 0.12)
        digitar(url); cmd("sendkey ret", 1.0)
        for _ in range(limite // 5):
            time.sleep(5)
            if marcador in log_serial(): break
        im = shot(nome)
        return im

    clicar(100, 168, 4.0); shot("web")
    im = navegar("https://10.0.2.2:18443/",
                 "WEB OK https://10.0.2.2 codigo=200", "web-https", 60)
    ok("HTTPS digitado abre (TLS local codigo=200)",
       "WEB OK https://10.0.2.2 codigo=200" in log_serial()
       and sem_panic(im))
    shutil.copyfile(f"{WORK}/web-https.png", "captura-v542-https.png")

    for url, host, nome in (
            ("https://www.adielfontes.com.br", "www.adielfontes.com.br",
             "web-adielfontes"),
            ("fydelistechos.com.br", "fydelistechos.com.br", "web-site")):
        im = navegar(url, f"WEB OK https://{host}", nome, 15)
        log = log_serial()
        if f"WEB OK https://{host}" not in log:
            for _ in range(18):
                time.sleep(5); log = log_serial()
                if f"WEB ERRO {host}" in log: break
            im = shot(nome)
        ok(f"{url} abre ou erro por etapa (sem mensagem antiga/panic)",
           (f"WEB OK https://{host}" in log
            or f"WEB ERRO {host}" in log) and sem_panic(im))
    shutil.copyfile(f"{WORK}/web-site.png", "captura-v542-fydelistechos.png")

    # menu: geometria 1360x768 (rodape y=692, botoes x 88/238/388)
    def abrir_menu():
        clicar(29, taskbar_y + 19, 1.6)
    # Reiniciar -> Cancelar (dialogo centro: cancelar x=791,y=447)
    abrir_menu(); shot("menu")
    clicar(238, A - 52, 1.6); shot("reiniciar-confirmar")
    ok("Reiniciar pede confirmacao",
       h("reiniciar-confirmar") != h("menu")
       and sem_panic(Image.open(f"{WORK}/reiniciar-confirmar.png")))
    clicar(791, 447, 1.6); shot("reiniciar-cancelado")
    ok("Cancelar reinicio volta ao desktop",
       h("reiniciar-cancelado") != h("reiniciar-confirmar"))
    # Desligar -> Cancelar
    abrir_menu(); clicar(388, A - 52, 1.6); shot("desligar-confirmar")
    ok("Desligar pede confirmacao",
       h("desligar-confirmar") != h("reiniciar-cancelado"))
    shutil.copyfile(f"{WORK}/desligar-confirmar.png",
                    "captura-v542-desligar-confirmar.png")
    clicar(791, 447, 1.6); shot("desligar-cancelado")
    ok("Cancelar desligamento volta ao desktop",
       h("desligar-cancelado") != h("desligar-confirmar"))
    # Bloquear -> login -> entra de novo
    abrir_menu(); clicar(88, A - 57, 3.0); shot("bloqueado")
    ok("Bloquear volta ao login sem travar",
       h("bloqueado") != h("desligar-cancelado")
       and sem_panic(Image.open(f"{WORK}/bloqueado.png")))
    shutil.copyfile(f"{WORK}/bloqueado.png", "captura-v542-bloquear.png")
    time.sleep(6); entrar()
    desktop2 = esperar_desktop("desktop2", tentativas=18)
    if not desktop_ok(desktop2):
        entrar()  # segunda tentativa se a primeira caiu fora de foco
        desktop2 = esperar_desktop("desktop2", tentativas=24)
    ok("login de novo apos bloquear", sem_panic(desktop2))
    time.sleep(8)
    # Desligar -> Desligar agora: QEMU tem que encerrar (ACPI _S5_)
    abrir_menu(); clicar(388, A - 52, 1.6); shot("desligar-final")
    clicar(568, 447, 1.0)
    try:
        rc = proc.wait(timeout=60)
        desligou = True
    except Exception:
        desligou = False; rc = None
    print("QEMU encerrou:", desligou, "rc=", rc, flush=True)
    for linha in log_serial().splitlines():
        if "ENERGIA" in linha: print(" ", linha)
    ok("Desligar agora desliga a VM (ACPI, sem tela congelada)", desligou)
finally:
    if proc.poll() is None:
        proc.terminate()
        try: proc.wait(timeout=10)
        except Exception: proc.kill()
    srv.close()
print(f"RESULTADO v542: {falhas} FALHA")
sys.exit(1 if falhas else 0)
