#!/usr/bin/env python3
"""
Monta build/fydelterm.img com layout hibrido v5.0:
- LBA 0 (bytes 0..511): setor MBR de 512 bytes (codigo + particao + 0x55AA)
- LBA 4096 (offset 4096 * 512): build/kernel.bin
- Wallpapers ficam em LBA 8192, 10752 e 13312 (gravados via gravar_wallpapers_disco.py)
"""

from pathlib import Path
import argparse

SECTOR_SIZE = 512
LBA_KERNEL = 4096
LBA_PART_START = 16384


def montar_imagem(
    out_img: Path,
    kernel_bin: Path,
    mbr_bin: Path | None = None,
    tamanho_mb: int = 32,
) -> None:
    if not kernel_bin.exists():
        raise FileNotFoundError(f"kernel.bin nao encontrado: {kernel_bin}")

    kernel_data = kernel_bin.read_bytes()
    total_bytes = tamanho_mb * 1024 * 1024
    out_img.parent.mkdir(parents=True, exist_ok=True)

    if out_img.exists() and out_img.stat().st_size >= total_bytes:
        img_data = bytearray(out_img.read_bytes()[:total_bytes])
    else:
        img_data = bytearray(total_bytes)

    if mbr_bin and mbr_bin.exists():
        mbr_data = mbr_bin.read_bytes()
        codigo_len = min(len(mbr_data), 446)
        img_data[0:codigo_len] = mbr_data[0:codigo_len]

    # Entrada de particao na tabela MBR (offset 446, 16 bytes)
    part_offset = 446
    num_sectors = max(2048, (total_bytes // SECTOR_SIZE) - LBA_PART_START - 64)
    entry = bytearray(16)
    entry[0] = 0x80
    entry[4] = 0x0C
    entry[8:12] = LBA_PART_START.to_bytes(4, "little")
    entry[12:16] = num_sectors.to_bytes(4, "little")
    img_data[part_offset : part_offset + 16] = entry

    img_data[510] = 0x55
    img_data[511] = 0xAA

    off_kernel = LBA_KERNEL * SECTOR_SIZE
    end_kernel = off_kernel + len(kernel_data)
    if end_kernel > len(img_data):
        raise ValueError("Imagem pequena demais para acomodar o kernel.bin no LBA 4096.")
    img_data[off_kernel:end_kernel] = kernel_data

    out_img.write_bytes(img_data)
    print(f"[OK] Imagem v5.0 gerada: {out_img} ({len(img_data)} bytes)")
    print(f"     LBA 0       : MBR signature 0x{img_data[510]:02X}{img_data[511]:02X}")
    print(f"     LBA {LBA_KERNEL}    : {kernel_bin.name} ({len(kernel_data)} bytes)")


def main() -> None:
    parser = argparse.ArgumentParser(description="Monta imagem hibrida FydelisTech OS v5.0.")
    parser.add_argument("--out", default="build/fydelterm.img", help="Caminho da imagem de saida")
    parser.add_argument("--kernel", default="build/kernel.bin", help="Caminho do kernel.bin")
    parser.add_argument("--mbr", default="build/boot.bin", help="Caminho opcional do MBR (512B)")
    parser.add_argument("--size-mb", type=int, default=32, help="Tamanho da imagem em MB")
    args = parser.parse_args()

    montar_imagem(
        out_img=Path(args.out),
        kernel_bin=Path(args.kernel),
        mbr_bin=Path(args.mbr),
        tamanho_mb=args.size_mb,
    )


if __name__ == "__main__":
    main()