#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Integração da Fase 3: capacidade, migração, usuários e blob.
Autor: Adiel Santos Fontes · Muse coautor.
Sobe o servidor real em pasta temporária, migra tabela Fase 2 com senha
antiga em texto puro (valor só deste teste), confere login/bloqueio/troca
e garante que senha e hash não aparecem em listagem nem auditoria."""
import base64
import os
import socket
import struct
import subprocess
import sys
import tempfile
import time
from urllib.parse import quote

FYD_RAIZ = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FYD_PORTA = 48493
fyd_falhas = []


def fyd_checar(fyd_nome, fyd_condicao, fyd_detalhe=""):
    print(("  ok  " if fyd_condicao else "  FALHA  ") + fyd_nome +
          ("" if fyd_condicao else f" {fyd_detalhe}"))
    if not fyd_condicao:
        fyd_falhas.append(fyd_nome)


class FydCliente:
    def __init__(self, fyd_porta):
        self.fyd_sock = socket.create_connection(("127.0.0.1", fyd_porta), timeout=30)
        self.fyd_arq = self.fyd_sock.makefile("rw", encoding="utf-8", newline="\n")

    def comando(self, fyd_linha):
        self.fyd_arq.write(fyd_linha + "\n")
        self.fyd_arq.flush()
        fyd_linhas = []
        while True:
            fyd_l = self.fyd_arq.readline().rstrip("\n")
            if not fyd_l:
                raise ConnectionError("servidor fechou")
            fyd_linhas.append(fyd_l)
            if fyd_l.startswith(("OK", "ERRO")):
                return fyd_linhas

    def fechar(self):
        try:
            self.fyd_sock.close()
        except OSError:
            pass


def fyd_esperar(fyd_porta):
    for _ in range(100):
        try:
            fyd_c = FydCliente(fyd_porta)
            fyd_r = fyd_c.comando("PING")
            fyd_c.fechar()
            return fyd_r
        except OSError:
            time.sleep(0.1)
    raise RuntimeError("servidor não subiu")


def fyd_crc32(fyd_dados):
    fyd_crc = 0xFFFFFFFF
    for fyd_b in fyd_dados:
        fyd_crc ^= fyd_b
        for _ in range(8):
            fyd_crc = (fyd_crc >> 1) ^ (0xEDB88320 if fyd_crc & 1 else 0)
    return fyd_crc ^ 0xFFFFFFFF


def fyd_arquivo_legado(fyd_caminho, fyd_registros):
    """Monta arquivo Fase 2: cabeçalho 64B + slots de 1+512 bytes."""
    fyd_cab = bytearray(64)
    fyd_cab[0:4] = b"FYDB"
    fyd_cab[4] = 3
    struct.pack_into("<H", fyd_cab, 5, 512)
    struct.pack_into("<I", fyd_cab, 8, 4096)
    struct.pack_into("<I", fyd_cab, 12, len(fyd_registros))
    struct.pack_into("<I", fyd_cab, 37, 0o600)
    struct.pack_into("<I", fyd_cab, 53, fyd_crc32(bytes(fyd_cab)))
    with open(fyd_caminho, "wb") as fyd_f:
        fyd_f.write(fyd_cab)
        for fyd_i in range(4096):
            if fyd_i in fyd_registros:
                fyd_dados = fyd_registros[fyd_i].encode()
                fyd_f.write(b"\x01" + fyd_dados + b"\x00" * (512 - len(fyd_dados)))
            else:
                fyd_f.write(b"\x00" * 513)


def fyd_subir(fyd_tmp, fyd_porta):
    fyd_proc = subprocess.Popen(
        [os.path.join(FYD_RAIZ, "fydb_server"), os.path.join(fyd_tmp, "banco.fydb"),
         str(fyd_porta)], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    fyd_esperar(fyd_porta)
    return fyd_proc


def fyd_parar(fyd_proc):
    fyd_proc.terminate()
    try:
        fyd_proc.wait(timeout=5)
    except subprocess.TimeoutExpired:
        fyd_proc.kill()


def main():
    print("== FYDB Fase 3: integração capacidade + usuários ==")
    with tempfile.TemporaryDirectory() as fyd_tmp:
        fyd_proc = fyd_subir(fyd_tmp, FYD_PORTA)
        try:
            fyd_c = FydCliente(FYD_PORTA)
            fyd_checar("PING fase 3", "fase=3" in fyd_c.comando("PING")[-1])
            fyd_c.comando("CONECTAR teste")
            fyd_c.comando("BANCO_CRIAR fydelistech")
            # tabela de usuários antiga será migrada depois; cria estrutura
            fyd_c.comando("TABELA_CRIAR fydelistech usuarios login:texto:pk,senha:texto,uid:inteiro 100000")
            fyd_c.comando("TABELA_CRIAR fydelistech clientes id:inteiro:pk,nome:texto,cidade:texto 1000000")
            fyd_c.fechar()
        finally:
            fyd_parar(fyd_proc)

        # volta a tabela usuarios para o formato Fase 2 com senha antiga
        fyd_tabela_usuarios = os.path.join(fyd_tmp, "fydb_dados", "fydelistech__usuarios.fydb")
        fyd_arquivo_legado(fyd_tabela_usuarios,
                           {0: "adiel|senha-antiga-teste|1000",
                            2: "maria|outra-senha-teste|1001"})
        fyd_tabela_clientes = os.path.join(fyd_tmp, "fydb_dados", "fydelistech__clientes.fydb")
        fyd_arquivo_legado(fyd_tabela_clientes,
                           {0: "1|Adiel%20Santos|Salvador", 5: "2|Maria|Feira"})

        fyd_proc = fyd_subir(fyd_tmp, FYD_PORTA)
        try:
            fyd_c = FydCliente(FYD_PORTA)
            fyd_c.comando("CONECTAR teste")
            fyd_regs = fyd_c.comando("REGISTRO_LISTAR fydelistech clientes")
            fyd_checar("migracao preserva clientes",
                       fyd_regs[-1] == "OK 2" and any("Adiel" in fyd_l for fyd_l in fyd_regs),
                       str(fyd_regs))
            fyd_checar("backup da migracao existe",
                       os.path.exists(fyd_tabela_clientes + ".fase2.bak"))
            fyd_checar("manifesto da migracao existe",
                       os.path.exists(fyd_tabela_clientes + ".migracao.txt"))
            fyd_usuarios = fyd_c.comando("REGISTRO_LISTAR fydelistech usuarios")
            fyd_texto = "\n".join(fyd_usuarios)
            fyd_checar("senha antiga nao aparece apos migracao",
                       "senha-antiga-teste" not in fyd_texto and "outra-senha-teste" not in fyd_texto)
            fyd_checar("senha antiga virou hash", "pbkdf2-sha256" in fyd_texto.replace("%24", "$"))

            # login migrado funciona e pede troca
            fyd_login = fyd_c.comando("USUARIO_LOGIN adiel " + quote("senha-antiga-teste", safe=""))
            fyd_checar("login migrado funciona", fyd_login[-1].startswith("OK"), str(fyd_login))
            fyd_checar("login migrado pede troca de senha", "trocar_senha=1" in fyd_login[-1])
            fyd_checar("uid migrado preservado", "uid=1000" in fyd_login[-1])

            # criar usuário novo exige admin logado; adiel é usuario comum
            fyd_checar("usuario comum nao cria usuario",
                       fyd_c.comando("USUARIO_CRIAR joao senha-joao-1 usuario")[-1].startswith("ERRO"))
            # troca de senha do migrado
            fyd_troca = fyd_c.comando(
                "USUARIO_SENHA_TROCAR adiel " + quote("senha-antiga-teste", safe="") +
                " " + quote("nova-senha-forte", safe=""))
            fyd_checar("troca de senha funciona", fyd_troca[-1].startswith("OK"), str(fyd_troca))
            fyd_checar("senha antiga nao entra mais",
                       fyd_c.comando("USUARIO_LOGIN adiel " + quote("senha-antiga-teste", safe=""))[-1].startswith("ERRO"))
            fyd_checar("senha nova entra",
                       fyd_c.comando("USUARIO_LOGIN adiel " + quote("nova-senha-forte", safe=""))[-1].startswith("OK"))

            # bloqueio por tentativas repetidas
            for _ in range(5):
                fyd_ultimo = fyd_c.comando("USUARIO_LOGIN maria senha-errada")
            fyd_checar("bloqueio apos 5 tentativas", "bloqueado" in fyd_ultimo[-1], str(fyd_ultimo))
            fyd_checar("bloqueado nao entra nem com senha certa",
                       "bloqueado" in fyd_c.comando(
                           "USUARIO_LOGIN maria " + quote("outra-senha-teste", safe=""))[-1])

            # registro longo, capacidade, índice, blob, backup
            fyd_longo = "json-" + ("x" * 5000)
            fyd_ins = fyd_c.comando(
                "REGISTRO_INSERIR fydelistech clientes 3|" + quote(fyd_longo, safe="") + "|Salvador")
            fyd_checar("registro maior que 512 entra", fyd_ins[-1].startswith("OK"), str(fyd_ins))
            fyd_cap = fyd_c.comando("CAPACIDADE fydelistech clientes")[-1]
            fyd_checar("capacidade mostra 1 milhao", "capacidade=1000000" in fyd_cap, fyd_cap)
            fyd_busca = fyd_c.comando("REGISTRO_BUSCAR_CAMPO fydelistech clientes cidade Salvador")
            fyd_checar("busca por campo indexada", fyd_busca[-1] == "OK 2", str(fyd_busca[-2:]))
            fyd_blob = bytes(range(256)) * 20
            fyd_b64 = base64.b64encode(fyd_blob).decode()
            fyd_gravar = fyd_c.comando(f"BLOB_GRAVAR fydelistech clientes 0 nome {fyd_b64}")
            fyd_checar("blob grava", fyd_gravar[-1].startswith("OK"), str(fyd_gravar))
            fyd_ler = fyd_c.comando("BLOB_LER fydelistech clientes 0 nome")
            fyd_b64_volta = [fyd_l.split(" ", 2)[2] for fyd_l in fyd_ler if fyd_l.startswith("BLOB ")]
            fyd_checar("blob volta igual",
                       bool(fyd_b64_volta) and base64.b64decode(fyd_b64_volta[0]) == fyd_blob)
            fyd_checar("backup da tabela",
                       fyd_c.comando("TABELA_BACKUP fydelistech clientes antes")[-1].startswith("OK"))
            fyd_c.comando("REGISTRO_INSERIR fydelistech clientes 4|Temporario|Salvador")
            fyd_checar("restaurar backup",
                       fyd_c.comando("TABELA_RESTAURAR fydelistech clientes antes")[-1].startswith("OK"))
            fyd_depois = fyd_c.comando("REGISTRO_BUSCAR_CAMPO fydelistech clientes nome Temporario")
            fyd_checar("restauracao removeu o temporario", fyd_depois[-1] == "OK 0")

            # auditoria sem senha nem hash
            fyd_aud = "\n".join(fyd_c.comando("AUDITORIA 200"))
            fyd_checar("auditoria sem senha", "senha-antiga-teste" not in fyd_aud and
                       "nova-senha-forte" not in fyd_aud)
            fyd_checar("auditoria sem hash", "pbkdf2" not in fyd_aud)
            fyd_checar("auditoria registra bloqueio", "USUARIO_BLOQUEADO:maria" in fyd_aud)
            fyd_c.fechar()
        finally:
            fyd_parar(fyd_proc)

        # recuperação local do administrador sem apagar banco
        fyd_rec = subprocess.run(
            [os.path.join(FYD_RAIZ, "fydb_server"), os.path.join(fyd_tmp, "banco.fydb"),
             str(FYD_PORTA), "--recuperar-admin", "adiel"],
            input="senha-recuperada-1\n", capture_output=True, text=True, timeout=30)
        fyd_checar("recuperar admin local", fyd_rec.returncode == 0, fyd_rec.stderr)
        fyd_proc = fyd_subir(fyd_tmp, FYD_PORTA)
        try:
            fyd_c = FydCliente(FYD_PORTA)
            fyd_login = fyd_c.comando("USUARIO_LOGIN adiel " + quote("senha-recuperada-1", safe=""))
            fyd_checar("admin recuperado entra como admin",
                       "papel=admin" in fyd_login[-1] and "uid=0" in fyd_login[-1], str(fyd_login))
            fyd_lista = fyd_c.comando("USUARIO_LISTAR")
            fyd_texto_lista = "\n".join(fyd_lista)
            fyd_checar("lista de usuarios sem hash", "pbkdf2" not in fyd_texto_lista and
                       "********" in fyd_texto_lista)
            fyd_checar("admin cria usuario",
                       fyd_c.comando("USUARIO_CRIAR joao senha-joao-1 usuario")[-1].startswith("OK"))
            fyd_checar("admin desbloqueia maria",
                       fyd_c.comando("USUARIO_DESBLOQUEAR maria")[-1].startswith("OK"))
            fyd_checar("maria entra apos desbloqueio",
                       fyd_c.comando("USUARIO_LOGIN maria " + quote("outra-senha-teste", safe=""))[-1].startswith("OK"))
            fyd_regs = fyd_c.comando("REGISTRO_LISTAR fydelistech clientes")
            fyd_checar("banco preservado apos recuperacao", fyd_regs[-1] == "OK 3", str(fyd_regs[-1]))
            fyd_c.fechar()
        finally:
            fyd_parar(fyd_proc)

    print(f"\n{len(fyd_falhas)} falhas" if fyd_falhas else "\nintegração Fase 3: tudo ok")
    return 1 if fyd_falhas else 0


if __name__ == "__main__":
    sys.exit(main())
