# Testes da Neuralese 3.0

Comando:

```bash
./iniciar-neuralese.sh --verificar
```

Saída real na VM de desenvolvimento:

```text
Neuralese 3.0 - linguagem nativa brasileira em vetores para IAs
Neuralese 3.0
OK test_controle_funcao_e_escopo
OK test_erros_com_linha_e_sugestao
OK test_exemplos_antigos_continuam
OK test_exemplos_novos_rodam
OK test_memoria_e_arquivo_seguro
OK test_modulo_e_circulo
OK test_opcao_desconhecida
OK test_tipos_e_biblioteca_padrao
OK test_trace_html
OK test_versao_e_hello_trace
OK test_vetor_foco_e_algebra
11 testes da Neuralese 3.0: OK
```

Hello preservado:

```text
[WIRE-EXCHANGE] IA_A -> IA_B | Alinhamento: 0.9931
Alinhamento Vetorial: 0.9931
{"linguagem":"Neuralese","protocolo":"NRL1","alinhamento_vetorial":0.9931,"resultado":"[IA_A -> IA_B | Proto NRL1] Resposta local sintetizada para 'Hello, World!'."}
```

Cobertura: versão, hello, exemplos antigos, exemplos novos, `se`/`senao`, `repita`, `enquanto`, função/escopo, tipos, biblioteca padrão, memória local, arquivo seguro, módulo, círculo de importação, vetor/foco/álgebra, pack/send_recv/decode, JSON validado, erros com linha/sugestão, trace HTML e opção desconhecida.

Os blocos completos em `neuralese` do README também foram executados e retornaram código 0.
