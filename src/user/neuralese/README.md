# Neuralese

**Linguagem nativa brasileira em vetores para IAs comunicarem**, criação de **Adiel Santos Fontes**.

A Neuralese foi pensada para o FydelisTechOS: em vez de IAs trocarem apenas texto solto, elas declaram um canal, transformam intenção em vetor, aplicam foco, empacotam um frame no protocolo `NRL1`, trocam a mensagem e medem o alinhamento da resposta.

> **Estado atual:** Neuralese **3.0**, versão de estudo e prova. O lançamento nativo é planejado com o **FydelisTechOS V5**, previsto para maio/junho de 2027, sem que essa data seja uma garantia. Nada aqui promete integração pronta com modelo externo, fydb ou sistema operacional.

## Testar em um comando

Requisitos: compilador C (`gcc`), `make` e Python 3 apenas para a suíte de testes.

```bash
cd neuralese-v3-comandos
./iniciar-neuralese.sh
```

O script compila se precisar, mostra **Neuralese 3.0**, roda `hello.nrl` com trace local e gera `trace.html`.

Outros usos:

```bash
./iniciar-neuralese.sh --exemplos
./iniciar-neuralese.sh examples/decisao.nrl
./iniciar-neuralese.sh --verificar
./nrl run hello.nrl --trace --mock
./nrl run examples/conversa_com_comandos.nrl --trace --mock --trace-html=trace.html
```

## Primeiro programa: `hello.nrl`

```neuralese
wire canal_hello {
  protocol: "NRL1"
  mode: 0x01
  weights: [1.0, 0.5, 0.25]
}

vec msg = embed("Hello, World!")
vec foco = vec([1.0, 1.0, 0.5])
vec sinal = hadamard(msg, foco)

frame quadro = pack(canal_hello, sinal, foco)
frame resp = send_recv(IA_A -> IA_B, quadro)

return decode(sinal, resp)
```

Saída real resumida:

```text
[WIRE] Canal 'canal_hello' registrado (protocolo=NRL1, mode=0x01)
[WIRE-EXCHANGE] IA_A -> IA_B | Alinhamento: 0.9931
Alinhamento Vetorial: 0.9931
{"linguagem":"Neuralese","protocolo":"NRL1","alinhamento_vetorial":0.9931,"resultado":"[IA_A -> IA_B | Proto NRL1] Resposta local sintetizada para 'Hello, World!'."}
```

## Comandos da linguagem

| Comando | Sintaxe | O que faz | Exemplo curto |
|---|---|---|---|
| Canal | `wire nome { ... }` ou `canal nome { ... }` | Declara canal NRL1 com protocolo, modo e pesos | `canal c { protocolo: "NRL1" modo: 0x01 pesos: [1.0, 0.5] }` |
| Embed | `embed("texto")` | Projeta texto em vetor local determinístico | `vec pedido = embed("Proteger o sistema")` |
| Vetor literal | `vec([...])` ou `vetor([...])` | Cria vetor explícito de até 8 números | `vetor foco = vetor([1.0, 1.0, 0.5])` |
| Foco | `hadamard(a, b)` | Multiplica vetor por vetor, posição por posição | `vec sinal = hadamard(pedido, foco)` |
| Álgebra vetorial | `a + b`, `a - b`, `numero * vetor` | Combina, limpa ou escala vetores | `vec reforco = sinal + 0.30 * pedido` |
| Empacotar | `pack(canal, sinal, foco)` | Cria frame `NRL1` | `frame quadro = pack(c, sinal, foco)` |
| Trocar | `send_recv(IA_A -> IA_B, quadro)` | Faz troca local determinística e devolve resposta | `resposta resp = send_recv(IA_A -> IA_B, quadro)` |
| Decodificar | `decode(sinal, resp)` | Entrega texto da resposta | `texto entrega = decode(sinal, resp)` |
| Retorno final | `return decode(sinal, resp)` | Encerra mostrando vetor, alinhamento e JSON validado | `return decode(sinal, resp)` |
| Mostrar | `mostrar valor` ou `mostrar(valor)` | Mostra texto, número, booleano ou vetor | `mostrar "Ola, Adiel"` |
| Decisão | `se condicao { ... } senao { ... }` | Executa um caminho conforme a condição | `se alinhamento >= 0.90 { mostrar "bom" } senao { mostrar "revisar" }` |
| Repetir contando | `repita i de 1 ate 3 { ... }` | Repete com contador | `repita i de 1 ate 3 { mostrar i }` |
| Repetir vezes | `repita 3 { ... }` | Repete número fixo de vezes | `repita 3 vezes { mostrar "oi" }` |
| Enquanto | `enquanto condicao { ... }` | Repete enquanto a condição for verdadeira | `enquanto contador < 2 { contador = contador + 1 }` |
| Função | `funcao nome(parametro) { retornar valor }` | Define função própria com escopo local | `funcao dobro(n) { retornar n * 2 }` |
| Retornar | `retornar valor` | Devolve valor de uma função | `retornar n * 2` |
| Importar módulo | `importar "modulo.nrl"` | Importa outro arquivo `.nrl` seguro da pasta do projeto | `importar "modulo_saudacao.nrl"` |
| Guardar memória | `guardar_memoria("chave", valor)` | Guarda contexto em `.neuralese-memoria.txt` local | `guardar_memoria("projeto", "FydelisTechOS")` |
| Lembrar memória | `lembrar_memoria("chave")` | Recupera contexto guardado; vazio se não existir | `texto projeto = lembrar_memoria("projeto")` |
| Similaridade | `similaridade(a, b)` ou `alinhamento(a, b)` | Mede alinhamento entre vetores | `numero q = similaridade(sinal, resp)` |
| Tipo | `tipo(valor)` | Devolve nome do tipo | `mostrar tipo("texto")` |

