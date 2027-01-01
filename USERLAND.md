# Userland de verdade — processos, ELF64 e syscalls

Autor e criador: **Adiel Santos Fontes** (`fyd_`). Gemini — mentor de Adiel.
Muse — coautor/bancada. Nada publicado.

Pedido do Adiel: *"Userland de verdade: processos e ELF, que é a porta para
CPython e Qt sem pesar o kernel."* Este módulo é essa porta: o aplicativo
roda em **ring 3**, com **tabela de páginas própria (CR3 próprio)**, e só
fala com o kernel por syscalls. O kernel continua leve; CPython e Qt entram
depois como aplicativos, nas fases do `PYTHON-QT.md` — nada aqui finge que
eles já rodam.

Arquivos (todos novos; integração no Makefile/exec é do coordenador):

| Arquivo | O que é |
|---|---|
| `include/core/fyd_userland.h` | contrato público: syscalls, ELF, processo, API |
| `src/core/userland/fyd_userland.c` | parser/carregador ELF, despacho de syscalls, tabelas por processo, entrada ring 3/SYSCALL |
| `src/user/elf_exemplo/hello.c` + `build.sh` | primeiro app ELF (PIE, sem libc) |
| `tests/test_userland_host.c` | teste hospedado (33 verificações) |

## O que já existia (investigação)

- **GDT pronta para usuário** (`src/arch/x86_64/cpu/gdt.asm`): User Data
  `0x18`, User Code 64-bit `0x20`, TSS em `0x28` com RSP0 de 16 KiB e
  `tss_set_rsp0()`. Nada disso era usado — tudo rodava em ring 0.
- **STAR já certo** (`kernel.asm`, `STAR_EDX_VAL 0x00100008`): `syscall`
  entra com CS `0x08`/SS `0x10` e `sysret` volta para CS `0x20`/SS `0x18`,
  exatamente os seletores de usuário da GDT.
- **Paging ativo é o do `kernel.asm`**, não o do `paging.asm`:
  `configurar_paginacao_64` monta identidade 0–4 GiB com páginas de 2 MiB
  **supervisor**, tabelas fixas em `0x1800000`, só `PML4[0]` preenchida.
  `paging_init` nunca é chamado e `paging_mapear` escreveria numa PML4
  inativa (e trataria página de 2 MiB como tabela). Por isso este módulo
  monta as tabelas do processo ele mesmo, sem tocar no paging atual.
- **`syscall_handler.asm` não serve para ring 3**: empilha na pilha do
  *usuário*, não troca de pilha e volta com `jmp rcx` (sem `sysretq`); e
  os serviços atrás dele são stubs (`console_write`, `processo_exit` etc.
  em `stubs_kernel.asm` retornam constante). Instalamos entrada própria
  no LSTAR, sem editar aquele arquivo.
- **Scheduler/PCB/contexto** existem (`scheduler.asm`, `pcb.asm`,
  `context.asm`) mas são frames de ring 0, nunca inicializados no boot e
  sem CR3/ring 3. Não foram reaproveitados; a integração com escalonamento
  preemptivo é fase seguinte (ver limites).
- **PMM perigoso para quem alocar primeiro**: `pmm_inicializar` só reserva
  os primeiros 2 MiB. O kernel ocupa texto desde `0x8000`, BSS de 1 MiB a
  ~20,5 MiB, tabelas em `0x1800000` e pilha em `0x1900000` — tudo "livre"
  no bitmap. O primeiro `pmm_alocar()` entregaria `0x200000`, **dentro do
  BSS**. `fyd_userland_inicializar()` reserva 0–26 MiB via
  `pmm_marcar_ocupada` antes de qualquer alocação. (Correção definitiva
  pertence ao PMM/boot; aqui está a proteção para este módulo não
  corromper o kernel.)
