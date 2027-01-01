#!/usr/bin/env python3
"""Formata uma imagem de particao FAT32 vazia (sem mtools).

Uso: formatar_fat32.py <arquivo> <setores> [rotulo]
Autor: Adiel Santos Fontes — FydelisTechOS V5.3-teclado.

A particao de dados da imagem hibrida precisa nascer formatada:
sem FAT32 valido o kernel nao grava o banco de usuarios (fydb)
e o primeiro boot nunca cria o administrador.
"""
import struct
import sys

SETOR = 512


def formatar(caminho, setores, rotulo="FYDEL_DADOS"):
    if setores < 70000:
        raise SystemExit("particao pequena demais para FAT32")
    reservados = 32
    num_fats = 2
    setores_cluster = 1
    # setores por FAT ate convergir
    setores_fat = 1
    while True:
        dados = setores - reservados - num_fats * setores_fat
        clusters = dados // setores_cluster
        necessario = (clusters + 2) * 4
        novo = (necessario + SETOR - 1) // SETOR
        if novo == setores_fat:
            break
        setores_fat = novo

    img = bytearray(setores * SETOR)
    boot = bytearray(SETOR)
    boot[0:3] = b"\xeb\x58\x90"
    boot[3:11] = b"FYDELIS "
    struct.pack_into("<H", boot, 11, SETOR)          # bytes/setor
    boot[13] = setores_cluster
    struct.pack_into("<H", boot, 14, reservados)
    boot[16] = num_fats
    struct.pack_into("<H", boot, 17, 0)              # entradas raiz (FAT32=0)
    struct.pack_into("<H", boot, 19, 0)              # total16
    boot[21] = 0xF8                                  # midia
    struct.pack_into("<H", boot, 22, 0)              # setores/FAT16
    struct.pack_into("<H", boot, 24, 63)             # setores/trilha
    struct.pack_into("<H", boot, 26, 255)            # cabecas
    struct.pack_into("<I", boot, 28, 40960)          # setores ocultos
    struct.pack_into("<I", boot, 32, setores)        # total32
    struct.pack_into("<I", boot, 36, setores_fat)    # setores/FAT32
    struct.pack_into("<H", boot, 40, 0)              # flags
    struct.pack_into("<H", boot, 42, 0)              # versao
    struct.pack_into("<I", boot, 44, 2)              # cluster raiz
    struct.pack_into("<H", boot, 48, 1)              # setor FSInfo
    struct.pack_into("<H", boot, 50, 6)              # boot backup
    boot[64] = 0x80                                  # drive
    boot[66] = 0x29                                  # assinatura estendida
    struct.pack_into("<I", boot, 67, 0xF5D52026)     # serial
    boot[71:82] = rotulo.encode("ascii")[:11].ljust(11, b" ")
    boot[82:90] = b"FAT32   "
    boot[510:512] = b"\x55\xaa"
    img[0:SETOR] = boot
    img[6 * SETOR:7 * SETOR] = boot                  # backup

    fsinfo = bytearray(SETOR)
    struct.pack_into("<I", fsinfo, 0, 0x41615252)
    struct.pack_into("<I", fsinfo, 484, 0x61417272)
    struct.pack_into("<I", fsinfo, 488, clusters - 1)  # livres
    struct.pack_into("<I", fsinfo, 492, 3)             # proximo livre
    struct.pack_into("<I", fsinfo, 508, 0xAA550000)
    img[SETOR:2 * SETOR] = fsinfo
    img[7 * SETOR:8 * SETOR] = fsinfo

    for i in range(num_fats):
        base = (reservados + i * setores_fat) * SETOR
        struct.pack_into("<I", img, base + 0, 0x0FFFFFF8)  # cluster 0
        struct.pack_into("<I", img, base + 4, 0xFFFFFFFF)  # cluster 1
        struct.pack_into("<I", img, base + 8, 0x0FFFFFFF)  # raiz (2) = fim

    with open(caminho, "wb") as f:
        f.write(img)
    print(f"FAT32 formatado: {caminho} {setores} setores, "
          f"{clusters} clusters, {setores_fat} setores/FAT")


if __name__ == "__main__":
    if len(sys.argv) < 3:
        raise SystemExit(__doc__)
    formatar(sys.argv[1], int(sys.argv[2]),
             sys.argv[3] if len(sys.argv) > 3 else "FYDEL_DADOS")