### Biblioteca padrão mínima

| Comando | O que faz | Exemplo |
|---|---|---|
| `maiusculas(texto)` | Texto em maiúsculas | `mostrar maiusculas("adiel")` |
| `minusculas(texto)` | Texto em minúsculas | `mostrar minusculas("ADIEL")` |
| `tamanho(texto)` | Quantidade de bytes do texto | `mostrar tamanho("Adiel")` |
| `contem(texto, trecho)` | Diz se o trecho existe | `mostrar contem("FydelisTechOS", "Tech")` |
| `juntar(a, b, ...)` | Junta valores como texto | `mostrar juntar("Ola, ", "Adiel")` |
| `raiz(numero)` | Raiz quadrada | `mostrar raiz(81)` |
| `potencia(base, expoente)` | Potência | `mostrar potencia(2, 3)` |
| `absoluto(numero)` | Valor absoluto | `mostrar absoluto(-5)` |
| `arredondar(numero)` | Arredonda para inteiro próximo | `mostrar arredondar(2.6)` |
| `minimo(a, b)` | Menor número | `mostrar minimo(3, 7)` |
| `maximo(a, b)` | Maior número | `mostrar maximo(3, 7)` |
| `hoje()` | Data local `AAAA-MM-DD` | `mostrar hoje()` |
| `agora()` | Data e hora locais | `mostrar agora()` |
| `ler_arquivo("arquivo.txt")` | Lê arquivo relativo seguro da pasta do projeto | `texto dados = ler_arquivo("dados.txt")` |
| `escrever_arquivo("saida.txt", valor)` | Escreve arquivo relativo seguro da pasta do projeto | `escrever_arquivo("saida.txt", "ok")` |

Arquivo e módulo aceitam apenas caminho relativo dentro da pasta do projeto, sem `..` e sem caminho absoluto. Não há shell livre, rede ou leitura de chave nesta versão.

## Tipos

| Tipo | Exemplo | Observação |
|---|---|---|
| `texto` | `texto nome = "Adiel"` | Aspas duplas; `+` junta texto com outro valor |
| `numero` | `numero total = 2 + 3` | Aceita `+`, `-`, `*`, `/`, `%` e comparações |
| `booleano` | `booleano pronto = verdadeiro` | Também aceita `falso`, `e`, `ou`, `nao` |
| `vetor` ou `vec` | `vec sinal = embed("pedido")` | Vetor de 8 dimensões nesta fase |
| `canal` ou `wire` | `canal c { protocolo: "NRL1" modo: 0x01 pesos: [1.0] }` | Canal de comunicação NRL1 |
| `frame` | `frame quadro = pack(c, sinal, foco)` | Quadro empacotado |
| `resposta` | `resposta resp = send_recv(IA_A -> IA_B, quadro)` | Resposta da troca entre IAs |

Misturar tipo errado gera erro com linha e sugestão. Exemplo:

```text
[ERRO] linha 1: 'x' foi declarado como numero, mas recebeu texto. Sugestao: troque o tipo declarado ou o valor atribuido.
```

## Exemplo com comandos novos

Arquivo: `examples/conversa_com_comandos.nrl`

```neuralese
canal canal_comandos {
  protocolo: "NRL1"
  modo: 0x01
  pesos: [1.0, 1.0, 0.5]
}
funcao preparar(texto) {
  retornar embed(texto)
}
vetor pedido = preparar("Proteger o FydelisTechOS")
vetor foco = vetor([1.0, 1.0, 0.5])
vetor sinal = hadamard(pedido, foco)
frame quadro = pack(canal_comandos, sinal, foco)
resposta resp = send_recv(IA_A -> IA_B, quadro)
numero qualidade = similaridade(sinal, resp)
se qualidade >= 0.90 {
  mostrar "Conversa alinhada"
} senao {
  mostrar "Conversa precisa de revisao"
}
return decode(sinal, resp)
```

## Exemplos incluídos

