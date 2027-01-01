#!/usr/bin/env python3
import os
import sys
import struct
from PIL import Image, ImageDraw

BG_W, BG_H = 640, 512
SETOR_TAM = 512
SETORES_POR_IMG = (BG_W * BG_H * 4) // SETOR_TAM  # 2560 setores

RAIZ_PROJETO = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
PASTA_PADRAO = os.path.join(RAIZ_PROJETO, "assets", "images")

WALLPAPERS = [
    ("splash",  8192),
    ("login",   10752),
    ("desktop", 13312),
]


def gerar_fallback():
    img = Image.new("RGBA", (BG_W, BG_H), (18, 8, 38, 255))
    draw = ImageDraw.Draw(img)
    for y in range(0, BG_H, 32):
        draw.line([(0, y), (BG_W, y)], fill=(50, 22, 95, 255), width=1)
    for x in range(0, BG_W, 32):
        draw.line([(x, 0), (x, BG_H)], fill=(50, 22, 95, 255), width=1)
    return img


def converter_imagem(caminho):
    if os.path.exists(caminho):
        img = Image.open(caminho).convert("RGBA").resize((BG_W, BG_H), Image.Resampling.LANCZOS)
    else:
        img = gerar_fallback()
        print(f"[AVISO] {caminho} nao encontrado -> usando fallback visual")

    dados = bytearray(BG_W * BG_H * 4)
    pixels = img.load()
    idx = 0
    for y in range(BG_H):
        for x in range(BG_W):
            r, g, b, a = pixels[x, y]
            dados[idx:idx + 4] = struct.pack("<I", (a << 24) | (r << 16) | (g << 8) | b)
            idx += 4
    return dados


def main():
    if len(sys.argv) < 2:
        print("Uso: python3 gravar_wallpapers_disco.py <imagem.img> [pasta_imagens]")
        sys.exit(1)

    disco = sys.argv[1]
    pasta_imgs = sys.argv[2] if len(sys.argv) > 2 else PASTA_PADRAO

    if not os.path.exists(disco):
        print(f"[ERRO] Disco nao encontrado: {disco}")
        sys.exit(1)

    tam_minimo = (13312 + SETORES_POR_IMG) * SETOR_TAM
    if os.path.getsize(disco) < tam_minimo:
        with open(disco, "r+b") as f:
            f.truncate(tam_minimo)

    with open(disco, "r+b") as f:
        for nome, lba in WALLPAPERS:
            arq = os.path.join(pasta_imgs, nome + ".png")
            raw = converter_imagem(arq)
            f.seek(lba * SETOR_TAM)
            f.write(raw)
            print(f"[OK] {nome}.png -> LBA {lba}")


if __name__ == "__main__":
    main()