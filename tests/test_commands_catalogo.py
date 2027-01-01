#!/usr/bin/env python3
"""Confere catalogo C x commands.asm: nenhum comando fantasma."""
import pathlib, re, sys
raiz = pathlib.Path(__file__).resolve().parent.parent
asm = (raiz/"src/ui/fydelterm/commands.asm").read_text()
nomes_asm = {}
for m in re.finditer(r"cmd_str_\w+:\s+db '([^']+)'", asm):
    nomes_asm[m.group(1)] = True
registrados = re.findall(r"REGISTRAR_CMD\s+(cmd_str_\w+),", asm)
mapa = dict(re.findall(r"(cmd_str_\w+):\s+db '([^']+)'", asm))
reais = [mapa[x] for x in registrados]
c = (raiz/"src/core/fyd_servicos_v5.c").read_text()
trecho = c[c.index("static const FydComandoInfo fyd_catalogo"):c.index("static const char*fyd_categorias")]
catalogo = re.findall(r'\{"([^"]+)","(sistema|arquivos|rede|seguranca|aplicativos|ajuda)"', trecho)
nomes_cat = [x[0] for x in catalogo]
falhas = 0
def ok(nome, cond):
    global falhas
    print(("OK " if cond else "FALHA ") + nome)
    if not cond: falhas += 1
ok(f"commands.asm registra {len(reais)} comandos", len(reais) == 53)
ok(f"catalogo tem {len(nomes_cat)} comandos", len(nomes_cat) == 53)
ok("catalogo == commands.asm (sem fantasma, sem falta)", sorted(nomes_cat) == sorted(reais))
ok("sem nome duplicado no catalogo", len(set(nomes_cat)) == len(nomes_cat))
for cat in ["sistema","arquivos","rede","seguranca","aplicativos","ajuda"]:
    ok(f"categoria {cat} tem comandos", any(x[1] == cat for x in catalogo))
doc = (raiz/"COMMANDS.md").read_text()
ok("COMMANDS.md cita todos os comandos", all(f"`{n}`" in doc for n in reais))
print(f"RESULTADO catalogo commands: {falhas} FALHA")
sys.exit(1 if falhas else 0)
