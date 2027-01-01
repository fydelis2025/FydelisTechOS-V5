#!/usr/bin/env python3
"""Converte a imagem crua em VHD fixo (VirtualBox) sem VBoxManage.
Autor: Adiel Santos Fontes (fyd_).
Uso: gerar_vhd.py <imagem.img> <saida.vhd>
"""
import os
import struct
import sys
import time
import uuid


def geometria(tamanho):
    total_setores = tamanho // 512
    if total_setores > 65535 * 16 * 255:
        total_setores = 65535 * 16 * 255
    if total_setores >= 65535 * 16 * 63:
        spt, cabecas = 255, 16
        cil = total_setores // (spt * cabecas)
    else:
        spt = 17
        cth = total_setores // spt
        cabecas = (cth + 1023) // 1024
        if cabecas < 4:
            cabecas = 4
        if cth >= cabecas * 1024 or cabecas > 16:
            spt, cabecas = 31, 16
            cth = total_setores // spt
        if cth >= cabecas * 1024:
            spt, cabecas = 63, 16
            cth = total_setores // spt
        cil = cth // cabecas
    return cil, cabecas, spt


def main():
    if len(sys.argv) != 3:
        raise SystemExit(__doc__)
    origem, destino = sys.argv[1:3]
    tamanho = os.path.getsize(origem)
    tamanho = (tamanho + 511) // 512 * 512
    cil, cabecas, spt = geometria(tamanho)
    rodape = bytearray(512)
    rodape[0:8] = b"conectix"
    struct.pack_into(">I", rodape, 8, 2)                    # features
    struct.pack_into(">I", rodape, 12, 0x00010000)          # versao formato
    struct.pack_into(">Q", rodape, 16, 0xFFFFFFFFFFFFFFFF)  # data offset
    epoch_2000 = 946684800
    struct.pack_into(">I", rodape, 24,
                     max(0, int(time.time()) - epoch_2000))
    rodape[28:32] = b"fyd_"                                 # criador
    struct.pack_into(">I", rodape, 32, 0x00010000)
    rodape[36:40] = b"Wi2k"
    struct.pack_into(">Q", rodape, 40, tamanho)              # tamanho orig.
    struct.pack_into(">Q", rodape, 48, tamanho)              # tamanho atual
    struct.pack_into(">H", rodape, 56, cil)
    rodape[58] = cabecas
    rodape[59] = spt
    struct.pack_into(">I", rodape, 60, 2)                   # tipo: fixo
    rodape[68:84] = uuid.uuid4().bytes
    soma = sum(rodape) & 0xFFFFFFFF
    struct.pack_into(">I", rodape, 64, (~soma) & 0xFFFFFFFF)
    with open(origem, "rb") as entrada, open(destino, "wb") as saida:
        restante = tamanho
        while restante > 0:
            bloco = entrada.read(min(1024 * 1024, restante))
            if not bloco:
                bloco = bytes(min(1024 * 1024, restante))
            saida.write(bloco)
            restante -= len(bloco)
        saida.write(rodape)
    print(f"VHD pronto: {destino} ({tamanho} bytes + rodape)")


if __name__ == "__main__":
    main()
