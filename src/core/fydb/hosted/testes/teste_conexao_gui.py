#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Teste do fluxo Conectar -> área de trabalho (rodar sob Xvfb).
Autor: Adiel Santos Fontes · Muse coautor.
Reproduz o caso real: servidor antigo responde PING sem fase=3 e o
Workbench precisa explicar, sem ficar preso. Servidor Fase 3 entra direto.
"""
import os
import socket
import sys
import threading

FYD_RAIZ = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(FYD_RAIZ, "gui"))
import fydb_workbench as fyd_wb  # noqa: E402

fyd_falhas = []


def fyd_checar(fyd_nome, fyd_condicao, fyd_detalhe=""):
    print(("  ok  " if fyd_condicao else "  FALHA  ") + fyd_nome +
          ("" if fyd_condicao else f" {fyd_detalhe}"))
    if not fyd_condicao:
        fyd_falhas.append(fyd_nome)


class FydServidorFalso(threading.Thread):
    def __init__(self, fyd_fase2):
        super().__init__(daemon=True)
        self.fyd_fase2 = fyd_fase2
        self.fyd_sock = socket.socket()
        self.fyd_sock.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        self.fyd_sock.bind(("127.0.0.1", 0))
        self.fyd_sock.listen(5)
        self.fyd_porta = self.fyd_sock.getsockname()[1]

    def run(self):
        while True:
            try:
                fyd_conn, _ = self.fyd_sock.accept()
            except OSError:
                return
            threading.Thread(target=self._fyd_atender, args=(fyd_conn,),
                             daemon=True).start()

    def _fyd_atender(self, fyd_conn):
        fyd_arq = fyd_conn.makefile("rw", encoding="utf-8", newline="\n")
        for fyd_linha in fyd_arq:
            fyd_cmd = fyd_linha.strip()
            if fyd_cmd == "PING":
                fyd_r = ("OK PONG FYDB 4 fase=3 workbench=3.0\n" if self.fyd_fase2
                         else "OK PONG FYDB 3\n")
            elif not self.fyd_fase2:
                fyd_r = ("ERRO comando desconhecido (PING INFO CONTAR LISTAR "
                         "INSERIR LER BUSCAR REMOVER AUDITORIA CVE_INSERIR "
                         "CVE_BUSCAR CVE_LISTAR SAIR)\n")
            elif fyd_cmd.startswith("CONECTAR"):
                fyd_r = "OK conectado FYDB 4 fase=3 workbench=3.0\n"
            elif fyd_cmd == "BANCOS_LISTAR":
                fyd_r = "BANCO fydelistech\nOK 1\n"
            elif fyd_cmd.startswith(("TABELAS_LISTAR", "VIEWS_LISTAR")):
                fyd_r = "OK 0\n"
            elif fyd_cmd.startswith("BANCO_ABRIR"):
                fyd_r = "OK banco atual fydelistech\n"
            elif fyd_cmd.startswith("CAPACIDADE"):
                fyd_r = "OK registros=0 capacidade=1000000 arquivo_bytes=128 blob_bytes=0\n"
            elif fyd_cmd.startswith(("AUDITORIA", "CVE_LISTAR", "USUARIO_LISTAR")):
                fyd_r = "OK 0\n"
            elif fyd_cmd == "DESCONECTAR":
                fyd_r = "OK desconectado\n"
            else:
                fyd_r = "OK\n"
            fyd_arq.write(fyd_r)
            fyd_arq.flush()


def fyd_novo_app(fyd_porta):
    fyd_app = fyd_wb.FydWorkbench("127.0.0.1", fyd_porta)
    fyd_app.update_idletasks()
    return fyd_app


def main():
    print("== FYDB Workbench: fluxo de conexão ==")
    fyd_checar("versão 3.0", fyd_wb.FYD_VERSAO == "3.0")

    # servidor antigo da Fase 1: testar e conectar explicam, sem travar
    fyd_antigo = FydServidorFalso(False)
    fyd_antigo.start()
    fyd_app = fyd_novo_app(fyd_antigo.fyd_porta)
    fyd_checar("status com quebra de linha",
               int(fyd_app.fyd_conn_status.cget("wraplength")) >= 600)
    fyd_checar("testar antigo não aprova", fyd_app.fyd_testar_conexao() is False)
    fyd_texto = fyd_app.fyd_conn_status.cget("text")
    fyd_checar("mensagem explica servidor antigo", "antigo" in fyd_texto, fyd_texto)
    fyd_checar("sem lista técnica de comandos", "CVE_INSERIR" not in fyd_texto)
    fyd_checar("conectar antigo não entra", fyd_app.fyd_conectar() is False)
    fyd_checar("continua na tela de conexão",
               bool(fyd_app.fyd_frame_conexao.winfo_ismapped()) or
               not fyd_app.fyd_conectado)
    fyd_app.destroy()

    # porta errada: erro curto
    fyd_app = fyd_novo_app(48998)
    fyd_checar("porta errada não entra", fyd_app.fyd_conectar() is False)
    fyd_checar("porta errada explica",
               "porta" in fyd_app.fyd_conn_status.cget("text"))
    fyd_app.destroy()

    # servidor Fase 2: conectar abre a área de trabalho
    fyd_novo = FydServidorFalso(True)
    fyd_novo.start()
    fyd_app = fyd_novo_app(fyd_novo.fyd_porta)
    fyd_checar("testar Fase 3 aprova", fyd_app.fyd_testar_conexao() is True)
    fyd_checar("conectar Fase 3 entra", fyd_app.fyd_conectar() is True)
    fyd_app.update_idletasks()
    fyd_app.update()
    fyd_checar("área de trabalho visível",
               bool(fyd_app.fyd_frame_workspace.winfo_ismapped()))
    fyd_checar("conectado marcado", fyd_app.fyd_conectado is True)
    fyd_app.fyd_desconectar()
    fyd_app.destroy()

    print(f"\n{len(fyd_falhas)} falhas" if fyd_falhas
          else "\nfluxo de conexão: tudo ok")
    return 1 if fyd_falhas else 0


if __name__ == "__main__":
    sys.exit(main())