- `hello.nrl` — primeiro programa e compatibilidade.
- `examples/conversa_duas_ias.nrl` — conversa local entre duas IAs.
- `examples/foco_mascara.nrl` — máscara de foco e redução de ruído.
- `examples/memoria_contexto.nrl` — memória como contexto vetorial.
- `examples/decisao.nrl` — `se`/`senao`.
- `examples/repeticao.nrl` — `repita` e `enquanto`.
- `examples/funcao.nrl` — função própria e escopo.
- `examples/memoria_local.nrl` — guardar e lembrar contexto local.
- `examples/usar_modulo.nrl` + `examples/modulo_saudacao.nrl` — módulo `.nrl`.
- `examples/conversa_com_comandos.nrl` — conversa usando comandos novos.
- `examples/biblioteca_padrao.nrl` — texto, matemática, tempo e arquivo seguro.
- `examples/fydb_contexto_conceitual.nrl` — conceito futuro de contexto no fydb, sem fingir integração pronta.
- `examples/fydelistechos_conceitual.nrl` — conceito de serviço da V5.
- `examples/parser_sem_malloc.nrl` — exemplo original preservado.

## Memória e fydb

Nesta fase, `guardar_memoria` e `lembrar_memoria` usam arquivo local simples `.neuralese-memoria.txt` na pasta do programa. Isso prova guardar/recuperar contexto sem depender de serviço externo.

A integração com o **fydb** é o próximo passo desenhado: tabela própria de contexto/vetor, busca por similaridade, auditoria e migração do arquivo local. Ela ainda não está pronta nesta versão e não é anunciada como pronta.

## Trace

Com `--trace`, o interpretador mostra canal, vetor, álgebra, frame, troca, decisão, repetição, função, módulo, memória e retorno.

Com `--trace-html=trace.html`, gera uma página local simples com os eventos, sem servidor:

```bash
./nrl run examples/conversa_com_comandos.nrl --trace --mock --trace-html=trace.html
```

## Erros comuns

| Situação | Mensagem esperada | Correção |
|---|---|---|
| `embed` sem fechar | `linha 1: Uso esperado: embed(argumento, ...)` | Feche com `embed("texto")` |
| Tipo trocado | `'x' foi declarado como numero, mas recebeu texto` | Troque tipo ou valor |
| Variável não declarada | `variavel 'nome' nao encontrada` | Declare antes ou confira o nome |
| `se` sem bloco | `Esperado '{' para abrir o bloco do se` | Use `se condicao { ... }` |
| Módulo ausente | `modulo 'x.nrl' nao encontrado` | Confira nome e pasta |
| Importação em círculo | `importacao em circulo` | Remova um dos `importar` |
| Caminho inseguro | `caminho de arquivo inseguro` | Use caminho relativo sem `..` |
| Vetor grande demais | `Vetor passa de 8 numeros` | Use no máximo 8 números nesta fase |

## Estrutura do projeto

```text
.
├── hello.nrl
├── iniciar-neuralese.sh
├── Makefile
├── README.md
├── SINTAXE.md
├── SPEC.md
├── AUDITORIA.md
├── PROXIMO-NIVEL.md
├── TESTES.md
├── examples/
├── include/
│   ├── neuralese.h
│   └── fyd_jparse.h
├── src/
│   ├── main.c
│   ├── nrl_parser.c
│   ├── nrl_runtime.c
│   ├── nrl_algebra.c
│   ├── nrl_json_bridge.c
│   └── fyd_jparse.c
└── tests/
    └── test_neuralese.py
```

## Testes

```bash
./iniciar-neuralese.sh --verificar
```

A suíte confere versão, `hello.nrl`, exemplos antigos, exemplos novos, controle, função/escopo, tipos, biblioteca padrão, memória, arquivo seguro, módulo, círculo de importação, vetor/foco/álgebra, erros com linha/sugestão, trace HTML e opção desconhecida.

## Limites honestos

- Vetor tem **8 dimensões** nesta fase.
- `embed` é projeção local determinística por hash/caracteres, ainda não é embedding semântico de modelo de IA.
- `send_recv` é troca local determinística; não chama API externa, não lê chave e não executa comando externo.
- O frame `NRL1` ainda carrega `INTENT:` em texto legível.
- Memória é arquivo local simples; integração real com fydb ainda será construída e provada.
- Módulos são arquivos `.nrl` locais; ainda não há gerenciador de pacotes.
- Trace visual é HTML local gerado; ainda não é depurador interativo.

## Próximo nível

1. Vetor maior e dimensão configurável.
2. Protocolo `NRL2` binário, sem `INTENT:` legível por padrão, com CRC/assinatura.
3. Memória/contexto no fydb com busca por similaridade e auditoria.
4. Tipos avançados, listas e registros.
5. Pacotes/módulos com manifesto e versão.
6. Trace/depurador visual interativo.
7. Serviço nativo no FydelisTechOS V5, com canal local autenticado, teste, auditoria, aprovação e rollback.

## Autoria

Neuralese é criação de **Adiel Santos Fontes**, parte do ecossistema FydelisTech/FydelisTechOS.
