#!/usr/bin/env python3
"""Testes da Neuralese 3.0. Autoria do projeto: Adiel Santos Fontes."""
import json
import shutil
import subprocess
import tempfile
from pathlib import Path

fyd_raiz = Path(__file__).resolve().parents[1]
fyd_nrl = fyd_raiz / "nrl"


def fyd_rodar(*fyd_args, fyd_cwd=None):
    return subprocess.run(
        [str(fyd_nrl), *fyd_args], cwd=fyd_cwd or fyd_raiz, text=True,
        stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=10,
    )


def fyd_rodar_texto(fyd_codigo, fyd_arquivos=None):
    with tempfile.TemporaryDirectory() as fyd_tmp:
        fyd_pasta = Path(fyd_tmp)
        (fyd_pasta / "programa.nrl").write_text(fyd_codigo, encoding="utf-8")
        for fyd_nome, fyd_conteudo in (fyd_arquivos or {}).items():
            fyd_destino = fyd_pasta / fyd_nome
            fyd_destino.parent.mkdir(parents=True, exist_ok=True)
            fyd_destino.write_text(fyd_conteudo, encoding="utf-8")
        fyd_r = fyd_rodar("run", "programa.nrl", "--trace", "--mock", fyd_cwd=fyd_pasta)
        fyd_r.fyd_arquivos_gerados = {
            str(fyd_p.relative_to(fyd_pasta)): fyd_p.read_text(encoding="utf-8", errors="ignore")
            for fyd_p in fyd_pasta.rglob("*") if fyd_p.is_file()
        }
        return fyd_r


def fyd_json_final(fyd_saida):
    fyd_linhas = [linha for linha in fyd_saida.splitlines() if linha.startswith("{")]
    assert fyd_linhas, fyd_saida
    return json.loads(fyd_linhas[-1])


def test_versao_e_hello_trace():
    fyd_v = fyd_rodar("--version")
    assert fyd_v.returncode == 0 and "Neuralese 3.0" in fyd_v.stdout
    fyd_r = fyd_rodar("run", "hello.nrl", "--trace", "--mock")
    assert fyd_r.returncode == 0, fyd_r.stderr
    assert "[WIRE] Canal 'canal_hello'" in fyd_r.stdout
    assert "NRL1|M:01|D:8|" in fyd_r.stdout
    assert "IA_A -> IA_B | Alinhamento: 0.9931" in fyd_r.stdout
    fyd_json = fyd_json_final(fyd_r.stdout)
    assert fyd_json["linguagem"] == "Neuralese"
    assert fyd_json["protocolo"] == "NRL1"
    assert abs(fyd_json["alinhamento_vetorial"] - 0.9931) < 0.0001
    assert "Hello, World!" in fyd_json["resultado"]


def test_exemplos_antigos_continuam():
    for fyd_nome in [
        "conversa_duas_ias.nrl", "foco_mascara.nrl", "fydb_contexto_conceitual.nrl",
        "fydelistechos_conceitual.nrl", "memoria_contexto.nrl", "parser_sem_malloc.nrl",
    ]:
        fyd_r = fyd_rodar("run", f"examples/{fyd_nome}", "--trace", "--mock")
        assert fyd_r.returncode == 0, (fyd_nome, fyd_r.stderr, fyd_r.stdout)
        assert fyd_json_final(fyd_r.stdout)["protocolo"] == "NRL1"


def test_exemplos_novos_rodam():
    fyd_esperado = {
        "decisao.nrl": "Alinhamento bom para Adiel",
        "repeticao.nrl": "volta 3 total 6",
        "funcao.nrl": "42",
        "memoria_local.nrl": "Projeto lembrado: FydelisTechOS",
        "usar_modulo.nrl": "Ola, Adiel!",
        "conversa_com_comandos.nrl": "Conversa alinhada",
        "biblioteca_padrao.nrl": "ADIEL tem 5 letras",
    }
    with tempfile.TemporaryDirectory() as fyd_tmp:
        fyd_pasta = Path(fyd_tmp)
        shutil.copytree(fyd_raiz / "examples", fyd_pasta / "examples")
        for fyd_nome, fyd_trecho in fyd_esperado.items():
            fyd_r = fyd_rodar("run", f"examples/{fyd_nome}", "--trace", "--mock", fyd_cwd=fyd_pasta)
            assert fyd_r.returncode == 0, (fyd_nome, fyd_r.stderr, fyd_r.stdout)
            assert fyd_trecho in fyd_r.stdout, (fyd_nome, fyd_r.stdout)


def test_controle_funcao_e_escopo():
    fyd_r = fyd_rodar_texto(
        'numero valor = 10\n'
        'funcao dobro(numero) { numero valor = numero * 2 retornar valor }\n'
        'se dobro(21) == 42 e nao falso { mostrar "ok" } senao { mostrar "erro" }\n'
        'mostrar valor\n'
        'numero i = 0\n'
        'enquanto i < 2 { i = i + 1 }\n'
        'repita 2 vezes { mostrar i }\n'
    )
    assert fyd_r.returncode == 0, fyd_r.stderr
    assert "[SE]" in fyd_r.stdout and "[FUNCAO]" in fyd_r.stdout
    assert "[ENQUANTO]" in fyd_r.stdout and "[REPITA]" in fyd_r.stdout
    assert "\nok\n" in fyd_r.stdout and "\n10\n" in fyd_r.stdout


