# FydelisTech Office leve (Writer / Calc / Slide)

Office em C leve, sem Qt, no padrão dos apps do FydelisTechOS (`fyd_`),
pronto para receber o Office C++/Qt do Adiel (Writer/Calc/Slide) quando o
zip chegar. Código: `src/user/apps/office/fyd_office.c` (+ `.h`).
Teste hospedado: `tests/test_office_host.c`.

## O que já funciona

| App | Faz | Arquivo |
|---|---|---|
| **Fydelis Writer** (`app_writer`) | digitar, apagar, quebra de linha (visual e Enter), setas, Novo/Abrir/Salvar, Ctrl+S | `/fyd/usuario/documentos/documento.txt` |
| **Fydelis Calc** (`app_calc`) | grade 8×16 (A–H), navegar com setas/clique, digitar número/texto/fórmula, Enter confirma e desce, barra de fórmula mostra o conteúdo cru | `/fyd/usuario/documentos/planilha.csv` |
| **Fydelis Slide** (`app_slide`) | slides título+texto, Novo slide, anterior/próximo (botão, setas, espaço), editar título (E ou clique em cima) e texto (T ou clique embaixo), Enter título→texto, Home sai da edição | `/fyd/usuario/documentos/apresentacao.txt` |

**Salvar/abrir é de verdade**: usa o FAT32 real (`fs_gravar_arquivo` /
`fs_ler_arquivo` / `fs_existe` de `src/fs/fs.asm`, a mesma ponte do
FydelNotes). "Salvo" só aparece se o retorno conferir byte a byte
(`bytes gravados == len`); erro de disco mostra
`ERRO ao gravar no disco (nada foi salvo)`. Abrir arquivo que ainda não
existe avisa `Ainda nao existe: <caminho>` — nunca finge.

**Fórmulas da Calc**: `=A1+A2`, `+ - * /`, parênteses, menos unário,
referência a outra fórmula, célula vazia vale 0. Número aceita vírgula ou
ponto (`32,5`). Aritmética em milésimos inteiros (o kernel compila
`-mno-sse`, sem ponto flutuante): 3 casas decimais. Divisão por zero,
referência a texto e ciclo (`A1=B1`, `B1=A1`) mostram `#ERRO`.

## Formatos (texto puro, abertos)

- **Writer**: `.txt` puro, UTF-8/ASCII como digitado (CR vira LF ao abrir).
- **Calc**: CSV com `;` (padrão de planilha BR); a fórmula é gravada crua
  (`=A1+A2`), então reabrir recalcula. Abre em qualquer planilha.
- **Slide**: texto com um bloco por slide:
  ```
  # Titulo do slide
  Texto do slide, pode ter
  varias linhas.
  ---
  # Proximo slide
  ...
  ```

## Como o zip Qt do Adiel entra (mapa de conversão)

Quando o zip chegar, **não** se porta Qt: lê-se a tela dele e encaixa-se
cada peça no que já existe aqui, no mesmo padrão usado nos apps convertidos
de `fyd_apps_adiel.c` (Conversor/ASM Studio/Cam/Capture/Paint/Monitor).

| No Office Qt (esperado) | Aqui (C leve) |
|---|---|
| `QMainWindow`/`QWidget` de cada módulo | `FydelisApp app_writer/app_calc/app_slide` + `fyd_moldura()` |
| `QTextEdit` do Writer | `fyd_writer_t` (buffer + cursor) + desenho com `gui_texto_fixo` |
| `QTableWidget` da Calc | `fyd_calc_t` (grade fixa) + desenho célula a célula |
| Lista de slides (`QListWidget`/`QStackedWidget`) | `fyd_slide_t` (vetor de páginas) |
| `QPushButton` (Salvar/Abrir/Novo…) | `fyd_botao()` + `fyd_clicou()` no `on_click` |
| `keyPressEvent` / atalhos | `on_key` (setas 17–20, Ctrl+S = 3, Home = 1) |
| `QFile`/`QTextStream` salvar/abrir | `fs_gravar_arquivo`/`fs_ler_arquivo` com retorno conferido |
| Formatação rica (negrito, fonte, cor) | **não existe ainda** — entra como marcação no texto (ex.: `**negrito**`) quando o zip mostrar o que ele usa de verdade |
| Imagens no Slide, gráficos na Calc | dependem do que o zip tiver; desenho via `gui_retangulo`/BMP do kernel, a avaliar |

Regra da conversão: a **lógica** dele (regras, formatos, nomes de tela)
manda; a **implementação** vira C `fyd_` leve. Se o formato de arquivo do
Qt dele for próprio (ex.: JSON/XML), o parser entra em
`fyd_*_carregar`/`fyd_*_serializar` mantendo a tela igual.

## Limites honestos (hoje)

- **Sem diálogo de arquivo**: cada app abre/salva sempre o seu arquivo fixo
  em `/fyd/usuario/documentos/`. Escolher nome/pasta espera integração com
  o FydExplorer.
- **Sem formatação** (negrito/fonte/cor), sem imagens, sem gráficos.
- Tamanhos fixos: Writer 8 KB de texto; Calc 8×16 células de 31 chars;
  Slide 16 slides (título 63, texto 255 chars).
- Calc: 3 casas decimais; sem funções (`SOMA`, `MEDIA`…) ainda — fórmula é
  só aritmética com referências.
- Acentos: digitação segue o teclado atual do sistema (ASCII 32–126);
  arquivo com UTF-8 abre, mas a fonte pode não desenhar todo acento.
- Clique no texto do Writer ainda não posiciona o cursor (setas sim).

## Integração (coordenador — não feita neste módulo)

1. **Makefile**: adicionar a `REL_OBJS`, junto dos outros apps:
   `$(USER_DIR)/apps/office/fyd_office.o \`
2. **apps.h**: declarar
   `extern FydelisApp app_writer, app_calc, app_slide;`
3. **Menu/exec**: registrar os três na lista de apps desenhados/clicáveis/
   com teclado (mesmo caminho de `app_notepad`/`fyd_apps_novos` em
   `src/core/exec/exec.c`) e no menu (categoria Acessórios; se criar
   categoria "Office", é decisão do coordenador/Adiel).
4. Provar no QEMU: abrir os três, digitar, salvar, reiniciar, reabrir.

## Testes

```
gcc -Wall -Wextra -o /tmp/test_office_host tests/test_office_host.c \
    src/user/apps/office/fyd_office.c && /tmp/test_office_host
```
27/27: edição do Writer, `=A1+A2`=42,5, precedência, parênteses, `#ERRO`
(div0/ciclo/texto), CSV ida e volta, navegação/edição do Slide, formato
ida e volta, salvar conferido e erro de disco sem fingir sucesso (FS falso
com falha forçável). O `.c` também compila freestanding com as flags do
Makefile (`-ffreestanding -mno-sse -mcmodel=kernel …`); únicos símbolos
externos: `gui_*` (exec.c) e `fs_*` (fs.asm), que já existem no kernel.
