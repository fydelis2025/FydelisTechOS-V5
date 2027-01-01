# Auditoria da Neuralese v2 recebida

Arquivo auditado: `neuralese_v2.7z`, enviado por Adiel em 2026-12-31.

## Inventário

- Interpretador em C11: `src/main.c`, `nrl_parser.c`, `nrl_runtime.c`, `nrl_algebra.c`, `nrl_json_bridge.c` e `fyd_jparse.c`.
- Cabeçalhos: `include/neuralese.h` e `include/fyd_jparse.h`.
- `hello.nrl`, `examples/parser_sem_malloc.nrl`, `SPEC.md`, `Makefile` e binário `nrl` já compilado.
- O binário recebido não foi executado sem inspeção; a prova foi feita compilando o código-fonte.

## O que já funcionava

- `hello.nrl --trace --mock` registrava o canal, criava vetores, aplicava foco, empacotava NRL1, trocava IA_A -> IA_B com alinhamento 0.9931 e validava JSON.
- O exemplo do parser sem malloc também rodava com álgebra vetorial completa.
- Protocolo NRL1 textual: `NRL1|M:..|D:8|W:..|V:..|INTENT:..`.

## O que quebrava ou enganava

1. **Nome do frame de resposta era apagado.** A troca copiava o frame de entrada sobre o de saída, inclusive o nome. Com isso `decode(sinal, resp)` não achava `resp`, caía no texto original e mostrava alinhamento 1.0000. Corrigido na 2.1: o retorno mostra a resposta e 0.9931.
2. **Erros sem linha.** Sintaxe e execução diziam o problema, mas não onde. Agora mostram linha e sugestão em português.
3. **Campo desconhecido no `wire`** virava erro genérico. Agora lista os campos aceitos.
4. **Protocolo, modo e tamanho de vetor** não eram validados direito; lista maior que 8 era cortada em silêncio. Agora é erro claro.
5. **Chamada externa insegura.** Se existisse chave de API no ambiente, o runtime montava comando de shell com a chave e arquivos temporários previsíveis. Removido: a troca desta versão é local, sem chave, sem shell e sem rede.
6. **Decodificação do frame fraca.** Só procurava `|V:` e lia hex sem validar tamanho. Agora valida protocolo, modo, dimensão, pesos, vetor e `INTENT:`.
7. **Limites sem explicação** podiam virar retorno seco. Agora têm mensagem e sugestão.

## Limites que continuam verdadeiros

- `embed` ainda é projeção local determinística, não compreensão semântica.
- `send_recv` local sintetiza resposta; não é conversa real com modelo externo.
- `INTENT:` vai legível no frame.
- Ainda não há funções do usuário, tipos além de wire/vec/frame, pacotes ou depurador visual.

## Fase 3.0 — comandos

A 3.0 manteve `hello.nrl` e exemplos antigos com o mesmo alinhamento e acrescentou parser de expressões/blocos, tipos, `se`/`senao`, `repita`, `enquanto`, funções com escopo, módulos `.nrl` seguros, memória local, biblioteca padrão mínima e trace HTML local. Continuam verdadeiros os limites: vetor de 8 dimensões, `embed` determinístico local, `send_recv` local sem rede/chave/shell, `INTENT:` legível e fydb ainda não integrado.
