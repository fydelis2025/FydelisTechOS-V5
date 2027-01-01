#!/usr/bin/env python3
"""Instalador guiado FydelisTechOS V5.1 — simulação segura por padrão.
Autor: Adiel Santos Fontes. Disco real só com --disco e digitar APAGAR."""
import argparse, os, subprocess, sys
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
def plano(setores):
    if setores < 131072: raise SystemExit("Disco pequeno demais: mínimo 64 MiB.")
    return f"ESP 4 MiB (setor 2048) + dados FAT32 {(setores-16384)//2048} MiB (setor 16384); kernel no setor 4096; admin criado no primeiro boot (sem senha padrão); fydb+Neuralese+fydai+auditoria incluídos."
def main():
    ap=argparse.ArgumentParser(description="Instalador FydelisTechOS V5.1")
    ap.add_argument("--simular",action="store_true");ap.add_argument("--imagem")
    ap.add_argument("--tamanho-mib",type=int,default=256);ap.add_argument("--disco")
    a=ap.parse_args()
    print("FydelisTechOS V5.4-modulos — instalador em português")
    if a.disco:
        if not a.disco.startswith("/dev/"): raise SystemExit("Disco real precisa ser /dev/...")
        size=os.path.getsize(a.disco) if os.path.exists(a.disco) else 0
        print("ATENÇÃO: isto apaga",a.disco);print(plano(size//512 if size else 0))
        if input("Digite APAGAR para continuar: ")!="APAGAR": raise SystemExit("Cancelado. Nada foi apagado.")
        raise SystemExit("Por segurança, grave primeiro a imagem e teste em VM; instalação direta exige revisão do disco com Adiel.")
    img=Path(a.imagem or "build/disco-teste.img");img.parent.mkdir(parents=True,exist_ok=True)
    setores=a.tamanho_mib*2048;print("SIMULAÇÃO SEGURA: nenhum disco real será tocado.");print(plano(setores))
    with open(img,"wb") as f:f.truncate(a.tamanho_mib*1024*1024)
    # MBR simples: ESP tipo EF e dados FAT32 tipo 0C
    mbr=bytearray(512)
    for i,(start,size,typ) in enumerate([(2048,8192,0xEF),(16384,setores-16384,0x0C)]):
        o=446+i*16;mbr[o+4]=typ;mbr[o+8:o+12]=start.to_bytes(4,"little");mbr[o+12:o+16]=size.to_bytes(4,"little")
    mbr[510:512]=b"\x55\xaa"
    kernel=ROOT/"build/kernel.bin";boot=ROOT/"build/boot.bin"
    with open(img,"r+b") as f:
        f.write(mbr)
        if boot.exists():f.seek(0);f.write(boot.read_bytes()[:446])
        if kernel.exists():f.seek(4096*512);f.write(kernel.read_bytes())
    print(f"Imagem criada: {img} ({a.tamanho_mib} MiB). Primeiro boot pede criação do admin.")
if __name__=="__main__":main()
