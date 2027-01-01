#!/usr/bin/env python3
"""Gera a ISO bootavel do FydelisTechOS (fyd_), sem genisoimage/xorriso.

ISO9660 + El Torito: a imagem de boot e o disco hibrido completo
(build/fydelterm.img) em emulacao de disco rigido, entao o bootloader
le o kernel pelo mesmo LBA do disco e o instalador (comando
`instalar`) encontra a origem em /BOOT/BOOT.IMG dentro da ISO.
Autor: Adiel Santos Fontes.
Uso: gerar_iso.py <fydelterm.img> <BOOTX64.EFI> <saida.iso>
"""
import os
import struct
import sys
import time

SETOR = 2048


def ambos16(v):
    return struct.pack("<H", v) + struct.pack(">H", v)


def ambos32(v):
    return struct.pack("<I", v) + struct.pack(">I", v)


def data_registro():
    t = time.gmtime()
    return bytes([t.tm_year - 1900, t.tm_mon, t.tm_mday,
                  t.tm_hour, t.tm_min, t.tm_sec, 0])


def registro_dir(extent, tamanho, diretorio, nome):
    nome_b = nome if isinstance(nome, bytes) else nome.encode("ascii")
    tam = 33 + len(nome_b)
    if tam % 2:
        tam += 1
    r = bytearray(tam)
    r[0] = tam
    struct.pack_into("<I", r, 2, extent)
    struct.pack_into(">I", r, 6, extent)
    struct.pack_into("<I", r, 10, tamanho)
    struct.pack_into(">I", r, 14, tamanho)
    r[18:25] = data_registro()
    r[25] = 2 if diretorio else 0
    struct.pack_into("<H", r, 28, 1)
    struct.pack_into(">H", r, 30, 1)
    r[32] = len(nome_b)
    r[33:33 + len(nome_b)] = nome_b
    return bytes(r)


def bloco_dir(registros):
    """Registros nunca cruzam setor de 2048 (ISO9660)."""
    saida = bytearray()
    for r in registros:
        resto = SETOR - (len(saida) % SETOR)
        if len(r) > resto:
            saida += bytes(resto)
        saida += r
    while len(saida) % SETOR:
        saida.append(0)
    return bytes(saida)


class No:
    def __init__(self, nome, dados=None, diretorio=False):
        self.nome = nome            # nome ISO9660 (8.3 maiusculo)
        self.dados = dados or b""
        self.diretorio = diretorio
        self.filhos = []
        self.extent = 0
        self.tamanho = 0
        self.pai = None

    def adicionar(self, filho):
        filho.pai = self
        self.filhos.append(filho)
        return filho