- **Arquivos reais existem**: `fs_abrir/fs_ler/fs_fechar` em
  `src/core/fyd_kernel_fs.c` sobre o FAT32, e `timer_ler_ticks()`. São as
  operações reais atrás das syscalls de arquivo e tempo.

## Arquitetura entregue

### Espaço de endereçamento do processo

```
0x0000_0000_0000 ┌──────────────────────────────┐
                 │ kernel identidade 0–4 GiB    │ supervisor (sem USER):
0x0000_1000_0000 ├──────────────────────────────┤ ring 3 NÃO acessa
                 │ app ELF (PIE em 512 GiB)       │ USER, flags do PT_LOAD
                 │ ...                          │
0x0000_7FFF_FF00_0000 pilha do usuário (64 KiB, RW) ┘ topo
```

- PML4 própria por processo. `PML4[0]` aponta para um **clone do PDPT do
  kernel**: as páginas de 2 MiB do kernel continuam compartilhadas e
  supervisor, então em ring 0 (syscall, interrupção) o kernel enxerga a
  máquina inteira, e em ring 3 o mesmo endereço dá #PF. As páginas do
  usuário entram no PDPT clonado acima de 4 GiB com bit USER.
- Usuário em **512 GiB** (`0x8000000000`, PML4[1]) é a regra que evita
  colidir com o identidade — que na prática passa de 4 GiB (framebuffer/
  MMIO; provado no QEMU com PDPT[4] presente, o que derrubou a primeira
  base de 4 GiB com `FYD_ERR_SEM_MEM`). ET_DYN (PIE) é carregado nessa
  base; ET_EXEC só é aceito se os segmentos já estiverem ≥ 512 GiB. Um ET_EXEC clássico em `0x400000` é
  **recusado** — remapeá-lo por cima do BSS do kernel quebraria o kernel
  durante a primeira syscall. CPython/Qt são PIE de qualquer forma.
- Quadros físicos vêm do PMM (após a reserva de 26 MiB), um por página,
  zerados, liberados na saída. Teto de 16 MiB por processo hoje.

### Carregador ELF64

Valida magic/classe 64/LE/`EM_X86_64`, tipo ET_EXEC ou ET_DYN, tabela de
program headers dentro do arquivo, cada PT_LOAD com `filesz ≤ memsz`,
offset dentro do arquivo, alinhamento congruente, sem overflow, entrada
dentro de segmento executável. Copia `filesz`, zera o BSS, aplica
relocações **R_X86_64_RELATIVE** do PT_DYNAMIC.

Recusa, honestamente: **PT_INTERP** (precisa de `ld.so`), **DT_NEEDED** e
relocações que não sejam RELATIVE (precisam de biblioteca dinâmica) — é a
fronteira da fase "libc" do `PYTHON-QT.md`. O núcleo do carregador é puro
e testado no host; o caminho do kernel usa a mesma lógica página a página.

### Processo e entrada em ring 3

`FydProcesso`: pid, estado, código de saída, CR3, entrada, pilhas, regiões
de memória (segmentos + pilha, com permissões) e nome. A entrada é um
trampolim que salva o contexto do kernel, troca o CR3 e faz `iretq` para
CS `0x23`/SS `0x1B` com registradores zerados. A pilha inicial segue a
convenção: `[argc=1][argv[0]][NULL][envp NULL][AT_ENTRY][entrada]
[AT_PAGESZ][4096][AT_NULL][0]`, `rsp` alinhado em 16, nome do programa
como `argv[0]`.

**Execução síncrona**: `fyd_userland_executar_elf()` só retorna quando o
processo chama `sair()`. Um processo por vez. É userland de verdade
(isolamento + ring 3 + syscalls), ainda não é multitasking — ver limites.

### Syscalls (instrução `SYSCALL`)

