# JSON no FydelisTechOS (padrão de leitura)

O sistema lê JSON como padrão — o mesmo formato que a Neuralese usa.
Parser leve em C (`src/core/fyd_json.c`, `include/core/fyd_json.h`),
sem executar conteúdo: JSON é dado, nunca comando.

## Exemplo

```json
{"fundo":"/fyd/fundo.png","tema":"fydelis"}
```

É assim que o desktop guarda a imagem de fundo escolhida, em
`/fyd/config/desktop.json`. A lixeira guarda o índice em
`/fyd/lixeira/indice.json` (uma linha JSON por item, com nome e origem).

## No terminal

```
json {"fundo":"/fyd/fundo.png"}
json [1,2,3]
```

JSON quebrado mostra o erro com linha e coluna:

```
JSON invalido na linha 1, coluna 7: esperado ',' ou ']' na lista
```

## Para aplicativos (C)

```c
#include "core/fyd_json.h"

FydJsonErro erro;
if (fyd_json_validar(texto, tamanho, &erro) != 0) {
    /* erro.linha, erro.coluna, erro.msg */
}
char fundo[128];
fyd_json_obter_texto(texto, tamanho, "fundo", fundo, sizeof(fundo), &erro);
long numero;
fyd_json_obter_numero(texto, tamanho, "n", &numero, &erro);
```

Limites honestos: até 32 níveis de profundidade; números inteiros na
leitura por campo (o validador aceita fração/expoente); texto maior que
o destino é erro claro, sem truncar em silêncio.

## Neuralese

Envelope JSON validado no kernel:

```json
{"intent":"proteger o sistema"}
{"proposta":"melhorar o firewall","ia":"minha-ia"}
```

`intent` é lido e registrado; `proposta` entra no canal do fydelisbot
(proposta → teste → auditoria → aprovação do dono → rollback) e nunca
é aplicada sozinha.
