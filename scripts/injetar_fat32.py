#!/usr/bin/env python3
"""Injeta arquivo na particao FAT32 da imagem (sem mtools).
Autor: Adiel Santos Fontes (fyd_).
Uso: injetar_fat32.py <imagem> <offset_particao> <arquivo> </FYD/SEGURANC/RAIZ.DER>
Nomes 8.3 maiusculos (truncados como o FAT do kernel grava).
"""
import struct
import sys


def nome83(nome):
    base, _, ext = nome.upper().partition(".")
    return base[:8].ljust(8).encode() + ext[:3].ljust(3).encode()


class Fat32:
    def __init__(self, fh, offset):
        self.fh = fh
        self.off = offset
        fh.seek(offset)
        bpb = fh.read(512)
        self.bps = struct.unpack_from("<H", bpb, 11)[0]
        self.spc = bpb[13]
        self.reservados = struct.unpack_from("<H", bpb, 14)[0]
        self.fats = bpb[16]
        self.spf = struct.unpack_from("<I", bpb, 36)[0]
        self.raiz = struct.unpack_from("<I", bpb, 44)[0]
        self.fat_off = offset + self.reservados * self.bps
        self.dados_off = offset + (self.reservados +
                                   self.fats * self.spf) * self.bps
        self.cluster_bytes = self.spc * self.bps

    def cluster_off(self, cluster):
        return self.dados_off + (cluster - 2) * self.cluster_bytes

    def fat_ler(self, cluster):
        self.fh.seek(self.fat_off + cluster * 4)
        return struct.unpack("<I", self.fh.read(4))[0] & 0x0FFFFFFF

    def fat_gravar(self, cluster, valor):
        for i in range(self.fats):
            self.fh.seek(self.fat_off + i * self.spf * self.bps +
                         cluster * 4)
            self.fh.write(struct.pack("<I", valor))

    def alocar(self, quantidade):
        livres = []
        cluster = 2
        while len(livres) < quantidade:
            if self.fat_ler(cluster) == 0:
                livres.append(cluster)
            cluster += 1
        for i, c in enumerate(livres):
            prox = livres[i + 1] if i + 1 < len(livres) else 0x0FFFFFFF
            self.fat_gravar(c, prox)
            self.fh.seek(self.cluster_off(c))
            self.fh.write(bytes(self.cluster_bytes))
        return livres

    def achar_entrada(self, dir_cluster, nome):
        alvo = nome83(nome)
        cluster = dir_cluster
        while 2 <= cluster < 0x0FFFFFF8:
            self.fh.seek(self.cluster_off(cluster))
            dados = self.fh.read(self.cluster_bytes)
            for i in range(0, len(dados), 32):
                ent = dados[i:i + 32]
                if ent[0] == 0x00:
                    return None
                if ent[0] != 0xE5 and ent[:11] == alvo:
                    filho = (struct.unpack_from("<H", ent, 20)[0] << 16 |
                             struct.unpack_from("<H", ent, 26)[0])
                    return filho
            cluster = self.fat_ler(cluster)
        return None

    def criar_entrada(self, dir_cluster, nome, atributo, filho, tamanho):
        cluster = dir_cluster
        while 2 <= cluster < 0x0FFFFFF8:
            self.fh.seek(self.cluster_off(cluster))
            dados = bytearray(self.fh.read(self.cluster_bytes))
            for i in range(0, len(dados), 32):
                if dados[i] in (0x00, 0xE5):
                    ent = bytearray(32)
                    ent[:11] = nome83(nome)
                    ent[11] = atributo
                    struct.pack_into("<H", ent, 20, filho >> 16)
                    struct.pack_into("<H", ent, 26, filho & 0xFFFF)
                    struct.pack_into("<I", ent, 28, tamanho)
                    dados[i:i + 32] = ent
                    self.fh.seek(self.cluster_off(cluster))
                    self.fh.write(dados)
                    return
            cluster = self.fat_ler(cluster)
        raise SystemExit("diretorio cheio")

    def garantir_dir(self, pai, nome):
        existente = self.achar_entrada(pai, nome)
        if existente:
            return existente
        filho = self.alocar(1)[0]
        self.criar_entrada(pai, nome, 0x10, filho, 0)
        # entradas . e ..
        dados = bytearray(self.cluster_bytes)
        for i, (nome_e, alvo) in enumerate(
                [(b".          ", filho), (b"..         ", pai)]):
            ent = bytearray(32)
            ent[:11] = nome_e
            ent[11] = 0x10
            struct.pack_into("<H", ent, 20, alvo >> 16)
            struct.pack_into("<H", ent, 26, alvo & 0xFFFF)
            dados[i * 32:(i + 1) * 32] = ent
        self.fh.seek(self.cluster_off(filho))
        self.fh.write(dados)
        return filho

    def gravar_arquivo(self, caminho, dados):
        partes = [p for p in caminho.split("/") if p]
        cluster = self.raiz
        for parte in partes[:-1]:
            cluster = self.garantir_dir(cluster, parte)
        if self.achar_entrada(cluster, partes[-1]):
            raise SystemExit("arquivo ja existe: " + caminho)
        qtd = max(1, (len(dados) + self.cluster_bytes - 1) //
                  self.cluster_bytes)
        clusters = self.alocar(qtd)
        for i, c in enumerate(clusters):
            bloco = dados[i * self.cluster_bytes:
                          (i + 1) * self.cluster_bytes]
            self.fh.seek(self.cluster_off(c))
            self.fh.write(bloco.ljust(self.cluster_bytes, b"\x00"))
        self.criar_entrada(cluster, partes[-1], 0x20, clusters[0],
                           len(dados))


def main():
    if len(sys.argv) != 5:
        raise SystemExit(__doc__)
    imagem, offset, arquivo, destino = sys.argv[1:5]
    with open(arquivo, "rb") as fh:
        dados = fh.read()
    with open(imagem, "r+b") as fh:
        Fat32(fh, int(offset)).gravar_arquivo(destino, dados)
    print(f"injetado {destino} ({len(dados)} bytes) em {imagem}")


if __name__ == "__main__":
    main()