Convenção: `rax` = número, `rdi/rsi/rdx` = argumentos, retorno em `rax`
(negativo = erro). `rcx`/`r11` são destruídos pela instrução, como no
Linux. Números reaproveitam as faixas de `user_syscalls.inc`/
`disktools_syscalls.inc` já existentes. A entrada troca para a pilha de
kernel do processo, valida **todo ponteiro contra as regiões do processo**
(ponteiro para o kernel ou cruzando o fim da região = `FYD_ERR_SEM_PERM`,
nunca um #PF dentro do kernel) e volta com `sysretq`.

| Número | Nome | Argumentos | Retorno |
|---|---|---|---|
| `0x20` | escrever | `fd` (1/2), `buf`, `tam` | bytes escritos |
| `0x21` | ler | `fd` (≥3), `buf`, `tam` | bytes lidos (0 = fim) |
| `0x23` | ticks | — | ticks do timer (TSC/100 Hz aprox.) |
| `0x30` | sair | `codigo` | nunca retorna |
| `0x33` | getpid | — | pid do processo |
| `0x52` | abrir | `caminho`, `flags` (`0x40`=criar) | fd ≥ 3 |
| `0x53` | fechar | `fd` | 0 |

Erros: `-1` inválido, `-2` sem permissão/ponteiro ruim, `-3` não
executável, `-4` sem memória, `-5` não implementado, `-6` não encontrado.
Transferência máxima de 1 MiB por chamada; `ler` devolve no máximo 4 KiB
por chamada (bloco interno) — o app chama de novo, como no POSIX.
`escrever` em fd de arquivo e `ler` do teclado retornam `-5` por ora.

A saída de `escrever(1/2)` vai por padrão para a **serial COM1** (visível
no log do QEMU). O desktop registra o terminal gráfico com
`fyd_userland_definir_saida()`.

## App de exemplo

```sh
sh src/user/elf_exemplo/build.sh            # gera hello.elf (PIE, sem libc)
sh src/user/elf_exemplo/build.sh cabecalho  # + hello_elf.h p/ embutir
```

`hello.c` imprime pelo `escrever`, mostra pid e ticks e sai com código 42.
O ponteiro da mensagem gera uma relocação RELATIVE de verdade, aplicada
pelo carregador. No Linux, a lógica do app roda com `-DFYD_HOST_LINUX`
(números do Linux, `-pie` dinâmico); o `hello.elf` do FydelisTechOS é
`-static-pie` sem interpretador — quem reloca é o nosso carregador.

## Integração (coordenador)

1. **Makefile**: acrescentar `$(CORE_DIR)/userland/fyd_userland.o` ao
   `REL_OBJS`. Símbolos externos, todos já existentes no kernel:
   `pmm_alocar`, `pmm_liberar`, `pmm_marcar_ocupada`, `timer_ler_ticks`,
   `tss_set_rsp0`, `fs_abrir`, `fs_ler`, `fs_fechar`, `fs_ler_arquivo`.
   BSS novo ≈ 615 KiB (buffer de arquivo de 512 KiB + quadros + pilhas) —
   conferir o ASSERT do `linker.ld` (`__bss_end < 0x1800000`).
2. **Boot/desktop**: chamar `fyd_userland_inicializar()` uma vez (depois
   de GDT/IDT/PMM/syscall) — ou deixar a primeira execução inicializar.
   Atenção: ele **reprograma o LSTAR** para a entrada nova; os stubs
   antigos de `syscall_stub.asm` chamados de ring 0 passariam pelo
   despachante novo (sem processo ativo, retornam erro). Se algo ainda
   depende do handler antigo, é aqui que se decide.
3. **Rodar**: `fyd_userland_executar_arquivo("/fyd/apps/hello.elf", &cod)`
   ou embutido: `fyd_userland_executar_elf(fyd_hello_elf, tam, "hello",
   &cod)`. Sugestão: comando no terminal (`executar <arquivo>`) e depois
   item de menu `.fydmenu` apontando para o ELF.
4. **Terminal gráfico**: `fyd_userland_definir_saida(minha_funcao)` para a
   saída aparecer na janela em vez de só na serial.
5. **Prova no QEMU** (ainda não feita — ver limites): rodar o hello,
   conferir na serial a mensagem + pid + ticks e o retorno com código 42;
   testar um app que tente ler `0x1000` (kernel) e confirmar #PF/panic
   controlado em vez de vazamento — hoje exceção em ring 3 cai no
   `kernel_panic_handler` e trava; matar só o processo é o próximo passo.

## Testes (rodados)

```sh
sh src/user/elf_exemplo/build.sh
gcc -O1 -g -Wall -Wextra -DFYD_USERLAND_HOST -I include \
    tests/test_userland_host.c src/core/userland/fyd_userland.c \
    -o /tmp/test_userland_host
/tmp/test_userland_host src/user/elf_exemplo/hello.elf
# 33 verificacoes, 0 falhas (tambem limpo com -fsanitize=address,undefined)
```

Cobertura: ET_EXEC alto aceito / clássico recusado, PT_INTERP recusado,
magic/truncamento/entrada inválida, carga + BSS zerado, RELATIVE aplicada,
pilha inicial (argc/argv/auxv/alinhamento), syscalls com operações falsas
(escrever, ponteiro do kernel recusado, cruzando região recusado, getpid,
ticks, abrir/ler/fechar arquivo, ler para região RO recusado, sair), e o
`hello.elf` real analisado/carregado/relocado. O objeto do kernel compila
freestanding com as flags do Makefile, sem warnings:

```sh
gcc -Os -m64 -ffreestanding -fno-pie -fno-pic -fno-stack-protector \
    -fno-builtin -nostdlib -mcmodel=kernel -mno-red-zone -mno-mmx \
    -mno-sse -mno-sse2 -I include/ -Wall -Wextra \
    -c src/core/userland/fyd_userland.c -o /tmp/fyd_userland.o
```

## Limites honestos e próximos passos

- **Não provado em QEMU/hardware ainda.** Parser, carregador, pilha e
  despacho estão provados no host; tabelas de página, `iretq` para ring 3
  e `sysretq` estão escritos e conferidos no disassembly, mas a prova é
  bootar e rodar o hello. Não afirmar isolamento provado antes disso.
- **Síncrono, um processo por vez.** Sem preempção de usuário, sem
  `fork/exec/wait`, sem sinais. O passo seguinte é ligar o timer (vetor
  32) a uma troca de contexto com CR3 + pilha de kernel por processo —
  aí o scheduler existente pode ser adaptado.
- **Exceção em ring 3 = panic hoje** (IDT chama `kernel_panic_handler`).
  Matar só o processo e devolver erro ao chamador é pré-requisito para
  rodar código de terceiros/CPython sem medo.
- **Sem W^X imposto**: `EFER.NXE` não é habilitado; as flags PF_R/W/X
  são registradas e validadas nas syscalls, mas página executável também
  é legível e página RW é executável na prática. Ligar NXE + bit NX é
  mudança pequena e localizada.
- **FS/GS zerados** para o usuário (sem TLS): a libc vai pedir
  `arch_prctl`-equivalente. Pilha fixa de 64 KiB, sem crescimento, sem
  `mmap/brk` — CPython vai precisar dessas syscalls (faixa `0x40` já
  reservada em `user_syscalls.inc`).
- **PMM sem mapa E820**: assume RAM contígua acima de 26 MiB até 1 GiB.
  Em máquina com buraco de memória nessa faixa, quadro alocado pode não
  ser RAM. Correção é do PMM/boot, registrada aqui.
- Arquivo ELF por caminho limitado a 512 KiB (buffer estático); embutido
  em memória, o teto é o do processo (16 MiB de segmentos).

Rota a partir daqui (fases do `PYTHON-QT.md`): 1) prova no QEMU + matar
processo em exceção; 2) preempção + `mmap/brk` + TLS; 3) libc mínima;
4) CPython portado; 5) Qt com plugin de plataforma. Cada fase só promete
o que a anterior provou.
