#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Teste de integração do FYDB Workbench Fase 3 (protocolo + GUI importável).
Autor: Adiel Santos Fontes · Muse coautor.
Sobe o fydb_server num diretório temporário e exercita conexão, comandos
antigos da Fase 1, catálogo de bancos/tabelas/views, consulta simples,
auditoria e erros compreensíveis. Não usa rede externa: só 127.0.0.1.
"""
import os
import socket
import subprocess
import sys
import tempfile
import time

FYD_RAIZ = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FYD_PORTA = 48392
fyd_falhas = []


def fyd_checar(fyd_nome, fyd_condicao, fyd_detalhe=""):
    if fyd_condicao:
        print(f"  ok  {fyd_nome}")
    else:
        print(f"  FALHA  {fyd_nome} {fyd_detalhe}")
        fyd_falhas.append(fyd_nome)


class FydTesteCliente:
    def __init__(self, fyd_porta):
        self.fyd_sock = socket.create_connection(("127.0.0.1", fyd_porta), timeout=5)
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
            if fyd_l.startswith("OK") or fyd_l.startswith("ERRO"):
                return fyd_linhas

    def fechar(self):
        try:
            self.fyd_sock.close()
        except OSError:
            pass


def fyd_esperar_server(fyd_porta):
    for _ in range(50):
        try:
            fyd_c = FydTesteCliente(fyd_porta)
            fyd_r = fyd_c.comando("PING")
            fyd_c.fechar()
            return fyd_r
        except OSError:
            time.sleep(0.1)
    raise RuntimeError("servidor não subiu")


def main():
    print("== FYDB Workbench Fase 3: integração ==")
    # GUI ao menos importável/compilável sem abrir janela
    fyd_gui = os.path.join(FYD_RAIZ, "gui", "fydb_workbench.py")
    fyd_comp = subprocess.run([sys.executable, "-m", "py_compile", fyd_gui],
                              capture_output=True, text=True)
    fyd_checar("GUI compila/importável", fyd_comp.returncode == 0, fyd_comp.stderr)

    # conexão em porta errada deve falhar de forma clara (sem travar)
    try:
        socket.create_connection(("127.0.0.1", 48999), timeout=1)
        fyd_checar("porta errada recusada", False)
    except OSError:
        fyd_checar("porta errada recusada", True)

    with tempfile.TemporaryDirectory() as fyd_tmp:
        fyd_banco = os.path.join(fyd_tmp, "banco.fydb")
        fyd_proc = subprocess.Popen(
            [os.path.join(FYD_RAIZ, "fydb_server"), fyd_banco, str(FYD_PORTA)],
            stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        try:
            fyd_ping = fyd_esperar_server(FYD_PORTA)
            fyd_checar("PING Fase 3", "fase=3" in fyd_ping[-1], str(fyd_ping))
            fyd_c = FydTesteCliente(FYD_PORTA)
            fyd_checar("CONECTAR", fyd_c.comando("CONECTAR teste")[0].startswith("OK"))
            fyd_checar("INFO fase 3", "workbench=3.0" in fyd_c.comando("INFO")[-1])
            # compatibilidade Fase 1
            fyd_checar("INSERIR legado", fyd_c.comando("INSERIR legado")[0] == "OK 0")
            fyd_lista = fyd_c.comando("LISTAR")
            fyd_checar("LISTAR legado", any("legado" in fyd_l for fyd_l in fyd_lista))
            fyd_checar("CONTAR legado", fyd_c.comando("CONTAR")[0] == "OK 1")
            # catálogo
            fyd_bancos = fyd_c.comando("BANCOS_LISTAR")
            fyd_checar("banco padrão fydelistech", any("fydelistech" in fyd_l for fyd_l in fyd_bancos))
            fyd_checar("criar banco", fyd_c.comando("BANCO_CRIAR loja")[0].startswith("OK"))
            fyd_checar("banco duplicado recusado",
                       fyd_c.comando("BANCO_CRIAR loja")[0].startswith("ERRO"))
            fyd_checar("nome inválido recusado",
                       fyd_c.comando("BANCO_CRIAR Loja!")[0].startswith("ERRO"))
            fyd_checar("criar tabela", fyd_c.comando(
                "TABELA_CRIAR loja clientes id:inteiro:pk,nome:texto,cidade:texto")[0].startswith("OK"))
            fyd_checar("descrever tabela", "id:inteiro:pk" in
                       fyd_c.comando("TABELA_DESCREVER loja clientes")[-1])
            fyd_checar("inserir registro", fyd_c.comando(
                "REGISTRO_INSERIR loja clientes 1|Adiel%20Santos|Salvador")[0].startswith("OK"))
            fyd_checar("PK duplicada recusada", fyd_c.comando(
                "REGISTRO_INSERIR loja clientes 1|Outro|Salvador")[0].startswith("ERRO"))
            fyd_checar("tipo inválido recusado", fyd_c.comando(
                "REGISTRO_INSERIR loja clientes abc|Outro|Salvador")[0].startswith("ERRO"))
            fyd_c.comando("REGISTRO_INSERIR loja clientes 2|Maria|Feira%20de%20Santana")
            fyd_regs = fyd_c.comando("REGISTRO_LISTAR loja clientes")
            fyd_checar("listar registros com colunas",
                       fyd_regs[0].startswith("COLUNAS") and fyd_regs[-1] == "OK 2", str(fyd_regs))
            fyd_busca = fyd_c.comando("REGISTRO_BUSCAR loja clientes Maria")
            fyd_checar("buscar registro", fyd_busca[-1] == "OK 1", str(fyd_busca))
            fyd_checar("criar view", fyd_c.comando(
                "VIEW_CRIAR loja clientes_salvador clientes cidade=Salvador")[0].startswith("OK"))
            fyd_view = fyd_c.comando("VIEW_ABRIR loja clientes_salvador")
            fyd_checar("abrir view filtrada", fyd_view[-1] == "OK 1", str(fyd_view))
            # consulta simples estilo Workbench
            fyd_checar("consulta USE", fyd_c.comando("CONSULTA USE loja")[0].startswith("OK"))
            fyd_sel = fyd_c.comando("CONSULTA SELECT * FROM clientes WHERE cidade = 'Salvador'")
            fyd_checar("consulta SELECT", fyd_sel[-1] == "OK 1", str(fyd_sel))
            fyd_checar("consulta CREATE TABLE", fyd_c.comando(
                "CONSULTA CREATE TABLE produtos (id inteiro pk, nome texto, preco decimal)")[0].startswith("OK"))
            fyd_checar("consulta inválida explica",
                       fyd_c.comando("CONSULTA APAGAR TUDO")[0].startswith("ERRO"))
            fyd_checar("remover registro", fyd_c.comando(
                "REGISTRO_REMOVER loja clientes 1")[0].startswith("OK"))
            fyd_regs2 = fyd_c.comando("REGISTRO_LISTAR loja clientes")
            fyd_checar("lista após remover", fyd_regs2[-1] == "OK 1", str(fyd_regs2))
            fyd_aud = fyd_c.comando("AUDITORIA 50")
            fyd_texto_aud = "\n".join(fyd_aud)
            for fyd_op in ("CONEXAO", "BANCO_CRIAR:loja", "TABELA_CRIAR:loja.clientes",
                           "VIEW_CRIAR:loja.clientes_salvador", "REGISTRO_REMOVER:loja.clientes"):
                fyd_checar(f"auditoria {fyd_op}", fyd_op in fyd_texto_aud)
            fyd_checar("arquivo da tabela existe", os.path.exists(
                os.path.join(fyd_tmp, "fydb_dados", "loja__clientes.fydb")))
            fyd_checar("catálogo existe", os.path.exists(fyd_banco + ".catalogo.fydb"))
            fyd_c.comando("DESCONECTAR")
            fyd_c.fechar()
        finally:
            fyd_proc.terminate()
            try:
                fyd_proc.wait(timeout=5)
            except subprocess.TimeoutExpired:
                fyd_proc.kill()
    print(f"\n{len(fyd_falhas)} falhas" if fyd_falhas else "\nintegração Workbench: tudo ok")
    return 1 if fyd_falhas else 0


if __name__ == "__main__":
    sys.exit(main())