def main():
    if len(sys.argv) != 4:
        raise SystemExit(__doc__)
    img_path, efi_path, iso_path = sys.argv[1:4]
    with open(img_path, "rb") as fh:
        boot_img = fh.read()
    efi = b""
    if os.path.exists(efi_path):
        with open(efi_path, "rb") as fh:
            efi = fh.read()
    readme = (
        "FYDELISTECHOS - ISO BOOTAVEL\r\n"
        "Autor: Adiel Santos Fontes (fyd_)\r\n\r\n"
        "1. Grave esta ISO num DVD/pendrive ou ligue na maquina virtual.\r\n"
        "2. Ligue pelo CD/DVD: abre o menu de boot, tecla 2 = desktop,\r\n"
        "   tecla 1 = terminal.\r\n"
        "3. Para instalar num disco de teste, no terminal digite:\r\n"
        "      instalar\r\n"
        "   Confira modelo/serial/tamanho do disco alvo. So confirme\r\n"
        "   com:  instalar APAGAR\r\n"
        "   O instalador faz backup antes de apagar e nunca apaga o\r\n"
        "   disco principal sem um alvo identificado.\r\n"
        "4. AVISO: faca backup dos seus dados antes. Primeiro num disco\r\n"
        "   de teste, nunca direto no disco principal.\r\n"
    ).encode("ascii")

    raiz = No("", diretorio=True)
    boot = raiz.adicionar(No("BOOT", diretorio=True))
    boot_img_no = boot.adicionar(No("BOOT.IMG;1", boot_img))
    if efi:
        efi_dir = raiz.adicionar(No("EFI", diretorio=True))
        efi_boot = efi_dir.adicionar(No("BOOT", diretorio=True))
        efi_boot.adicionar(No("BOOTX64.EFI;1", efi))
    raiz.adicionar(No("README.TXT;1", readme))
    catalogo = raiz.adicionar(No("BOOTCAT.BIN;1", bytes(SETOR)))

    diretorios = []

    def coletar(no):
        if no.diretorio:
            diretorios.append(no)
            for f in no.filhos:
                coletar(f)
    coletar(raiz)

    # Layout: 0-15 sistema, 16 PVD, 17 boot record, 18 terminador,
    # 19 path table L, 20 path table M, depois diretorios e arquivos.
    proximo = 21
    for d in diretorios:
        d.extent = proximo
        proximo += 1            # cada diretorio cabe num setor aqui
        d.tamanho = SETOR

    def registros_dir(d):
        regs = [registro_dir(d.extent, SETOR, True, b"\x00"),
                registro_dir(d.pai.extent if d.pai else d.extent,
                             SETOR, True, b"\x01")]
        for f in sorted(d.filhos, key=lambda x: x.nome):
            regs.append(registro_dir(f.extent, f.tamanho, f.diretorio,
                                     f.nome))
        return bloco_dir(regs)

    arquivos = []

    def coletar_arquivos(no):
        if not no.diretorio:
            arquivos.append(no)
        for f in no.filhos:
            coletar_arquivos(f)
    coletar_arquivos(raiz)
    for a in arquivos:
        a.extent = proximo
        a.tamanho = len(a.dados)
        proximo += max(1, (len(a.dados) + SETOR - 1) // SETOR)
    total_setores = proximo

    # Catalogo El Torito: entrada de validacao + boot disco rigido.
    cat = bytearray(SETOR)
    cat[0] = 1                  # validation entry
    cat[1] = 0                  # plataforma x86
    cat[30] = 0x55
    cat[31] = 0xAA
    soma = sum(struct.unpack("<16H", cat[:32])) & 0xFFFF
    struct.pack_into("<H", cat, 28, (-soma) & 0xFFFF)
    ini = 32
    cat[ini] = 0x88             # bootavel
    cat[ini + 1] = 4            # emulacao de disco rigido
    struct.pack_into("<H", cat, ini + 2, 0)       # segmento 0x7C0
    cat[ini + 4] = 0            # tipo de sistema
    struct.pack_into("<H", cat, ini + 6, 1)       # setores virtuais
    struct.pack_into("<I", cat, ini + 8, boot_img_no.extent)
    catalogo.dados = bytes(cat)

    def path_table(big_endian):
        saida = bytearray()
        for idx, d in enumerate(diretorios):
            nome = b"\x00" if d is raiz else d.nome.encode("ascii")
            pai_idx = 1
            if d.pai is not None:
                pai_idx = diretorios.index(d.pai) + 1
            fmt = ">" if big_endian else "<"
            rec = bytearray()
            rec.append(len(nome))
            rec.append(0)
            rec += struct.pack(fmt + "I", d.extent)
            rec += struct.pack(fmt + "H", pai_idx)
            rec += nome
            if len(rec) % 2:
                rec.append(0)
            saida += rec
        return bytes(saida)

    pt_l = path_table(False)
    pt_m = path_table(True)

    def descritor(tipo, ident=b"CD001"):
        d = bytearray(SETOR)
        d[0] = tipo
        d[1:6] = ident
        d[6] = 1
        return d

    pvd = descritor(1)
    pvd[8:40] = b"FYDELISTECH".ljust(32, b" ")
    pvd[40:72] = b"FYDELISTECHOS_V5".ljust(32, b" ")
    pvd[80:88] = ambos32(total_setores)
    pvd[120:124] = ambos16(1)           # volume set size
    pvd[124:128] = ambos16(1)           # volume sequence
    pvd[128:132] = ambos16(SETOR)       # tamanho logico do bloco
    pvd[132:140] = ambos32(len(pt_l))   # tamanho da path table
    struct.pack_into("<I", pvd, 140, 19)
    struct.pack_into(">I", pvd, 148, 20)
    raiz_reg = registro_dir(raiz.extent, SETOR, True, b"\x00")
    pvd[156:156 + len(raiz_reg)] = raiz_reg
    pvd[318:446] = b"FYDELISTECHOS".ljust(128, b" ")
    pvd[446:574] = b"ADIEL SANTOS FONTES".ljust(128, b" ")
    pvd[574:702] = b"FYDELISTECH".ljust(128, b" ")
    pvd[702:739] = b"FYDELISTECHOS".ljust(37, b" ")
    agora = time.strftime("%Y%m%d%H%M%S00", time.gmtime()).encode()
    for off in (813, 830, 847, 864):
        pvd[off:off + 16] = agora
        pvd[off + 16] = 0
    pvd[881] = 1                        # file structure version

    boot_rec = descritor(0)
    boot_rec[7:39] = b"EL TORITO SPECIFICATION".ljust(32, b"\x00")  # zeros: SeaBIOS compara os 32 bytes
    struct.pack_into("<I", boot_rec, 71, catalogo.extent)

    terminador = descritor(255)

    with open(iso_path, "wb") as iso:
        iso.write(bytes(16 * SETOR))
        iso.write(bytes(pvd))
        iso.write(bytes(boot_rec))
        iso.write(bytes(terminador))
        iso.write(pt_l.ljust(SETOR, b"\x00"))
        iso.write(pt_m.ljust(SETOR, b"\x00"))
        for d in diretorios:
            assert iso.tell() == d.extent * SETOR
            iso.write(registros_dir(d))
        for a in arquivos:
            assert iso.tell() == a.extent * SETOR, a.nome
            iso.write(a.dados)
            resto = (-len(a.dados)) % SETOR
            if resto:
                iso.write(bytes(resto))
    print(f"ISO pronta: {iso_path} ({os.path.getsize(iso_path)} bytes, "
          f"{total_setores} setores, boot em emulacao de disco rigido)")


if __name__ == "__main__":
    main()