def test_tipos_e_biblioteca_padrao():
    fyd_r = fyd_rodar_texto(
        'texto nome = maiusculas("adiel")\n'
        'numero total = raiz(81) + potencia(2, 3)\n'
        'booleano achou = contem("FydelisTechOS", "Tech")\n'
        'mostrar juntar(nome, " ", total, " ", achou, " ", tipo(nome))\n'
        'mostrar tamanho(nome)\n'
        'mostrar hoje()\n'
    )
    assert fyd_r.returncode == 0, fyd_r.stderr
    assert "ADIEL 17 verdadeiro texto" in fyd_r.stdout
    assert "\n5\n" in fyd_r.stdout


def test_memoria_e_arquivo_seguro():
    fyd_r = fyd_rodar_texto(
        'guardar_memoria("projeto", "FydelisTechOS")\n'
        'mostrar lembrar_memoria("projeto")\n'
        'escrever_arquivo("saida.txt", "ok")\n'
        'mostrar ler_arquivo("saida.txt")\n'
    )
    assert fyd_r.returncode == 0, fyd_r.stderr
    assert "FydelisTechOS" in fyd_r.stdout and "\nok\n" in fyd_r.stdout
    assert ".neuralese-memoria.txt" in fyd_r.fyd_arquivos_gerados
    fyd_ruim = fyd_rodar_texto('mostrar ler_arquivo("../segredo.txt")\n')
    assert fyd_ruim.returncode == 1 and "inseguro" in fyd_ruim.stderr


def test_modulo_e_circulo():
    fyd_r = fyd_rodar_texto(
        'importar "ajuda.nrl"\nmostrar saudar("Adiel")\n',
        {"ajuda.nrl": 'funcao saudar(nome) { retornar juntar("Ola, ", nome) }\n'},
    )
    assert fyd_r.returncode == 0, fyd_r.stderr
    assert "Ola, Adiel" in fyd_r.stdout and "[MODULO]" in fyd_r.stdout
    fyd_circulo = fyd_rodar_texto(
        'importar "a.nrl"\n',
        {"a.nrl": 'importar "b.nrl"\n', "b.nrl": 'importar "a.nrl"\n'},
    )
    assert fyd_circulo.returncode == 1 and "circulo" in fyd_circulo.stderr
    fyd_falta = fyd_rodar_texto('importar "nao_existe.nrl"\n')
    assert fyd_falta.returncode == 1 and "nao encontrado" in fyd_falta.stderr


def test_vetor_foco_e_algebra():
    fyd_r = fyd_rodar_texto(
        'wire c { protocol: "NRL1" mode: 0x04 weights: [1.0, 0.5] }\n'
        'vec a = vec([1.0, 1.0])\n'
        'vec foco = vec([1.0, 0.5])\n'
        'vec sinal = hadamard(a, foco)\n'
        'vec reforco = sinal + 0.5 * a\n'
        'frame q = pack(c, reforco, foco)\n'
        'resposta resp = send_recv(IA_A -> IA_B, q)\n'
        'return decode(reforco, resp)\n'
    )
    assert fyd_r.returncode == 0, fyd_r.stderr
    assert "[ALGEBRA] sinal -> [1.000, 0.500" in fyd_r.stdout
    assert "[PACK] Frame 'q'" in fyd_r.stdout


def test_erros_com_linha_e_sugestao():
    fyd_casos = [
        ('vec msg = embed("oi"\n', "linha 1", 'embed("texto")'),
        ('numero x = "texto"\n', "declarado como numero", "troque o tipo"),
        ('texto nome = "Adiel"\nnumero y = nome - 1\n', "linha 2", "confira os tipos"),
        ('se verdadeiro mostrar "x"\n', "linha 1", "se condicao"),
        ('mostrar nao_existe\n', "linha 1", "declare essa variavel"),
        ('wire c { campo_errado: "NRL1" }\n', "desconhecido", "protocol"),
        ('vec x = vec([1,2,3,4,5,6,7,8,9])\n', "passa de 8", "8 numeros"),
    ]
    for fyd_codigo, fyd_trecho, fyd_sugestao in fyd_casos:
        fyd_r = fyd_rodar_texto(fyd_codigo)
        assert fyd_r.returncode == 1, fyd_codigo
        assert fyd_trecho in fyd_r.stderr, fyd_r.stderr
        assert "Sugestao" in fyd_r.stderr and fyd_sugestao in fyd_r.stderr, fyd_r.stderr


def test_trace_html():
    with tempfile.TemporaryDirectory() as fyd_tmp:
        fyd_pasta = Path(fyd_tmp)
        (fyd_pasta / "programa.nrl").write_text(
            'se 1 < 2 { mostrar "ok" }\n', encoding="utf-8")
        fyd_r = fyd_rodar("run", "programa.nrl", "--trace-html=trace.html", fyd_cwd=fyd_pasta)
        assert fyd_r.returncode == 0, fyd_r.stderr
        fyd_html = (fyd_pasta / "trace.html").read_text(encoding="utf-8")
        assert "Trace Neuralese 3.0" in fyd_html and "[SE]" in fyd_html


def test_opcao_desconhecida():
    fyd_r = fyd_rodar("run", "hello.nrl", "--online")
    assert fyd_r.returncode == 1
    assert "opcao desconhecida" in fyd_r.stderr


if __name__ == "__main__":
    fyd_testes = [v for k, v in sorted(globals().items()) if k.startswith("test_")]
    for fyd_teste in fyd_testes:
        fyd_teste()
        print(f"OK {fyd_teste.__name__}")
    print(f"{len(fyd_testes)} testes da Neuralese 3.0: OK")
