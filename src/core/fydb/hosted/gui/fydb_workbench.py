#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
FYDB Workbench 3.0 — capacidade e login do FydelisTechOS (Fase 3)
Autor: Adiel Santos Fontes · Muse coautor
Visual FydelisTechOS: fundo preto-roxo, neon roxo/azul, logo real.
Fluxo: tela de conexão (host/porta, testar, conectar) -> área de trabalho
com navegador de bancos/tabelas/views, grade, consulta, auditoria e CVE.
Servidor localhost e sem autenticação nesta fase: não exponha a porta.
Uso: python3 gui/fydb_workbench.py [host] [porta]
     python3 gui/fydb_workbench.py --captura-conexao arquivo.png
     python3 gui/fydb_workbench.py 127.0.0.1 48291 --captura-workbench arquivo.png
"""
import base64
import json
import os
import socket
import sys
import tkinter as tk
from tkinter import filedialog, messagebox, ttk
from urllib.parse import quote, unquote

FYD_VERSAO = "3.0"
FYD_FUNDO = "#0a0618"
FYD_PAINEL = "#150b2e"
FYD_PAINEL2 = "#1d1140"
FYD_ROXO = "#8b3dff"
FYD_ROXO_CL = "#b26bff"
FYD_AZUL = "#22c8ff"
FYD_TEXTO = "#f2eaff"
FYD_MUTED = "#a99bd6"
FYD_VERDE = "#2ee6a8"
FYD_VERMELHO = "#ff5470"
FYD_AMARELO = "#ffd166"
FYD_BORDA = "#3a2470"
FYD_TIPOS = ("inteiro", "decimal", "texto", "data", "logico")
FYD_DIR = os.path.dirname(os.path.abspath(__file__))
FYD_LOGO_256 = os.path.join(FYD_DIR, "assets", "logo-menu-256.png")


def fyd_pasta_config():
    if os.name == "nt":
        return os.path.join(os.environ.get("APPDATA") or os.path.expanduser("~"), "FydbWorkbench")
    return os.path.join(os.path.expanduser("~"), ".config", "fydb-workbench")


class FydCliente:
    """Cliente do protocolo texto do fydb_server."""

    def __init__(self, fyd_host="127.0.0.1", fyd_porta=48291):
        self.fyd_host = fyd_host
        self.fyd_porta = fyd_porta
        self.fyd_sock = None
        self.fyd_buffer = b""

    def conectar(self):
        self.fyd_sock = socket.create_connection((self.fyd_host, self.fyd_porta), timeout=5)
        self.fyd_buffer = b""
        return self.comando("PING")

    def fechar(self):
        if self.fyd_sock:
            try:
                self.fyd_sock.close()
            except OSError:
                pass
        self.fyd_sock = None
        self.fyd_buffer = b""

    def comando(self, fyd_linha):
        if not self.fyd_sock:
            raise ConnectionError("não conectado")
        self.fyd_sock.sendall((fyd_linha + "\n").encode("utf-8"))
        fyd_linhas = []
        while True:
            while b"\n" not in self.fyd_buffer:
                fyd_dados = self.fyd_sock.recv(8192)
                if not fyd_dados:
                    raise ConnectionError("servidor encerrou a conexão")
                self.fyd_buffer += fyd_dados
            fyd_bruta, self.fyd_buffer = self.fyd_buffer.split(b"\n", 1)
            fyd_texto = fyd_bruta.decode("utf-8", "replace").rstrip("\r")
            fyd_linhas.append(fyd_texto)
            if fyd_texto.startswith("OK") or fyd_texto.startswith("ERRO"):
                return fyd_linhas


FYD_MSG_SERVIDOR_ANTIGO = (
    "Este fydb_server é antigo e não tem a capacidade nem o login da Fase 3. "
    "Pare o servidor antigo e rode ./iniciar-fydb.sh na pasta nova. "
    "Seu banco não é apagado: as tabelas são migradas com backup."
)


def fyd_validar_servidor_fase2(fyd_resposta):
    """Só aceita servidor Fase 3; antigo responde PING sem fase=3."""
    fyd_texto = " ".join(fyd_resposta or [])
    if "fase=3" not in fyd_texto:
        raise ConnectionError(FYD_MSG_SERVIDOR_ANTIGO)
    return fyd_resposta


def fyd_mensagem_erro_conexao(fyd_erro):
    fyd_texto = str(fyd_erro)
    if "antigo" in fyd_texto or "comando desconhecido" in fyd_texto:
        return FYD_MSG_SERVIDOR_ANTIGO
    if "Connection refused" in fyd_texto or "Errno 111" in fyd_texto:
        return "Servidor não respondeu nessa porta. Rode ./iniciar-fydb.sh e tente de novo."
    if "timed out" in fyd_texto or "timeout" in fyd_texto.lower():
        return "Servidor demorou para responder. Confira host/porta e tente de novo."
    return "Não conectou. Confira host/porta e se o fydb_server da Fase 3 está rodando."


def fyd_codificar(fyd_valor):
    return quote(str(fyd_valor), safe="-_.")


def fyd_decodificar(fyd_valor):
    return unquote(str(fyd_valor))


def fyd_parse_colunas(fyd_spec):
    fyd_colunas = []
    for fyd_parte in fyd_spec.split(","):
        fyd_campos = fyd_parte.split(":")
        if len(fyd_campos) >= 2:
            fyd_colunas.append({"nome": fyd_campos[0], "tipo": fyd_campos[1],
                                "pk": len(fyd_campos) > 2 and fyd_campos[2] == "pk"})
    return fyd_colunas


class FydWorkbench(tk.Tk):
    def __init__(self, fyd_host="127.0.0.1", fyd_porta=48291):
        super().__init__()
        self.title(f"FYDB Workbench {FYD_VERSAO} — FydelisTech")
        self.geometry("1220x800")
        self.minsize(980, 620)
        self.configure(bg=FYD_FUNDO)
        self.fyd_cliente = FydCliente(fyd_host, fyd_porta)
        self.fyd_imagens = []
        self.fyd_conectado = False
        self.fyd_banco_atual = ""
        self.fyd_tabela_atual = ""
        self.fyd_view_atual = ""
        self.fyd_colunas_atuais = []
        self.fyd_campos_inserir = {}
        self.fyd_historico_consultas = []
        self._fyd_estilos()
        self._fyd_icone_janela()
        self._fyd_montar_conexao(fyd_host, fyd_porta)
        self._fyd_montar_workspace()
        self._fyd_mostrar_conexao()
        self._fyd_splash()

    def _fyd_estilos(self):
        fyd_st = ttk.Style(self)
        fyd_st.theme_use("clam")
        fyd_st.configure("Treeview", background=FYD_PAINEL, foreground=FYD_TEXTO,
                         fieldbackground=FYD_PAINEL, rowheight=28,
                         font=("DejaVu Sans", 11), borderwidth=0)
        fyd_st.configure("Treeview.Heading", background=FYD_PAINEL2, foreground=FYD_AZUL,
                         font=("DejaVu Sans", 11, "bold"), relief="flat")
        fyd_st.map("Treeview", background=[("selected", FYD_ROXO)],
                   foreground=[("selected", "#ffffff")])
        for fyd_nome in ("Vertical.TScrollbar", "Horizontal.TScrollbar"):
            fyd_st.configure(fyd_nome, background=FYD_PAINEL2, troughcolor=FYD_FUNDO, borderwidth=0)
        fyd_st.configure("TNotebook", background=FYD_FUNDO, borderwidth=0)
        fyd_st.configure("TNotebook.Tab", background=FYD_PAINEL, foreground=FYD_MUTED,
                         font=("DejaVu Sans", 11, "bold"), padding=(16, 7))
        fyd_st.map("TNotebook.Tab", background=[("selected", FYD_ROXO)],
                   foreground=[("selected", "#ffffff")])
        fyd_st.configure("TCombobox", fieldbackground=FYD_PAINEL2, background=FYD_PAINEL2,
                         foreground=FYD_TEXTO, arrowcolor=FYD_AZUL)

    def _fyd_carregar_logo(self, fyd_tam):
        try:
            fyd_img = tk.PhotoImage(file=FYD_LOGO_256)
        except tk.TclError:
            return None
        fyd_fator = max(1, fyd_img.width() // fyd_tam)
        if fyd_fator > 1:
            fyd_img = fyd_img.subsample(fyd_fator, fyd_fator)
        self.fyd_imagens.append(fyd_img)
        return fyd_img

    def _fyd_icone_janela(self):
        fyd_icone = self._fyd_carregar_logo(64)
        if fyd_icone:
            self.iconphoto(True, fyd_icone)

    def _fyd_splash(self):
        fyd_splash = tk.Toplevel(self)
        fyd_splash.overrideredirect(True)
        fyd_splash.configure(bg=FYD_FUNDO)
        fyd_larg, fyd_alt = 460, 420
        fyd_x = (self.winfo_screenwidth() - fyd_larg) // 2
        fyd_y = (self.winfo_screenheight() - fyd_alt) // 2
        fyd_splash.geometry(f"{fyd_larg}x{fyd_alt}+{fyd_x}+{fyd_y}")
        fyd_logo = self._fyd_carregar_logo(220)
        if fyd_logo:
            tk.Label(fyd_splash, image=fyd_logo, bg=FYD_FUNDO).pack(pady=(28, 6))
        tk.Label(fyd_splash, text="FYDB Workbench", bg=FYD_FUNDO, fg=FYD_TEXTO,
                 font=("DejaVu Sans", 24, "bold")).pack()
        tk.Label(fyd_splash, text="Conectando ideias. Dominando sistemas.", bg=FYD_FUNDO,
                 fg=FYD_ROXO_CL, font=("DejaVu Sans", 12, "italic")).pack(pady=(4, 2))
        tk.Label(fyd_splash, text="por Adiel Santos Fontes", bg=FYD_FUNDO, fg=FYD_MUTED,
                 font=("DejaVu Sans", 10)).pack()
        fyd_splash.after(1100, fyd_splash.destroy)

    def _fyd_botao(self, fyd_pai, fyd_texto, fyd_cmd, fyd_cor=FYD_ROXO):
        return tk.Button(fyd_pai, text=fyd_texto, command=fyd_cmd, bg=fyd_cor, fg="#ffffff",
                         activebackground=FYD_ROXO_CL, activeforeground="#ffffff", relief="flat",
                         bd=0, font=("DejaVu Sans", 11, "bold"), padx=14, pady=7, cursor="hand2")

    def _fyd_rotulo(self, fyd_pai, fyd_texto, fyd_tam=11, fyd_cor=FYD_TEXTO, fyd_bold=False):
        return tk.Label(fyd_pai, text=fyd_texto, bg=fyd_pai.cget("bg"), fg=fyd_cor,
                        font=("DejaVu Sans", fyd_tam, "bold" if fyd_bold else "normal"))

    def _fyd_entrada(self, fyd_pai, fyd_valor="", fyd_larg=None):
        fyd_e = tk.Entry(fyd_pai, bg=FYD_PAINEL2, fg=FYD_TEXTO, insertbackground=FYD_AZUL,
                         relief="flat", font=("DejaVu Sans", 12),
                         highlightbackground=FYD_BORDA, highlightthickness=1)
        if fyd_larg:
            fyd_e.configure(width=fyd_larg)
        if fyd_valor:
            fyd_e.insert(0, str(fyd_valor))
        return fyd_e

    def _fyd_arquivo_conexoes(self):
        return os.path.join(fyd_pasta_config(), "conexoes.json")

    def fyd_carregar_conexoes(self):
        try:
            with open(self._fyd_arquivo_conexoes(), encoding="utf-8") as fyd_arq:
                fyd_dados = json.load(fyd_arq)
            return fyd_dados if isinstance(fyd_dados, list) else []
        except (OSError, ValueError):
            return []

    def fyd_salvar_conexao(self, fyd_nome, fyd_host, fyd_porta):
        fyd_conexoes = [fyd_c for fyd_c in self.fyd_carregar_conexoes() if fyd_c.get("nome") != fyd_nome]
        fyd_conexoes.insert(0, {"nome": fyd_nome, "host": fyd_host, "porta": int(fyd_porta)})
        try:
            os.makedirs(fyd_pasta_config(), exist_ok=True)
            with open(self._fyd_arquivo_conexoes(), "w", encoding="utf-8") as fyd_arq:
                json.dump(fyd_conexoes[:20], fyd_arq, ensure_ascii=False, indent=2)
        except OSError:
            pass
        self._fyd_atualizar_lista_conexoes()

    def _fyd_montar_conexao(self, fyd_host, fyd_porta):
        self.fyd_frame_conexao = tk.Frame(self, bg=FYD_FUNDO)
        fyd_centro = tk.Frame(self.fyd_frame_conexao, bg=FYD_FUNDO)
        fyd_centro.place(relx=0.5, rely=0.5, anchor="center", width=760)
        fyd_cab = tk.Frame(fyd_centro, bg=FYD_FUNDO)
        fyd_cab.pack(fill="x", pady=(0, 14))
        fyd_logo = self._fyd_carregar_logo(92)
        if fyd_logo:
            tk.Label(fyd_cab, image=fyd_logo, bg=FYD_FUNDO).pack(side="left", padx=(0, 14))
        fyd_tit = tk.Frame(fyd_cab, bg=FYD_FUNDO)
        fyd_tit.pack(side="left")
        self._fyd_rotulo(fyd_tit, f"FYDB Workbench {FYD_VERSAO}", 28, FYD_TEXTO, True).pack(anchor="w")
        self._fyd_rotulo(fyd_tit, "Banco nativo do FydelisTechOS · por Adiel Santos Fontes",
                         12, FYD_MUTED).pack(anchor="w")
        self._fyd_rotulo(fyd_tit, "Conecte ao fydb_server para criar bancos, tabelas e views.",
                         12, FYD_AZUL).pack(anchor="w", pady=(6, 0))
        fyd_card = tk.Frame(fyd_centro, bg=FYD_PAINEL, highlightbackground=FYD_BORDA,
                            highlightthickness=1, padx=24, pady=20)
        fyd_card.pack(fill="x")
        self._fyd_rotulo(fyd_card, "Nova conexão", 16, FYD_TEXTO, True).pack(anchor="w", pady=(0, 12))
        fyd_grade = tk.Frame(fyd_card, bg=FYD_PAINEL)
        fyd_grade.pack(fill="x")
        fyd_grade.columnconfigure(1, weight=1)
        for fyd_linha, fyd_rotulo in ((0, "Nome da conexão"), (1, "Host"), (2, "Porta")):
            self._fyd_rotulo(fyd_grade, fyd_rotulo, 11, FYD_MUTED, True).grid(
                row=fyd_linha, column=0, sticky="w", pady=5, padx=(0, 12))
        self.fyd_conn_nome = self._fyd_entrada(fyd_grade, "Meu FYDB local")
        self.fyd_conn_nome.grid(row=0, column=1, sticky="ew", ipady=7, pady=5)
        self.fyd_conn_host = self._fyd_entrada(fyd_grade, fyd_host)
        self.fyd_conn_host.grid(row=1, column=1, sticky="ew", ipady=7, pady=5)
        self.fyd_conn_porta = self._fyd_entrada(fyd_grade, fyd_porta, 14)
        self.fyd_conn_porta.grid(row=2, column=1, sticky="w", ipady=7, pady=5)
        self.fyd_conn_status = self._fyd_rotulo(
            fyd_card, "Servidor ainda não testado. Suba antes: ./fydb_server banco.fydb 48291",
            11, FYD_AMARELO)
        self.fyd_conn_status.configure(wraplength=680, justify="left")
        self.fyd_conn_status.pack(anchor="w", fill="x", pady=(12, 4))
        fyd_aviso = self._fyd_rotulo(fyd_card, "Aviso: servidor só localhost. Login de usuário existe, mas não exponha a porta na rede.",
                         10, FYD_MUTED)
        fyd_aviso.configure(wraplength=680, justify="left")
        fyd_aviso.pack(anchor="w", fill="x", pady=(0, 12))
        fyd_botoes = tk.Frame(fyd_card, bg=FYD_PAINEL)
        fyd_botoes.pack(fill="x")
        self._fyd_botao(fyd_botoes, "Testar conexão", self.fyd_testar_conexao, FYD_AZUL).pack(side="left", padx=(0, 8))
        self._fyd_botao(fyd_botoes, "Conectar", self.fyd_conectar).pack(side="left")
        self._fyd_rotulo(fyd_centro, "Conexões salvas (sem senha)", 13, FYD_TEXTO, True).pack(anchor="w", pady=(18, 6))
        self.fyd_lista_conexoes = tk.Listbox(fyd_centro, height=4, bg=FYD_PAINEL, fg=FYD_TEXTO,
                                             selectbackground=FYD_ROXO, relief="flat",
                                             font=("DejaVu Sans", 11),
                                             highlightbackground=FYD_BORDA, highlightthickness=1)
        self.fyd_lista_conexoes.pack(fill="x")
        self.fyd_lista_conexoes.bind("<Double-Button-1>", lambda _e: self._fyd_usar_conexao_salva())
        self._fyd_atualizar_lista_conexoes()

    def _fyd_atualizar_lista_conexoes(self):
        if not hasattr(self, "fyd_lista_conexoes"):
            return
        self.fyd_lista_conexoes.delete(0, "end")
        for fyd_c in self.fyd_carregar_conexoes():
            self.fyd_lista_conexoes.insert("end", f"{fyd_c.get('nome', 'FYDB')} — {fyd_c.get('host')}:{fyd_c.get('porta')}")

    def _fyd_usar_conexao_salva(self):
        fyd_sel = self.fyd_lista_conexoes.curselection()
        fyd_conexoes = self.fyd_carregar_conexoes()
        if not fyd_sel or fyd_sel[0] >= len(fyd_conexoes):
            return
        fyd_c = fyd_conexoes[fyd_sel[0]]
        for fyd_campo, fyd_valor in ((self.fyd_conn_nome, fyd_c.get("nome", "")),
                                     (self.fyd_conn_host, fyd_c.get("host", "127.0.0.1")),
                                     (self.fyd_conn_porta, fyd_c.get("porta", 48291))):
            fyd_campo.delete(0, "end")
            fyd_campo.insert(0, str(fyd_valor))
        self.fyd_conectar()

    def _fyd_dados_conexao(self):
        fyd_nome = self.fyd_conn_nome.get().strip() or "Meu FYDB"
        fyd_host = self.fyd_conn_host.get().strip() or "127.0.0.1"
        try:
            fyd_porta = int(self.fyd_conn_porta.get().strip())
            if not 1 <= fyd_porta <= 65535:
                raise ValueError
        except ValueError:
            raise ValueError("Porta inválida: use um número de 1 a 65535.") from None
        return fyd_nome, fyd_host, fyd_porta

    def fyd_testar_conexao(self):
        try:
            _fyd_nome, fyd_host, fyd_porta = self._fyd_dados_conexao()
            fyd_teste = FydCliente(fyd_host, fyd_porta)
            fyd_resposta = fyd_validar_servidor_fase2(fyd_teste.conectar())
            fyd_teste.fechar()
        except (ValueError, ConnectionError, OSError) as fyd_erro:
            self.fyd_conn_status.configure(
                text=fyd_mensagem_erro_conexao(fyd_erro), fg=FYD_VERMELHO)
            return False
        self.fyd_conn_status.configure(
            text=f"Conexão OK em {fyd_host}:{fyd_porta}. Servidor Fase 3 pronto: clique Conectar.",
            fg=FYD_VERDE)
        return True

    def fyd_conectar(self):
        try:
            fyd_nome, fyd_host, fyd_porta = self._fyd_dados_conexao()
            self.fyd_cliente.fechar()
            self.fyd_cliente = FydCliente(fyd_host, fyd_porta)
            fyd_validar_servidor_fase2(self.fyd_cliente.conectar())
            fyd_resposta = self.fyd_cliente.comando("CONECTAR " + fyd_nome.replace(" ", "_"))
            if fyd_resposta[-1].startswith("ERRO"):
                raise ConnectionError(fyd_resposta[-1])
        except (ValueError, ConnectionError, OSError) as fyd_erro:
            self.fyd_cliente.fechar()
            self.fyd_conn_status.configure(
                text=fyd_mensagem_erro_conexao(fyd_erro), fg=FYD_VERMELHO)
            return False
        self.fyd_conectado = True
        self.fyd_salvar_conexao(fyd_nome, fyd_host, fyd_porta)
        self.fyd_status.configure(text=f"● conectado {fyd_host}:{fyd_porta}", fg=FYD_VERDE)
        self._fyd_mostrar_workspace()
        self.fyd_registrar_log(f"Conectado em {fyd_host}:{fyd_porta} ({fyd_nome})")
        self.fyd_atualizar_navegador()
        self.fyd_atualizar_auditoria()
        self.fyd_atualizar_cves()
        return True

    def fyd_desconectar(self):
        if self.fyd_conectado:
            try:
                self.fyd_cliente.comando("DESCONECTAR")
            except (ConnectionError, OSError):
                pass
        self.fyd_cliente.fechar()
        self.fyd_conectado = False
        self.fyd_banco_atual = self.fyd_tabela_atual = self.fyd_view_atual = ""
        self.fyd_conn_status.configure(text="Desconectado. Você pode testar ou conectar de novo.", fg=FYD_AMARELO)
        self._fyd_mostrar_conexao()

    def _fyd_mostrar_conexao(self):
        self.fyd_frame_workspace.pack_forget()
        self.fyd_frame_conexao.pack(fill="both", expand=True)

    def _fyd_mostrar_workspace(self):
        self.fyd_frame_conexao.pack_forget()
        self.fyd_frame_workspace.pack(fill="both", expand=True)

    def _fyd_montar_workspace(self):
        self.fyd_frame_workspace = tk.Frame(self, bg=FYD_FUNDO)
        fyd_cab = tk.Frame(self.fyd_frame_workspace, bg=FYD_PAINEL,
                           highlightbackground=FYD_BORDA, highlightthickness=1)
        fyd_cab.pack(fill="x", padx=12, pady=(12, 8))
        fyd_logo = self._fyd_carregar_logo(56)
        if fyd_logo:
            tk.Label(fyd_cab, image=fyd_logo, bg=FYD_PAINEL).pack(side="left", padx=(12, 4), pady=8)
        fyd_tit = tk.Frame(fyd_cab, bg=FYD_PAINEL)
        fyd_tit.pack(side="left", pady=8)
        self._fyd_rotulo(fyd_tit, f"FYDB Workbench {FYD_VERSAO}", 20, FYD_TEXTO, True).pack(anchor="w")
        self._fyd_rotulo(fyd_tit, "Capacidade, usuários do FydelisTechOS e views · localhost",
                         10, FYD_MUTED).pack(anchor="w")
        self._fyd_botao(fyd_cab, "Desconectar", self.fyd_desconectar, FYD_VERMELHO).pack(
            side="right", padx=12, pady=12)
        self.fyd_status = self._fyd_rotulo(fyd_cab, "● desconectado", 11, FYD_VERMELHO, True)
        self.fyd_status.pack(side="right", padx=8)
        fyd_corpo = tk.Frame(self.fyd_frame_workspace, bg=FYD_FUNDO)
        fyd_corpo.pack(fill="both", expand=True, padx=12, pady=(0, 8))
        fyd_lateral = tk.Frame(fyd_corpo, bg=FYD_PAINEL, highlightbackground=FYD_BORDA,
                               highlightthickness=1, width=310)
        fyd_lateral.pack(side="left", fill="y", padx=(0, 10))
        fyd_lateral.pack_propagate(False)
        self._fyd_rotulo(fyd_lateral, "Navegador", 14, FYD_TEXTO, True).pack(anchor="w", padx=12, pady=(12, 4))
        self._fyd_rotulo(fyd_lateral, "Clique em banco, tabela ou view.", 10, FYD_MUTED).pack(anchor="w", padx=12)
        fyd_botoes_nav = tk.Frame(fyd_lateral, bg=FYD_PAINEL)
        fyd_botoes_nav.pack(fill="x", padx=10, pady=10)
        self._fyd_botao(fyd_botoes_nav, "+ Banco", self.fyd_dialogo_banco).pack(side="left", padx=2)
        self._fyd_botao(fyd_botoes_nav, "+ Tabela", self.fyd_dialogo_tabela, FYD_AZUL).pack(side="left", padx=2)
        self._fyd_botao(fyd_botoes_nav, "+ View", self.fyd_dialogo_view, FYD_PAINEL2).pack(side="left", padx=2)
        self.fyd_navegador = ttk.Treeview(fyd_lateral, show="tree", selectmode="browse")
        self.fyd_navegador.pack(fill="both", expand=True, padx=8, pady=(0, 8))
        self.fyd_navegador.bind("<<TreeviewSelect>>", lambda _e: self._fyd_selecionar_navegador())
        self._fyd_botao(fyd_lateral, "Atualizar navegador", self.fyd_atualizar_navegador,
                        FYD_PAINEL2).pack(fill="x", padx=10, pady=(0, 12))
        fyd_principal = tk.Frame(fyd_corpo, bg=FYD_FUNDO)
        fyd_principal.pack(side="left", fill="both", expand=True)
        self.fyd_abas = ttk.Notebook(fyd_principal)
        self.fyd_abas.pack(fill="both", expand=True)
        self._fyd_aba_dados()
        self._fyd_aba_consulta()
        self._fyd_aba_auditoria()
        self._fyd_aba_cves()
        self._fyd_aba_usuarios()
        self._fyd_rotulo(self.fyd_frame_workspace, "Log", 10, FYD_AZUL, True).pack(anchor="w", padx=12)
        self.fyd_log = tk.Text(self.fyd_frame_workspace, height=5, bg=FYD_PAINEL, fg=FYD_VERDE,
                               insertbackground=FYD_AZUL, relief="flat",
                               font=("DejaVu Sans Mono", 10),
                               highlightbackground=FYD_BORDA, highlightthickness=1)
        self.fyd_log.pack(fill="x", padx=12, pady=(2, 12))
        self.fyd_log.configure(state="disabled")

    def _fyd_aba_dados(self):
        fyd_frame = tk.Frame(self.fyd_abas, bg=FYD_FUNDO)
        self.fyd_abas.add(fyd_frame, text="Dados")
        self.fyd_titulo_dados = self._fyd_rotulo(
            fyd_frame, "Selecione um banco e uma tabela no navegador.", 15, FYD_TEXTO, True)
        self.fyd_titulo_dados.pack(anchor="w", pady=(10, 4))
        self.fyd_subtitulo_dados = self._fyd_rotulo(fyd_frame, "", 10, FYD_MUTED)
        self.fyd_subtitulo_dados.pack(anchor="w", pady=(0, 2))
        self.fyd_capacidade_dados = self._fyd_rotulo(fyd_frame, "", 11, FYD_AZUL, True)
        self.fyd_capacidade_dados.configure(wraplength=900, justify="left")
        self.fyd_capacidade_dados.pack(anchor="w", fill="x", pady=(0, 8))
        fyd_busca = tk.Frame(fyd_frame, bg=FYD_FUNDO)
        fyd_busca.pack(fill="x", pady=(0, 8))
        self.fyd_entrada_busca = self._fyd_entrada(fyd_busca)
        self.fyd_entrada_busca.pack(side="left", fill="x", expand=True, ipady=7, padx=(0, 8))
        self.fyd_entrada_busca.bind("<Return>", lambda _e: self.fyd_buscar_registros())
        self._fyd_botao(fyd_busca, "Buscar", self.fyd_buscar_registros, FYD_AZUL).pack(side="left", padx=3)
        self._fyd_botao(fyd_busca, "Listar tudo", self.fyd_listar_atual, FYD_PAINEL2).pack(side="left", padx=3)
        self._fyd_botao(fyd_busca, "Remover selecionado", self.fyd_remover_registro, FYD_VERMELHO).pack(side="left", padx=3)
        fyd_acoes = tk.Frame(fyd_frame, bg=FYD_FUNDO)
        fyd_acoes.pack(fill="x", pady=(0, 8))
        self._fyd_botao(fyd_acoes, "Backup da tabela", self.fyd_backup_tabela, FYD_PAINEL2).pack(side="left", padx=3)
        self._fyd_botao(fyd_acoes, "Restaurar backup", self.fyd_restaurar_tabela, FYD_PAINEL2).pack(side="left", padx=3)
        self._fyd_botao(fyd_acoes, "Compactar", self.fyd_compactar_tabela, FYD_PAINEL2).pack(side="left", padx=3)
        self._fyd_botao(fyd_acoes, "Anexar arquivo", self.fyd_anexar_blob, FYD_AZUL).pack(side="left", padx=3)
        self._fyd_botao(fyd_acoes, "Baixar anexo", self.fyd_baixar_blob, FYD_AZUL).pack(side="left", padx=3)
        fyd_grade_frame = tk.Frame(fyd_frame, bg=FYD_FUNDO)
        fyd_grade_frame.pack(fill="both", expand=True)
        self.fyd_grade = ttk.Treeview(fyd_grade_frame, show="headings", selectmode="browse")
        fyd_scroll_y = ttk.Scrollbar(fyd_grade_frame, orient="vertical", command=self.fyd_grade.yview)
        fyd_scroll_x = ttk.Scrollbar(fyd_grade_frame, orient="horizontal", command=self.fyd_grade.xview)
        self.fyd_grade.configure(yscrollcommand=fyd_scroll_y.set, xscrollcommand=fyd_scroll_x.set)
        self.fyd_grade.grid(row=0, column=0, sticky="nsew")
        fyd_scroll_y.grid(row=0, column=1, sticky="ns")
        fyd_scroll_x.grid(row=1, column=0, sticky="ew")
        fyd_grade_frame.rowconfigure(0, weight=1)
        fyd_grade_frame.columnconfigure(0, weight=1)
        self._fyd_rotulo(fyd_frame, "Inserir registro", 12, FYD_TEXTO, True).pack(anchor="w", pady=(10, 4))
        self.fyd_frame_inserir = tk.Frame(fyd_frame, bg=FYD_FUNDO)
        self.fyd_frame_inserir.pack(fill="x", padx=4)
        self._fyd_botao(fyd_frame, "Inserir registro", self.fyd_inserir_registro).pack(anchor="e", pady=8)

    def _fyd_aba_consulta(self):
        fyd_frame = tk.Frame(self.fyd_abas, bg=FYD_FUNDO)
        self.fyd_abas.add(fyd_frame, text="Consulta")
        self._fyd_rotulo(fyd_frame, "Editor de consulta simples", 15, FYD_TEXTO, True).pack(anchor="w", pady=(10, 4))
        self._fyd_rotulo(fyd_frame,
                         "Exemplos: USE loja;  SELECT * FROM clientes WHERE cidade = 'Salvador';  "
                         "CREATE TABLE produtos (id inteiro pk, nome texto);  CREATE VIEW v AS SELECT * FROM clientes",
                         10, FYD_MUTED).pack(anchor="w", pady=(0, 8))
        self.fyd_editor_consulta = tk.Text(
            fyd_frame, height=6, bg=FYD_PAINEL, fg=FYD_TEXTO, insertbackground=FYD_AZUL,
            relief="flat", font=("DejaVu Sans Mono", 12),
            highlightbackground=FYD_BORDA, highlightthickness=1)
        self.fyd_editor_consulta.pack(fill="x")
        self.fyd_editor_consulta.insert("1.0", "SELECT * FROM clientes;")
        fyd_botoes = tk.Frame(fyd_frame, bg=FYD_FUNDO)
        fyd_botoes.pack(fill="x", pady=8)
        self._fyd_botao(fyd_botoes, "Executar consulta", self.fyd_executar_consulta).pack(side="left", padx=(0, 8))
        self._fyd_rotulo(fyd_botoes, "Histórico: clique duas vezes para reutilizar.", 10, FYD_MUTED).pack(side="left")
        self.fyd_grade_consulta = ttk.Treeview(fyd_frame, show="headings", selectmode="browse")
        self.fyd_grade_consulta.pack(fill="both", expand=True, pady=(0, 8))
        self.fyd_lista_historico = tk.Listbox(fyd_frame, height=4, bg=FYD_PAINEL, fg=FYD_TEXTO,
                                              selectbackground=FYD_ROXO, relief="flat",
                                              font=("DejaVu Sans Mono", 10),
                                              highlightbackground=FYD_BORDA, highlightthickness=1)
        self.fyd_lista_historico.pack(fill="x", pady=(0, 8))
        self.fyd_lista_historico.bind("<Double-Button-1>", lambda _e: self._fyd_reutilizar_consulta())

    def _fyd_aba_auditoria(self):
        fyd_frame = tk.Frame(self.fyd_abas, bg=FYD_FUNDO)
        self.fyd_abas.add(fyd_frame, text="Auditoria")
        self._fyd_rotulo(fyd_frame, "Trilha append-only: conexão, criação e alterações ficam registradas.",
                         10, FYD_MUTED).pack(anchor="w", pady=(8, 4))
        self.fyd_grade_auditoria = ttk.Treeview(
            fyd_frame, columns=("quando", "uid", "op", "indice", "resultado"), show="headings")
        for fyd_col, fyd_titulo, fyd_larg in (
                ("quando", "Quando", 170), ("uid", "UID", 70), ("op", "Operação", 300),
                ("indice", "Índice", 90), ("resultado", "Resultado", 110)):
            self.fyd_grade_auditoria.heading(fyd_col, text=fyd_titulo)
            self.fyd_grade_auditoria.column(fyd_col, width=fyd_larg, anchor="center")
        self.fyd_grade_auditoria.pack(fill="both", expand=True)
        self._fyd_botao(fyd_frame, "Atualizar auditoria", self.fyd_atualizar_auditoria,
                        FYD_AZUL).pack(anchor="e", pady=8)

    def _fyd_aba_cves(self):
        fyd_frame = tk.Frame(self.fyd_abas, bg=FYD_FUNDO)
        self.fyd_abas.add(fyd_frame, text="Controle de CVE")
        fyd_form = tk.Frame(fyd_frame, bg=FYD_FUNDO)
        fyd_form.pack(fill="x", pady=(8, 4))
        self.fyd_campos_cve = {}
        for fyd_campo, fyd_rotulo, fyd_larg in (
                ("id", "CVE", 22), ("severidade", "Severidade", 12), ("cvss", "CVSS", 7),
                ("produto", "Produto afetado", 20), ("status", "Status", 12), ("data", "Data", 12)):
            fyd_caixa = tk.Frame(fyd_form, bg=FYD_FUNDO)
            fyd_caixa.pack(side="left", padx=(0, 8))
            self._fyd_rotulo(fyd_caixa, fyd_rotulo, 9, FYD_MUTED).pack(anchor="w")
            fyd_entrada = self._fyd_entrada(fyd_caixa, "", fyd_larg)
            fyd_entrada.pack(ipady=5)
            self.fyd_campos_cve[fyd_campo] = fyd_entrada
        self.fyd_campos_cve["status"].insert(0, "pendente")
        fyd_botoes = tk.Frame(fyd_frame, bg=FYD_FUNDO)
        fyd_botoes.pack(fill="x", pady=4)
        self._fyd_botao(fyd_botoes, "Cadastrar CVE", self.fyd_cve_inserir).pack(side="left", padx=3)
        self._fyd_botao(fyd_botoes, "Buscar CVE", self.fyd_cve_buscar, FYD_AZUL).pack(side="left", padx=3)
        self._fyd_botao(fyd_botoes, "Listar CVEs", self.fyd_atualizar_cves, FYD_PAINEL2).pack(side="left", padx=3)
        self.fyd_grade_cve = ttk.Treeview(
            fyd_frame, columns=("id", "severidade", "cvss", "produto", "status", "data"), show="headings")
        for fyd_col, fyd_titulo, fyd_larg in (
                ("id", "CVE", 200), ("severidade", "Severidade", 120), ("cvss", "CVSS", 80),
                ("produto", "Produto afetado", 240), ("status", "Status", 120), ("data", "Data", 120)):
            self.fyd_grade_cve.heading(fyd_col, text=fyd_titulo)
            self.fyd_grade_cve.column(fyd_col, width=fyd_larg, anchor="center")
        self.fyd_grade_cve.pack(fill="both", expand=True, pady=(4, 8))

    def _fyd_formatar_bytes(self, fyd_bytes):
        fyd_valor = float(fyd_bytes or 0)
        for fyd_unidade in ("B", "KB", "MB", "GB", "TB"):
            if fyd_valor < 1024 or fyd_unidade == "TB":
                return f"{fyd_valor:.1f} {fyd_unidade}" if fyd_unidade != "B" else f"{int(fyd_valor)} B"
            fyd_valor /= 1024
        return f"{fyd_valor:.1f} TB"

    def _fyd_mostrar_capacidade(self, fyd_linha):
        fyd_campos = {}
        for fyd_parte in fyd_linha.replace("OK ", "").replace("CAPACIDADE ", "").split(" "):
            if "=" in fyd_parte:
                fyd_chave, fyd_valor = fyd_parte.split("=", 1)
                fyd_campos[fyd_chave] = fyd_valor
        try:
            fyd_regs = int(fyd_campos.get("registros", 0))
            fyd_cap = int(fyd_campos.get("capacidade", 0))
            fyd_arquivo = int(fyd_campos.get("arquivo_bytes", 0))
            fyd_blob = int(fyd_campos.get("blob_bytes", 0))
        except ValueError:
            return
        fyd_pct = 100.0 * fyd_regs / fyd_cap if fyd_cap else 0
        fyd_aviso = ""
        fyd_cor = FYD_AZUL
        if fyd_pct >= 95:
            fyd_aviso = "  ⚠ quase cheia: aumente a capacidade"
            fyd_cor = FYD_VERMELHO
        elif fyd_pct >= 80:
            fyd_aviso = "  ⚠ passando de 80% da capacidade"
            fyd_cor = FYD_AMARELO
        self.fyd_capacidade_dados.configure(
            text=(f"Capacidade: {fyd_regs:,} de {fyd_cap:,} registros "
                  f"({fyd_pct:.1f}%) · arquivo {self._fyd_formatar_bytes(fyd_arquivo)}"
                  f" · anexos {self._fyd_formatar_bytes(fyd_blob)}{fyd_aviso}").replace(",", "."),
            fg=fyd_cor)

    def _fyd_tabela_selecionada(self):
        if not self.fyd_banco_atual or not self.fyd_tabela_atual:
            messagebox.showinfo("FYDB Workbench", "Abra uma tabela primeiro.")
            return False
        return True

    def fyd_backup_tabela(self):
        if not self._fyd_tabela_selecionada():
            return
        fyd_nome = f"manual{__import__('time').strftime('%Y%m%d%H%M%S')}"
        fyd_resposta = self.fyd_executar(
            f"TABELA_BACKUP {self.fyd_banco_atual} {self.fyd_tabela_atual} {fyd_nome}")
        if fyd_resposta and fyd_resposta[-1].startswith("OK"):
            messagebox.showinfo("FYDB Workbench",
                                f"Backup {fyd_nome} criado e verificado.\n"
                                "Para restaurar, use Restaurar backup e informe esse nome.")
            self.fyd_ultimo_backup = fyd_nome

    def fyd_restaurar_tabela(self):
        if not self._fyd_tabela_selecionada():
            return
        fyd_janela = self._fyd_dialogo("Restaurar backup da tabela", 520, 300)
        self._fyd_rotulo(fyd_janela, "Nome do backup", 11, FYD_MUTED).pack(anchor="w", padx=20)
        fyd_entrada = self._fyd_entrada(fyd_janela, getattr(self, "fyd_ultimo_backup", ""))
        fyd_entrada.pack(fill="x", padx=20, pady=8, ipady=8)

        def fyd_restaurar():
            fyd_nome = fyd_entrada.get().strip()
            if not messagebox.askyesno("FYDB Workbench",
                                       "Restaurar esse backup? O estado atual fica guardado "
                                       "em cópia .antes-restaurar."):
                return
            fyd_resposta = self.fyd_executar(
                f"TABELA_RESTAURAR {self.fyd_banco_atual} {self.fyd_tabela_atual} {fyd_nome}")
            if fyd_resposta and fyd_resposta[-1].startswith("OK"):
                fyd_janela.destroy()
                self.fyd_listar_atual()
        self._fyd_botao(fyd_janela, "Restaurar", fyd_restaurar).pack(anchor="e", padx=20, pady=12)

    def fyd_compactar_tabela(self):
        if not self._fyd_tabela_selecionada():
            return
        fyd_resposta = self.fyd_executar(
            f"TABELA_COMPACTAR {self.fyd_banco_atual} {self.fyd_tabela_atual}")
        if fyd_resposta and fyd_resposta[-1].startswith("OK"):
            self.fyd_listar_atual()

    def _fyd_registro_e_coluna_blob(self):
        if not self._fyd_tabela_selecionada():
            return None, None
        fyd_sel = self.fyd_grade.selection()
        if not fyd_sel:
            messagebox.showinfo("FYDB Workbench", "Selecione um registro na grade primeiro.")
            return None, None
        fyd_id = self.fyd_grade.item(fyd_sel[0], "values")[0]
        fyd_texto = [fyd_c for fyd_c in self.fyd_colunas_atuais if fyd_c["tipo"] == "texto"]
        if not fyd_texto:
            messagebox.showinfo("FYDB Workbench", "A tabela precisa de uma coluna de texto para o anexo.")
            return None, None
        return fyd_id, fyd_texto[-1]["nome"]

    def fyd_anexar_blob(self):
        fyd_id, fyd_coluna = self._fyd_registro_e_coluna_blob()
        if fyd_id is None:
            return
        fyd_caminho = filedialog.askopenfilename(title="Escolha o arquivo para anexar (até 32 MiB)")
        if not fyd_caminho:
            return
        try:
            with open(fyd_caminho, "rb") as fyd_arq:
                fyd_dados = fyd_arq.read()
        except OSError as fyd_erro:
            messagebox.showerror("FYDB Workbench", f"Não li o arquivo: {fyd_erro}")
            return
        if len(fyd_dados) > 32 * 1024 * 1024:
            messagebox.showerror("FYDB Workbench", "Arquivo maior que o limite de 32 MiB por anexo.")
            return
        fyd_b64 = base64.b64encode(fyd_dados).decode("ascii")
        fyd_resposta = self.fyd_executar(
            f"BLOB_GRAVAR {self.fyd_banco_atual} {self.fyd_tabela_atual} {fyd_id} {fyd_coluna} {fyd_b64}")
        if fyd_resposta and fyd_resposta[-1].startswith("OK"):
            self.fyd_listar_atual()

    def fyd_baixar_blob(self):
        fyd_id, fyd_coluna = self._fyd_registro_e_coluna_blob()
        if fyd_id is None:
            return
        fyd_resposta = self.fyd_executar(
            f"BLOB_LER {self.fyd_banco_atual} {self.fyd_tabela_atual} {fyd_id} {fyd_coluna}")
        if not fyd_resposta or not fyd_resposta[-1].startswith("OK"):
            return
        for fyd_linha in fyd_resposta:
            if fyd_linha.startswith("BLOB "):
                fyd_b64 = fyd_linha.split(" ", 2)[2]
                fyd_caminho = filedialog.asksaveasfilename(title="Salvar anexo")
                if fyd_caminho:
                    with open(fyd_caminho, "wb") as fyd_arq:
                        fyd_arq.write(base64.b64decode(fyd_b64))
                    messagebox.showinfo("FYDB Workbench", "Anexo salvo e CRC conferido.")
                return

    def _fyd_aba_usuarios(self):
        fyd_frame = tk.Frame(self.fyd_abas, bg=FYD_FUNDO)
        self.fyd_abas.add(fyd_frame, text="Usuários")
        self._fyd_rotulo(fyd_frame, "Login do FydelisTechOS guardado no FYDB",
                         15, FYD_TEXTO, True).pack(anchor="w", pady=(10, 4))
        self._fyd_rotulo(
            fyd_frame,
            "Senha só como hash forte com salt; nunca aparece na tela, no log ou na auditoria. "
            "O primeiro usuário criado é o administrador da instalação.",
            10, FYD_MUTED).pack(anchor="w", pady=(0, 10))
        fyd_form = tk.Frame(fyd_frame, bg=FYD_FUNDO)
        fyd_form.pack(fill="x")
        self.fyd_campos_usuario = {}
        for fyd_campo, fyd_rotulo, fyd_larg, fyd_oculto in (
                ("login", "Login", 22, False), ("senha", "Senha", 24, True),
                ("senha_nova", "Senha nova (troca)", 24, True)):
            fyd_caixa = tk.Frame(fyd_form, bg=FYD_FUNDO)
            fyd_caixa.pack(side="left", padx=(0, 10))
            self._fyd_rotulo(fyd_caixa, fyd_rotulo, 9, FYD_MUTED).pack(anchor="w")
            fyd_entrada = self._fyd_entrada(fyd_caixa, "", fyd_larg)
            if fyd_oculto:
                fyd_entrada.configure(show="•")
            fyd_entrada.pack(ipady=6)
            self.fyd_campos_usuario[fyd_campo] = fyd_entrada
        fyd_caixa = tk.Frame(fyd_form, bg=FYD_FUNDO)
        fyd_caixa.pack(side="left", padx=(0, 10))
        self._fyd_rotulo(fyd_caixa, "Papel", 9, FYD_MUTED).pack(anchor="w")
        self.fyd_combo_papel = ttk.Combobox(fyd_caixa, values=("admin", "usuario"),
                                            state="readonly", width=12)
        self.fyd_combo_papel.set("admin")
        self.fyd_combo_papel.pack(ipady=4)
        fyd_botoes = tk.Frame(fyd_frame, bg=FYD_FUNDO)
        fyd_botoes.pack(fill="x", pady=10)
        self._fyd_botao(fyd_botoes, "Criar usuário", self.fyd_usuario_criar).pack(side="left", padx=3)
        self._fyd_botao(fyd_botoes, "Testar login", self.fyd_usuario_login, FYD_AZUL).pack(side="left", padx=3)
        self._fyd_botao(fyd_botoes, "Trocar senha", self.fyd_usuario_trocar_senha, FYD_PAINEL2).pack(side="left", padx=3)
        self._fyd_botao(fyd_botoes, "Desbloquear", self.fyd_usuario_desbloquear, FYD_PAINEL2).pack(side="left", padx=3)
        self._fyd_botao(fyd_botoes, "Atualizar lista", self.fyd_atualizar_usuarios, FYD_PAINEL2).pack(side="left", padx=3)
        self.fyd_status_usuario = self._fyd_rotulo(fyd_frame, "", 11, FYD_AMARELO)
        self.fyd_status_usuario.configure(wraplength=900, justify="left")
        self.fyd_status_usuario.pack(anchor="w", fill="x", pady=(0, 8))
        self.fyd_grade_usuarios = ttk.Treeview(
            fyd_frame, columns=("login", "uid", "papel", "senha", "trocar", "bloqueado"),
            show="headings")
        for fyd_col, fyd_titulo, fyd_larg in (
                ("login", "Login", 200), ("uid", "UID", 90), ("papel", "Papel", 130),
                ("senha", "Senha", 140), ("trocar", "Trocar no login", 150),
                ("bloqueado", "Bloqueado", 130)):
            self.fyd_grade_usuarios.heading(fyd_col, text=fyd_titulo)
            self.fyd_grade_usuarios.column(fyd_col, width=fyd_larg, anchor="center")
        self.fyd_grade_usuarios.pack(fill="both", expand=True, pady=(0, 8))

    def _fyd_dados_usuario(self):
        return (self.fyd_campos_usuario["login"].get().strip(),
                self.fyd_campos_usuario["senha"].get(),
                self.fyd_campos_usuario["senha_nova"].get())

    def fyd_usuario_criar(self):
        fyd_login, fyd_senha, _fyd_nova = self._fyd_dados_usuario()
        if not fyd_login or not fyd_senha:
            messagebox.showinfo("FYDB Workbench", "Informe login e senha.")
            return
        fyd_resposta = self.fyd_executar(
            f"USUARIO_CRIAR {fyd_login} {fyd_codificar(fyd_senha)} {self.fyd_combo_papel.get()}")
        self.fyd_campos_usuario["senha"].delete(0, "end")
        if fyd_resposta and fyd_resposta[-1].startswith("OK"):
            self.fyd_status_usuario.configure(
                text=f"Usuário {fyd_login} criado. Agora teste o login.", fg=FYD_VERDE)
            self.fyd_atualizar_usuarios()

    def fyd_usuario_login(self):
        fyd_login, fyd_senha, _fyd_nova = self._fyd_dados_usuario()
        if not fyd_login or not fyd_senha:
            messagebox.showinfo("FYDB Workbench", "Informe login e senha.")
            return
        fyd_resposta = self.fyd_executar(
            f"USUARIO_LOGIN {fyd_login} {fyd_codificar(fyd_senha)}", fyd_mostrar_erro=False)
        self.fyd_campos_usuario["senha"].delete(0, "end")
        if fyd_resposta and fyd_resposta[-1].startswith("OK"):
            fyd_texto = fyd_resposta[-1]
            fyd_extra = " Troque a senha no primeiro acesso." if "trocar_senha=1" in fyd_texto else ""
            self.fyd_status_usuario.configure(
                text=f"Login confirmado para {fyd_login}.{fyd_extra}", fg=FYD_VERDE)
            self.fyd_atualizar_usuarios()
        elif fyd_resposta:
            self.fyd_status_usuario.configure(
                text=fyd_resposta[-1].replace("ERRO ", "", 1), fg=FYD_VERMELHO)

    def fyd_usuario_trocar_senha(self):
        fyd_login, fyd_senha, fyd_nova = self._fyd_dados_usuario()
        if not fyd_login or not fyd_senha or not fyd_nova:
            messagebox.showinfo("FYDB Workbench", "Informe login, senha atual e senha nova.")
            return
        fyd_resposta = self.fyd_executar(
            f"USUARIO_SENHA_TROCAR {fyd_login} {fyd_codificar(fyd_senha)} {fyd_codificar(fyd_nova)}")
        self.fyd_campos_usuario["senha"].delete(0, "end")
        self.fyd_campos_usuario["senha_nova"].delete(0, "end")
        if fyd_resposta and fyd_resposta[-1].startswith("OK"):
            self.fyd_status_usuario.configure(text="Senha trocada.", fg=FYD_VERDE)
            self.fyd_atualizar_usuarios()

    def fyd_usuario_desbloquear(self):
        fyd_login, _fyd_senha, _fyd_nova = self._fyd_dados_usuario()
        if not fyd_login:
            messagebox.showinfo("FYDB Workbench", "Informe o login.")
            return
        fyd_resposta = self.fyd_executar(f"USUARIO_DESBLOQUEAR {fyd_login}")
        if fyd_resposta and fyd_resposta[-1].startswith("OK"):
            self.fyd_status_usuario.configure(text=f"Usuário {fyd_login} desbloqueado.", fg=FYD_VERDE)
            self.fyd_atualizar_usuarios()

    def fyd_atualizar_usuarios(self):
        if not self.fyd_conectado or not hasattr(self, "fyd_grade_usuarios"):
            return
        fyd_resposta = self.fyd_executar("USUARIO_LISTAR", fyd_mostrar_erro=False)
        if not fyd_resposta:
            return
        for fyd_item in self.fyd_grade_usuarios.get_children():
            self.fyd_grade_usuarios.delete(fyd_item)
        for fyd_linha in fyd_resposta:
            if fyd_linha.startswith("USUARIO "):
                fyd_partes = fyd_linha.split(" ")
                fyd_campos = dict(fyd_p.split("=", 1) for fyd_p in fyd_partes[2:] if "=" in fyd_p)
                self.fyd_grade_usuarios.insert("", "end", values=(
                    fyd_partes[1], fyd_campos.get("uid", ""), fyd_campos.get("papel", ""),
                    "********", "sim" if fyd_campos.get("trocar_senha") == "1" else "não",
                    "sim" if fyd_campos.get("bloqueado") == "1" else "não"))

    def fyd_registrar_log(self, fyd_texto):
        self.fyd_log.configure(state="normal")
        self.fyd_log.insert("end", fyd_texto + "\n")
        self.fyd_log.see("end")
        self.fyd_log.configure(state="disabled")

    def fyd_executar(self, fyd_comando, fyd_mostrar_erro=True):
        fyd_mostrado = fyd_comando
        if fyd_comando.startswith(("USUARIO_CRIAR", "USUARIO_LOGIN",
                                   "USUARIO_SENHA_TROCAR", "USUARIO_REDEFINIR",
                                   "BLOB_GRAVAR")):
            fyd_partes = fyd_comando.split(" ")
            fyd_mostrado = " ".join(fyd_partes[:2]) + " ********"
        if len(fyd_mostrado) > 300:
            fyd_mostrado = fyd_mostrado[:300] + "…"
        self.fyd_registrar_log(f"> {fyd_mostrado}")
        try:
            fyd_resposta = self.fyd_cliente.comando(fyd_comando)
        except (ConnectionError, OSError) as fyd_erro:
            self.fyd_registrar_log(f"ERRO de conexão: {fyd_erro}")
            if fyd_mostrar_erro:
                messagebox.showerror("FYDB Workbench", "A conexão caiu. Volte à tela de conexão e conecte de novo.")
            self.fyd_desconectar()
            return None
        for fyd_linha in fyd_resposta:
            self.fyd_registrar_log(fyd_linha[:300] + ("…" if len(fyd_linha) > 300 else ""))
        if fyd_resposta and fyd_resposta[-1].startswith("ERRO") and fyd_mostrar_erro:
            messagebox.showerror("FYDB Workbench", fyd_resposta[-1].replace("ERRO ", "", 1))
        return fyd_resposta

    def fyd_atualizar_navegador(self):
        if not self.fyd_conectado:
            return
        fyd_resposta = self.fyd_executar("BANCOS_LISTAR", fyd_mostrar_erro=False)
        if not fyd_resposta:
            return
        for fyd_item in self.fyd_navegador.get_children():
            self.fyd_navegador.delete(fyd_item)
        fyd_bancos = [fyd_l.split()[1] for fyd_l in fyd_resposta if fyd_l.startswith("BANCO ")]
        for fyd_banco in fyd_bancos:
            fyd_id_banco = f"banco|{fyd_banco}|"
            self.fyd_navegador.insert("", "end", iid=fyd_id_banco, text=f"▸ Banco: {fyd_banco}", open=True)
            fyd_tabelas = self.fyd_executar(f"TABELAS_LISTAR {fyd_banco}", fyd_mostrar_erro=False) or []
            for fyd_linha in fyd_tabelas:
                if fyd_linha.startswith("TABELA "):
                    fyd_partes = fyd_linha.split(" ", 2)
                    fyd_extra = ""
                    if len(fyd_partes) > 2:
                        fyd_campos = dict(fyd_p.split("=", 1) for fyd_p in fyd_partes[2].split(" ")
                                          if "=" in fyd_p)
                        if "registros" in fyd_campos:
                            fyd_extra = f" ({fyd_campos['registros']}/{fyd_campos.get('capacidade', '?')})"
                    self.fyd_navegador.insert(fyd_id_banco, "end",
                                              iid=f"tabela|{fyd_banco}|{fyd_partes[1]}",
                                              text=f"Tabela: {fyd_partes[1]}{fyd_extra}")
            fyd_views = self.fyd_executar(f"VIEWS_LISTAR {fyd_banco}", fyd_mostrar_erro=False) or []
            for fyd_linha in fyd_views:
                if fyd_linha.startswith("VIEW "):
                    fyd_partes = fyd_linha.split(" ")
                    self.fyd_navegador.insert(fyd_id_banco, "end",
                                              iid=f"view|{fyd_banco}|{fyd_partes[1]}",
                                              text=f"View: {fyd_partes[1]}")
        self.fyd_navegador.insert("", "end", iid="auditoria||", text="Auditoria")
        self.fyd_navegador.insert("", "end", iid="cve||", text="Controle de CVE")
        self.fyd_navegador.insert("", "end", iid="usuarios||", text="Usuários do sistema")
        if fyd_bancos and not self.fyd_banco_atual:
            self.fyd_abrir_banco("fydelistech" if "fydelistech" in fyd_bancos else fyd_bancos[0])

    def _fyd_selecionar_navegador(self):
        fyd_sel = self.fyd_navegador.selection()
        if not fyd_sel:
            return
        fyd_tipo, fyd_banco, fyd_nome = (fyd_sel[0].split("|") + ["", "", ""])[:3]
        if fyd_tipo == "banco":
            self.fyd_abrir_banco(fyd_banco)
        elif fyd_tipo == "tabela":
            self.fyd_abrir_tabela(fyd_banco, fyd_nome)
        elif fyd_tipo == "view":
            self.fyd_abrir_view(fyd_banco, fyd_nome)
        elif fyd_tipo == "auditoria":
            self.fyd_abas.select(2)
            self.fyd_atualizar_auditoria()
        elif fyd_tipo == "cve":
            self.fyd_abas.select(3)
            self.fyd_atualizar_cves()
        elif fyd_tipo == "usuarios":
            self.fyd_abas.select(4)
            self.fyd_atualizar_usuarios()

    def fyd_abrir_banco(self, fyd_banco):
        fyd_resposta = self.fyd_executar(f"BANCO_ABRIR {fyd_banco}")
        if fyd_resposta and fyd_resposta[-1].startswith("OK"):
            self.fyd_banco_atual = fyd_banco
            self.fyd_tabela_atual = self.fyd_view_atual = ""
            self.fyd_titulo_dados.configure(text=f"Banco aberto: {fyd_banco}")
            self.fyd_subtitulo_dados.configure(
                text="Crie uma tabela com + Tabela ou clique numa tabela/view do navegador.")
            fyd_cap = self.fyd_executar(f"CAPACIDADE {fyd_banco}", fyd_mostrar_erro=False)
            if fyd_cap:
                self._fyd_mostrar_capacidade(fyd_cap[-1])
            self.fyd_abas.select(0)

    def fyd_abrir_tabela(self, fyd_banco, fyd_tabela):
        self.fyd_banco_atual = fyd_banco
        self.fyd_tabela_atual = fyd_tabela
        self.fyd_view_atual = ""
        self.fyd_executar(f"BANCO_ABRIR {fyd_banco}", fyd_mostrar_erro=False)
        self.fyd_listar_atual()
        self.fyd_abas.select(0)

    def fyd_abrir_view(self, fyd_banco, fyd_view):
        self.fyd_banco_atual = fyd_banco
        self.fyd_view_atual = fyd_view
        self.fyd_tabela_atual = ""
        self.fyd_executar(f"BANCO_ABRIR {fyd_banco}", fyd_mostrar_erro=False)
        fyd_resposta = self.fyd_executar(f"VIEW_ABRIR {fyd_banco} {fyd_view}")
        if fyd_resposta:
            self._fyd_preencher_grade(self.fyd_grade, fyd_resposta)
            self.fyd_titulo_dados.configure(text=f"View: {fyd_banco}.{fyd_view}")
            self.fyd_subtitulo_dados.configure(text="View é consulta salva: mostra dados da tabela de origem.")
            self._fyd_montar_formulario_inserir([])
        self.fyd_abas.select(0)

    def fyd_listar_atual(self):
        if self.fyd_view_atual:
            self.fyd_abrir_view(self.fyd_banco_atual, self.fyd_view_atual)
            return
        if not self.fyd_banco_atual or not self.fyd_tabela_atual:
            messagebox.showinfo("FYDB Workbench", "Selecione uma tabela no navegador primeiro.")
            return
        fyd_resposta = self.fyd_executar(f"REGISTRO_LISTAR {self.fyd_banco_atual} {self.fyd_tabela_atual}")
        if fyd_resposta:
            self._fyd_preencher_grade(self.fyd_grade, fyd_resposta)
            self.fyd_titulo_dados.configure(text=f"Tabela: {self.fyd_banco_atual}.{self.fyd_tabela_atual}")
            fyd_spec = ", ".join(f"{fyd_c['nome']} {fyd_c['tipo']}{' PK' if fyd_c['pk'] else ''}"
                                 for fyd_c in self.fyd_colunas_atuais)
            self.fyd_subtitulo_dados.configure(text=f"Colunas: {fyd_spec}")
            for fyd_linha in fyd_resposta:
                if fyd_linha.startswith("CAPACIDADE "):
                    self._fyd_mostrar_capacidade(fyd_linha)
            self._fyd_montar_formulario_inserir(self.fyd_colunas_atuais)

    def _fyd_preencher_grade(self, fyd_grade, fyd_resposta):
        fyd_spec = ""
        fyd_linhas = []
        for fyd_linha in fyd_resposta:
            if fyd_linha.startswith("COLUNAS "):
                fyd_spec = fyd_linha.split(" ", 1)[1]
            elif fyd_linha.startswith("REG "):
                fyd_partes = fyd_linha.split(" ", 2)
                fyd_linhas.append((fyd_partes[1], fyd_partes[2] if len(fyd_partes) > 2 else ""))
        if fyd_spec:
            self.fyd_colunas_atuais = fyd_parse_colunas(fyd_spec)
            fyd_cols = ["indice"] + [fyd_c["nome"] for fyd_c in self.fyd_colunas_atuais]
            fyd_grade.configure(columns=fyd_cols)
            fyd_grade.heading("indice", text="Índice")
            fyd_grade.column("indice", width=80, anchor="center")
            for fyd_c in self.fyd_colunas_atuais:
                fyd_grade.heading(fyd_c["nome"],
                                  text=f"{fyd_c['nome']} ({fyd_c['tipo']}{' PK' if fyd_c['pk'] else ''})")
                fyd_grade.column(fyd_c["nome"], width=180)
        else:
            fyd_grade.configure(columns=("resposta",))
            fyd_grade.heading("resposta", text="Resposta")
            fyd_grade.column("resposta", width=760)
        for fyd_item in fyd_grade.get_children():
            fyd_grade.delete(fyd_item)
        for fyd_indice, fyd_linha_cod in fyd_linhas:
            fyd_valores = []
            for fyd_v in fyd_linha_cod.split("|"):
                fyd_dec = fyd_decodificar(fyd_v)
                if fyd_dec.startswith("@blob:"):
                    fyd_pedacos = fyd_dec.split(":")
                    fyd_dec = f"anexo ({fyd_pedacos[2]} bytes)" if len(fyd_pedacos) > 2 else "anexo"
                elif len(fyd_dec) > 140:
                    fyd_dec = fyd_dec[:140] + "…"
                fyd_valores.append(fyd_dec)
            fyd_grade.insert("", "end", values=tuple([fyd_indice] + fyd_valores))
        if not fyd_spec:
            for fyd_linha in fyd_resposta:
                fyd_grade.insert("", "end", values=(fyd_linha,))

    def _fyd_montar_formulario_inserir(self, fyd_colunas):
        for fyd_widget in self.fyd_frame_inserir.winfo_children():
            fyd_widget.destroy()
        self.fyd_campos_inserir = {}
        if not fyd_colunas:
            self._fyd_rotulo(self.fyd_frame_inserir, "Abra uma tabela para inserir registros.",
                             10, FYD_MUTED).pack(anchor="w")
            return
        for fyd_c in fyd_colunas:
            fyd_caixa = tk.Frame(self.fyd_frame_inserir, bg=FYD_FUNDO)
            fyd_caixa.pack(side="left", padx=(0, 10), pady=4)
            self._fyd_rotulo(fyd_caixa, f"{fyd_c['nome']} ({fyd_c['tipo']})", 9, FYD_MUTED).pack(anchor="w")
            fyd_entrada = self._fyd_entrada(fyd_caixa, "", 20)
            fyd_entrada.pack(ipady=6)
            self.fyd_campos_inserir[fyd_c["nome"]] = fyd_entrada

    def fyd_inserir_registro(self):
        if not self.fyd_tabela_atual:
            messagebox.showinfo("FYDB Workbench", "Abra uma tabela primeiro.")
            return
        fyd_valores = [self.fyd_campos_inserir[fyd_c["nome"]].get().strip()
                       for fyd_c in self.fyd_colunas_atuais]
        fyd_linha = "|".join(fyd_codificar(fyd_v) for fyd_v in fyd_valores)
        fyd_resposta = self.fyd_executar(
            f"REGISTRO_INSERIR {self.fyd_banco_atual} {self.fyd_tabela_atual} {fyd_linha}")
        if fyd_resposta and fyd_resposta[-1].startswith("OK"):
            for fyd_entrada in self.fyd_campos_inserir.values():
                fyd_entrada.delete(0, "end")
            self.fyd_listar_atual()

    def fyd_buscar_registros(self):
        if not self.fyd_tabela_atual:
            messagebox.showinfo("FYDB Workbench", "Abra uma tabela primeiro.")
            return
        fyd_termo = self.fyd_entrada_busca.get().strip()
        if not fyd_termo:
            self.fyd_listar_atual()
            return
        fyd_resposta = self.fyd_executar(
            f"REGISTRO_BUSCAR {self.fyd_banco_atual} {self.fyd_tabela_atual} {fyd_codificar(fyd_termo)}")
        if fyd_resposta:
            self._fyd_preencher_grade(self.fyd_grade, fyd_resposta)

    def fyd_remover_registro(self):
        if not self.fyd_tabela_atual:
            messagebox.showinfo("FYDB Workbench", "Abra uma tabela primeiro.")
            return
        fyd_sel = self.fyd_grade.selection()
        if not fyd_sel:
            messagebox.showinfo("FYDB Workbench", "Selecione um registro na grade primeiro.")
            return
        fyd_indice = self.fyd_grade.item(fyd_sel[0], "values")[0]
        if not messagebox.askyesno("FYDB Workbench", f"Remover o registro {fyd_indice}?"):
            return
        fyd_resposta = self.fyd_executar(
            f"REGISTRO_REMOVER {self.fyd_banco_atual} {self.fyd_tabela_atual} {fyd_indice}")
        if fyd_resposta and fyd_resposta[-1].startswith("OK"):
            self.fyd_listar_atual()

    def _fyd_dialogo(self, fyd_titulo, fyd_larg=560, fyd_alt=420):
        fyd_janela = tk.Toplevel(self)
        fyd_janela.title(fyd_titulo)
        fyd_janela.configure(bg=FYD_FUNDO)
        fyd_janela.geometry(f"{fyd_larg}x{fyd_alt}")
        fyd_janela.transient(self)
        fyd_janela.grab_set()
        self._fyd_rotulo(fyd_janela, fyd_titulo, 17, FYD_TEXTO, True).pack(
            anchor="w", padx=20, pady=(18, 10))
        return fyd_janela

    def fyd_dialogo_banco(self):
        fyd_janela = self._fyd_dialogo("Criar banco", 520, 300)
        self._fyd_rotulo(fyd_janela, "Nome do banco (minúsculas, números, _ ou -)",
                         11, FYD_MUTED).pack(anchor="w", padx=20)
        fyd_entrada = self._fyd_entrada(fyd_janela, "loja")
        fyd_entrada.pack(fill="x", padx=20, pady=8, ipady=8)
        fyd_entrada.focus_set()

        def fyd_criar():
            fyd_nome = fyd_entrada.get().strip()
            fyd_resposta = self.fyd_executar(f"BANCO_CRIAR {fyd_nome}")
            if fyd_resposta and fyd_resposta[-1].startswith("OK"):
                self.fyd_banco_atual = fyd_nome
                fyd_janela.destroy()
                self.fyd_atualizar_navegador()
                self.fyd_abrir_banco(fyd_nome)
        self._fyd_botao(fyd_janela, "Criar banco", fyd_criar).pack(anchor="e", padx=20, pady=12)
        fyd_entrada.bind("<Return>", lambda _e: fyd_criar())

    def fyd_dialogo_tabela(self):
        if not self.fyd_banco_atual:
            messagebox.showinfo("FYDB Workbench", "Abra um banco primeiro.")
            return
        fyd_janela = self._fyd_dialogo(f"Criar tabela em {self.fyd_banco_atual}", 680, 560)
        self._fyd_rotulo(fyd_janela, "Nome da tabela", 11, FYD_MUTED).pack(anchor="w", padx=20)
        fyd_nome = self._fyd_entrada(fyd_janela, "clientes")
        fyd_nome.pack(fill="x", padx=20, pady=(4, 12), ipady=8)
        self._fyd_rotulo(fyd_janela, "Colunas: nome, tipo e chave primária (PK)",
                         11, FYD_MUTED, True).pack(anchor="w", padx=20)
        fyd_frame_colunas = tk.Frame(fyd_janela, bg=FYD_FUNDO)
        fyd_frame_colunas.pack(fill="both", expand=True, padx=20, pady=8)
        fyd_linhas = []

        def fyd_adicionar_coluna(fyd_nome_col="", fyd_tipo="texto", fyd_pk=False):
            fyd_linha = tk.Frame(fyd_frame_colunas, bg=FYD_FUNDO)
            fyd_linha.pack(fill="x", pady=4)
            fyd_entrada_nome = self._fyd_entrada(fyd_linha, fyd_nome_col, 24)
            fyd_entrada_nome.pack(side="left", ipady=6, padx=(0, 8))
            fyd_combo = ttk.Combobox(fyd_linha, values=FYD_TIPOS, state="readonly", width=14)
            fyd_combo.set(fyd_tipo)
            fyd_combo.pack(side="left", padx=(0, 8))
            fyd_var_pk = tk.BooleanVar(value=fyd_pk)
            tk.Checkbutton(fyd_linha, text="PK", variable=fyd_var_pk, bg=FYD_FUNDO,
                           fg=FYD_TEXTO, selectcolor=FYD_PAINEL2,
                           activebackground=FYD_FUNDO).pack(side="left")
            fyd_linhas.append((fyd_entrada_nome, fyd_combo, fyd_var_pk))

        fyd_adicionar_coluna("id", "inteiro", True)
        fyd_adicionar_coluna("nome", "texto", False)
        fyd_adicionar_coluna("cidade", "texto", False)
        self._fyd_botao(fyd_janela, "+ Adicionar coluna",
                        lambda: fyd_adicionar_coluna(), FYD_PAINEL2).pack(anchor="w", padx=20)
        self._fyd_rotulo(fyd_janela, "Tamanho da tabela (o arquivo só cresce conforme usa)",
                         11, FYD_MUTED, True).pack(anchor="w", padx=20, pady=(12, 4))
        fyd_combo_capacidade = ttk.Combobox(
            fyd_janela, state="readonly",
            values=("Pequena — até 10 mil registros", "Média — até 100 mil registros",
                    "Grande — até 1 milhão de registros"))
        fyd_combo_capacidade.set("Grande — até 1 milhão de registros")
        fyd_combo_capacidade.pack(fill="x", padx=20)

        def fyd_criar():
            fyd_specs = []
            for fyd_entrada_nome, fyd_combo, fyd_var_pk in fyd_linhas:
                fyd_col = fyd_entrada_nome.get().strip()
                if fyd_col:
                    fyd_specs.append(f"{fyd_col}:{fyd_combo.get()}" + (":pk" if fyd_var_pk.get() else ""))
            if not fyd_specs:
                messagebox.showinfo("FYDB Workbench", "Informe pelo menos uma coluna.")
                return
            fyd_tabela = fyd_nome.get().strip()
            fyd_capacidade = {"Pequena": 10000, "Média": 100000}.get(
                fyd_combo_capacidade.get().split(" ")[0], 1000000)
            fyd_resposta = self.fyd_executar(
                f"TABELA_CRIAR {self.fyd_banco_atual} {fyd_tabela} {','.join(fyd_specs)} {fyd_capacidade}")
            if fyd_resposta and fyd_resposta[-1].startswith("OK"):
                fyd_janela.destroy()
                self.fyd_atualizar_navegador()
                self.fyd_abrir_tabela(self.fyd_banco_atual, fyd_tabela)
        self._fyd_botao(fyd_janela, "Criar tabela", fyd_criar).pack(anchor="e", padx=20, pady=14)

    def fyd_dialogo_view(self):
        if not self.fyd_banco_atual:
            messagebox.showinfo("FYDB Workbench", "Abra um banco primeiro.")
            return
        fyd_resposta = self.fyd_executar(f"TABELAS_LISTAR {self.fyd_banco_atual}",
                                         fyd_mostrar_erro=False) or []
        fyd_tabelas = [fyd_l.split()[1] for fyd_l in fyd_resposta if fyd_l.startswith("TABELA ")]
        if not fyd_tabelas:
            messagebox.showinfo("FYDB Workbench", "Crie uma tabela antes da view.")
            return
        fyd_janela = self._fyd_dialogo(f"Criar view em {self.fyd_banco_atual}", 620, 520)
        self._fyd_rotulo(fyd_janela, "Nome da view", 11, FYD_MUTED).pack(anchor="w", padx=20)
        fyd_nome = self._fyd_entrada(fyd_janela, "clientes_salvador")
        fyd_nome.pack(fill="x", padx=20, pady=(4, 10), ipady=8)
        self._fyd_rotulo(fyd_janela, "Tabela de origem", 11, FYD_MUTED).pack(anchor="w", padx=20)
        fyd_combo_tabela = ttk.Combobox(fyd_janela, values=fyd_tabelas, state="readonly")
        fyd_combo_tabela.set(self.fyd_tabela_atual or fyd_tabelas[0])
        fyd_combo_tabela.pack(fill="x", padx=20, pady=(4, 10))
        self._fyd_rotulo(fyd_janela, "Filtro: campo", 11, FYD_MUTED).pack(anchor="w", padx=20)
        fyd_campo = self._fyd_entrada(fyd_janela, "cidade")
        fyd_campo.pack(fill="x", padx=20, pady=(4, 10), ipady=8)
        self._fyd_rotulo(fyd_janela, "Filtro: valor igual a (vazio = todos)", 11, FYD_MUTED).pack(anchor="w", padx=20)
        fyd_valor = self._fyd_entrada(fyd_janela, "Salvador")
        fyd_valor.pack(fill="x", padx=20, pady=(4, 10), ipady=8)

        def fyd_criar():
            fyd_filtro = "TODOS"
            if fyd_campo.get().strip() and fyd_valor.get().strip():
                fyd_filtro = f"{fyd_campo.get().strip()}={fyd_codificar(fyd_valor.get().strip())}"
            fyd_view = fyd_nome.get().strip()
            fyd_resp = self.fyd_executar(
                f"VIEW_CRIAR {self.fyd_banco_atual} {fyd_view} {fyd_combo_tabela.get()} {fyd_filtro}")
            if fyd_resp and fyd_resp[-1].startswith("OK"):
                fyd_janela.destroy()
                self.fyd_atualizar_navegador()
                self.fyd_abrir_view(self.fyd_banco_atual, fyd_view)
        self._fyd_botao(fyd_janela, "Criar view", fyd_criar).pack(anchor="e", padx=20, pady=12)

    def fyd_executar_consulta(self):
        fyd_texto = self.fyd_editor_consulta.get("1.0", "end").strip()
        if not fyd_texto:
            messagebox.showinfo("FYDB Workbench", "Digite uma consulta primeiro.")
            return
        if fyd_texto not in self.fyd_historico_consultas:
            self.fyd_historico_consultas.insert(0, fyd_texto)
            self.fyd_lista_historico.insert(0, fyd_texto)
        fyd_resposta = self.fyd_executar(f"CONSULTA {fyd_texto}")
        if fyd_resposta:
            self._fyd_preencher_grade(self.fyd_grade_consulta, fyd_resposta)
            self.fyd_atualizar_navegador()

    def _fyd_reutilizar_consulta(self):
        fyd_sel = self.fyd_lista_historico.curselection()
        if fyd_sel:
            self.fyd_editor_consulta.delete("1.0", "end")
            self.fyd_editor_consulta.insert("1.0", self.fyd_lista_historico.get(fyd_sel[0]))

    def fyd_atualizar_auditoria(self):
        if not self.fyd_conectado:
            return
        fyd_resposta = self.fyd_executar("AUDITORIA 100", fyd_mostrar_erro=False)
        if not fyd_resposta:
            return
        for fyd_item in self.fyd_grade_auditoria.get_children():
            self.fyd_grade_auditoria.delete(fyd_item)
        for fyd_linha in fyd_resposta:
            if fyd_linha.startswith("REG "):
                fyd_partes = fyd_linha.split(" ", 2)
                fyd_texto = fyd_partes[2] if len(fyd_partes) > 2 else ""
                fyd_campos = {}
                fyd_pedacos = fyd_texto.split("|")
                fyd_campos["quando"] = fyd_pedacos[0] if fyd_pedacos else ""
                for fyd_pedaco in fyd_pedacos[1:]:
                    if "=" in fyd_pedaco:
                        fyd_chave, fyd_valor = fyd_pedaco.split("=", 1)
                        fyd_campos[fyd_chave] = fyd_valor
                self.fyd_grade_auditoria.insert("", "end", values=(
                    fyd_campos.get("quando", ""), fyd_campos.get("uid", ""),
                    fyd_campos.get("op", ""), fyd_campos.get("indice", ""),
                    fyd_campos.get("resultado", "")))

    def fyd_atualizar_cves(self):
        if not self.fyd_conectado:
            return
        fyd_resposta = self.fyd_executar("CVE_LISTAR", fyd_mostrar_erro=False)
        if not fyd_resposta:
            return
        for fyd_item in self.fyd_grade_cve.get_children():
            self.fyd_grade_cve.delete(fyd_item)
        for fyd_linha in fyd_resposta:
            if fyd_linha.startswith("REG "):
                fyd_partes = fyd_linha.split(" ", 2)
                fyd_texto = fyd_partes[2] if len(fyd_partes) > 2 else ""
                fyd_valores = (fyd_texto.split("|") + [""] * 6)[:6]
                self.fyd_grade_cve.insert("", "end", values=tuple(fyd_valores))

    def fyd_cve_inserir(self):
        fyd_valores = [self.fyd_campos_cve[fyd_c].get().strip()
                       for fyd_c in ("id", "severidade", "cvss", "produto", "status", "data")]
        if not fyd_valores[0]:
            messagebox.showinfo("FYDB Workbench", "Informe o id da CVE primeiro.")
            return
        if self.fyd_executar("CVE_INSERIR " + "|".join(fyd_valores)):
            self.fyd_atualizar_cves()

    def fyd_cve_buscar(self):
        fyd_id = self.fyd_campos_cve["id"].get().strip()
        if not fyd_id:
            messagebox.showinfo("FYDB Workbench", "Informe o id da CVE para buscar.")
            return
        self.fyd_executar(f"CVE_BUSCAR {fyd_id}")
        self.fyd_atualizar_cves()


def fyd_tirar_captura(fyd_app, fyd_caminho):
    fyd_app.update_idletasks()
    fyd_app.update()
    try:
        from PIL import ImageGrab
        fyd_x = fyd_app.winfo_rootx()
        fyd_y = fyd_app.winfo_rooty()
        fyd_img = ImageGrab.grab(bbox=(fyd_x, fyd_y,
                                       fyd_x + fyd_app.winfo_width(),
                                       fyd_y + fyd_app.winfo_height()))
        fyd_img.save(fyd_caminho)
        print(f"captura salva em {fyd_caminho}")
    except Exception as fyd_erro:  # noqa: BLE001
        print(f"captura falhou: {fyd_erro}")
    fyd_app.destroy()


def fyd_main():
    fyd_args = sys.argv[1:]
    fyd_captura_conexao = None
    fyd_captura_workspace = None
    for fyd_flag in ("--captura-conexao", "--captura-workbench", "--captura"):
        if fyd_flag in fyd_args:
            fyd_pos = fyd_args.index(fyd_flag)
            if fyd_flag == "--captura-conexao":
                fyd_captura_conexao = fyd_args[fyd_pos + 1]
            else:
                fyd_captura_workspace = fyd_args[fyd_pos + 1]
            fyd_args = fyd_args[:fyd_pos] + fyd_args[fyd_pos + 2:]
    fyd_host = fyd_args[0] if len(fyd_args) > 0 else "127.0.0.1"
    fyd_porta = int(fyd_args[1]) if len(fyd_args) > 1 else 48291
    fyd_app = FydWorkbench(fyd_host, fyd_porta)
    if fyd_captura_conexao:
        fyd_app.after(1800, lambda: fyd_tirar_captura(fyd_app, fyd_captura_conexao))
    elif fyd_captura_workspace:
        def fyd_capturar_workspace():
            if fyd_app.fyd_conectar():
                for fyd_id in fyd_app.fyd_navegador.get_children():
                    for fyd_filho in fyd_app.fyd_navegador.get_children(fyd_id):
                        if fyd_filho.startswith("tabela|") and not fyd_filho.startswith("tabela|principal|"):
                            fyd_app.fyd_navegador.selection_set(fyd_filho)
                            fyd_app._fyd_selecionar_navegador()
                            fyd_tirar_captura(fyd_app, fyd_captura_workspace)
                            return
            fyd_tirar_captura(fyd_app, fyd_captura_workspace)
        fyd_app.after(1800, fyd_capturar_workspace)
    fyd_app.mainloop()


if __name__ == "__main__":
    fyd_main()
