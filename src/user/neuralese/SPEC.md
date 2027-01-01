# Especificação — Neuralese 3.0 (`.nrl`)

Autoria: Adiel Santos Fontes. Versão de estudo e prova; lançamento nativo planejado com FydelisTechOS V5, previsto para maio/junho de 2027 sem garantia de data.

## Conceito

Neuralese é uma linguagem nativa brasileira em vetores para IAs comunicarem. O programa declara canal, transforma intenção em vetor, aplica foco/álgebra, empacota frame `NRL1`, troca entre inteligências e mede alinhamento.

## Núcleo vetorial

- `wire`/`canal`: protocolo `NRL1`, modo `0x01`–`0x04`, pesos.
- `embed("texto")`: projeção local determinística para vetor de 8 dimensões.
- `vec([...])`/`vetor([...])`: vetor explícito.
- `hadamard(a, b)`: foco posição por posição.
- `a + b`, `a - b`, `k * a`: álgebra vetorial.
- `pack(canal, sinal, foco)`: frame `NRL1|M:..|D:8|W:..|V:..|INTENT:..`.
- `send_recv(IA_A -> IA_B, quadro)`: troca local determinística, sem rede, chave ou shell.
- `return decode(sinal, resp)`: vetor final, alinhamento, entrega e JSON validado por `fyd_jparse`.

## Comandos 3.0

- Tipos `texto`, `numero`, `booleano`, `vetor`, `canal`, `frame`, `resposta`, com erro ao misturar.
- `mostrar`, `se`/`senao`, `repita`, `enquanto`.
- `funcao` com parâmetros, `retornar`, escopo local e limite de chamadas.
- `importar "modulo.nrl"` com caminho seguro, importação única e detecção de círculo.
- Memória local `guardar_memoria`/`lembrar_memoria` em arquivo simples do projeto.
- Biblioteca padrão mínima de texto, matemática, tempo e arquivo seguro.
- Trace legível e `--trace-html` local.

## Limites

Vetor de 8 dimensões, `embed` determinístico local, `send_recv` local, `INTENT:` legível, memória em arquivo simples e módulos locais sem gerenciador de pacotes. fydb, NRL2, vetor maior e serviço nativo da V5 são próximos níveis, não recursos prontos desta versão.
