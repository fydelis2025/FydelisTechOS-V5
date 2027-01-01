/* ============================================================================
 * FydelisTechOS — Userland de verdade: processos + ELF64 + syscalls
 * Autor e criador: Adiel Santos Fontes (assinatura fyd_).
 * Gemini — mentor de Adiel. Muse — coautor/bancada.
 *
 * Porta de entrada para CPython e Qt SEM pesar o kernel: o aplicativo roda
 * em ring 3, com tabela de paginas propria (CR3 proprio), e so fala com o
 * kernel pelas syscalls documentadas em USERLAND.md.
 *
 * O que este modulo E (provado por teste hospedado + compilacao freestanding):
 *   - parser/validador ELF64 (ET_EXEC e ET_DYN/PIE simples, PT_LOAD,
 *     relocacoes R_X86_64_RELATIVE, sem PT_INTERP);
 *   - processo com espaco de enderecamento separado: PML4 propria clonando
 *     o mapeamento identidade do kernel (supervisor) + paginas de usuario
 *     (USER) acima do identidade do kernel;
 *   - entrada em ring 3 via iretq (CS 0x23 / SS 0x1B da GDT existente);
 *   - syscalls via instrucao SYSCALL com entrada propria (pilha de kernel,
 *     retorno via sysretq), numeros compativeis com user_syscalls.inc.
 *
 * O que ele AINDA NAO E (limite honesto, ver USERLAND.md):
 *   - multitasking preemptivo de usuario (execucao sincrona: um processo
 *     de cada vez, ate ele chamar sair);
 *   - libc/POSIX, threads, sockets, janelas — fases seguintes da rota
 *     PYTHON-QT.md. Nada aqui finge CPython ou Qt rodando.
 * ========================================================================== */
#ifndef FYD_USERLAND_H
#define FYD_USERLAND_H

#include <stdint.h>
#include <stddef.h>

/* --------------------------------------------------------------------------
 * Numeros de syscall (instrucao SYSCALL; rax = numero, rdi/rsi/rdx = args,
 * retorno em rax; rcx e r11 sao destruidos pela instrucao, como no Linux).
 * Reaproveitam as faixas ja definidas em include/kernel/user_syscalls.inc e
 * include/fs/disktools_syscalls.inc para nao quebrar os stubs existentes.
 * ------------------------------------------------------------------------ */
#define FYD_SYS_ESCREVER   0x20  /* escrever(fd, buf, tam)      -> bytes   */
#define FYD_SYS_LER        0x21  /* ler(fd, buf, tam)           -> bytes   */
#define FYD_SYS_TICKS      0x23  /* ticks()                     -> uint64  */
#define FYD_SYS_SAIR       0x30  /* sair(codigo)                -> nunca   */
#define FYD_SYS_GETPID     0x33  /* getpid()                    -> pid     */
#define FYD_SYS_ABRIR      0x52  /* abrir(caminho, flags)       -> fd >= 3 */
#define FYD_SYS_FECHAR     0x53  /* fechar(fd)                  -> 0       */

/* Erros: retorno negativo (mesma convencao SYS_ERR_* do .inc existente). */
#define FYD_OK              0
#define FYD_ERR_INVALIDO   (-1)  /* argumento/numero invalido              */
#define FYD_ERR_SEM_PERM   (-2)  /* ponteiro fora do processo / sem acesso */
#define FYD_ERR_NAO_EXEC   (-3)  /* ELF invalido ou nao executavel aqui    */
#define FYD_ERR_SEM_MEM    (-4)  /* sem quadros fisicos                    */
#define FYD_ERR_NAO_IMPL   (-5)  /* recurso ainda nao implementado         */
#define FYD_ERR_NAO_ACHOU  (-6)  /* arquivo nao encontrado                 */

/* Flags de abrir() — subconjunto honesto do que fs_abrir() entende hoje. */
#define FYD_ABRIR_LEITURA  0x00
#define FYD_ABRIR_CRIAR    0x40  /* mesmo bit que fyd_kernel_fs.c testa    */

/* --------------------------------------------------------------------------
 * Layout do espaco de usuario.
 * O kernel vive no mapeamento identidade (paginas de 2 MiB, que na
 * pratica passa de 4 GiB com framebuffer/MMIO — provado no QEMU:
 * PDPT[4] presente),
 * supervisor) montado em kernel.asm (PT em 0x1800000). Para nao colidir
 * com esse mapeamento — que e COMPARTILHADO com o processo em ring 0
 * durante syscall/interrupcao — todo o usuario fica em 512 GiB (PML4[1], longe do identidade):
 *   - ET_DYN (PIE) e carregado em FYD_USUARIO_BASE;
 *   - ET_EXEC so e aceito se todos os PT_LOAD ja estiverem >= 512 GiB
 *     (um ET_EXEC classico em 0x400000 e recusado com FYD_ERR_NAO_EXEC,
 *     nunca remapeado por cima do BSS do kernel);
 *   - pilha de usuario no topo canonico baixo, crescendo para baixo.
 * ------------------------------------------------------------------------ */
#define FYD_USUARIO_BASE    0x0000008000000000ULL  /* 512 GiB: acima do identidade */
#define FYD_USUARIO_LIMITE  0x0000800000000000ULL  /* fim canonico baixo */
#define FYD_PILHA_TOPO      0x00007FFFFFF00000ULL
#define FYD_PILHA_TAMANHO   (64u * 1024u)          /* 64 KiB fixos hoje  */
#define FYD_PAGINA          4096u
#define FYD_ELF_MAX_BYTES   (512u * 1024u)   /* limite do buffer de arquivo */
#define FYD_PROCESSO_MAX_MEM (16u * 1024u * 1024u) /* teto de PT_LOAD+pilha */

/* Seletores da GDT existente (src/arch/x86_64/cpu/gdt.asm). */
#define FYD_SEL_USUARIO_CODIGO 0x23  /* 0x20 | RPL 3 */
#define FYD_SEL_USUARIO_DADOS  0x1B  /* 0x18 | RPL 3 */

/* --------------------------------------------------------------------------
 * ELF64 — estruturas proprias (freestanding nao tem <elf.h> garantido).
 * ------------------------------------------------------------------------ */
#define FYD_ET_EXEC 2
#define FYD_ET_DYN  3
#define FYD_PT_LOAD    1
#define FYD_PT_DYNAMIC 2
#define FYD_PT_INTERP  3
#define FYD_PF_X 1
#define FYD_PF_W 2
#define FYD_PF_R 4
#define FYD_DT_NULL   0
#define FYD_DT_RELA   7
#define FYD_DT_RELASZ 8
#define FYD_DT_RELAENT 9
#define FYD_R_X86_64_RELATIVE 8

typedef struct {
    uint8_t  fyd_ident[16];
    uint16_t fyd_tipo;
    uint16_t fyd_maquina;
    uint32_t fyd_versao;
    uint64_t fyd_entrada;
    uint64_t fyd_phoff;
    uint64_t fyd_shoff;
    uint32_t fyd_flags;
    uint16_t fyd_ehsize;
    uint16_t fyd_phentsize;
    uint16_t fyd_phnum;
    uint16_t fyd_shentsize;
    uint16_t fyd_shnum;
    uint16_t fyd_shstrndx;
} FydElf64Cabecalho;            /* 64 bytes */

typedef struct {
    uint32_t fyd_tipo;
    uint32_t fyd_flags;
    uint64_t fyd_offset;
    uint64_t fyd_vaddr;
    uint64_t fyd_paddr;
    uint64_t fyd_filesz;
    uint64_t fyd_memsz;
    uint64_t fyd_align;
} FydElf64Phdr;                 /* 56 bytes */

typedef struct {
    int64_t  fyd_tag;
    uint64_t fyd_val;
} FydElf64Dyn;                  /* 16 bytes */

typedef struct {
    uint64_t fyd_offset;
    uint64_t fyd_info;
    int64_t  fyd_addend;
} FydElf64Rela;                 /* 24 bytes */

#define FYD_ELF_MAX_SEGMENTOS 16

typedef struct {
    uint16_t fyd_tipo;                    /* ET_EXEC ou ET_DYN          */
    uint64_t fyd_entrada;                 /* ja com a base aplicada     */
    uint64_t fyd_base;                    /* base de carga (0 = EXEC)   */
    uint64_t fyd_vaddr_min;               /* menor vaddr (com base)     */
    uint64_t fyd_vaddr_max;               /* maior fim (com base)      */
    uint32_t fyd_num_segmentos;
    FydElf64Phdr fyd_segmentos[FYD_ELF_MAX_SEGMENTOS]; /* so PT_LOAD    */
    uint64_t fyd_dinamico_vaddr;          /* PT_DYNAMIC (com base) ou 0 */
    uint64_t fyd_dinamico_tamanho;
    uint32_t fyd_num_relocacoes;          /* RELATIVE encontradas       */
} FydElfInfo;

/* Analisa e valida um ELF64 em memoria. base_desejada so vale para ET_DYN
 * (para ET_EXEC passe 0; a base e a do proprio arquivo). Retorna FYD_OK ou
 * erro negativo. Nao aloca nada; info recebe copias dos PT_LOAD. */
int fyd_elf_analisar(const uint8_t *fyd_buf, uint64_t fyd_tam,
                     uint64_t fyd_base_desejada, FydElfInfo *fyd_info);

/* Carrega os PT_LOAD num buffer plano ja mapeado (destino corresponde ao
 * endereco virtual fyd_dest_vaddr), zera o BSS (memsz > filesz) e aplica
 * relocacoes R_X86_64_RELATIVE. E o nucleo testavel no host; o caminho do
 * kernel usa a mesma logica pagina a pagina. */
int fyd_elf_carregar_memoria(const uint8_t *fyd_buf, uint64_t fyd_tam,
                             const FydElfInfo *fyd_info,
                             uint8_t *fyd_dest, uint64_t fyd_dest_vaddr,
                             uint64_t fyd_dest_tam);

/* --------------------------------------------------------------------------
 * Processo
 * ------------------------------------------------------------------------ */
#define FYD_PROC_LIVRE     0
#define FYD_PROC_PRONTO    1
#define FYD_PROC_EXECUTANDO 2
#define FYD_PROC_TERMINADO 3

#define FYD_PROC_MAX_REGIOES 20   /* PT_LOAD (16) + pilha + folga */

typedef struct {
    uint64_t fyd_inicio;          /* inclusivo */
    uint64_t fyd_fim;             /* exclusivo */
    uint32_t fyd_flags;           /* PF_R/PF_W/PF_X */
} FydRegiaoUsuario;

typedef struct {
    uint32_t fyd_pid;
    uint32_t fyd_estado;
    int32_t  fyd_codigo_saida;
    uint64_t fyd_cr3;             /* PML4 propria (fisico = virtual id.) */
    uint64_t fyd_entrada;
    uint64_t fyd_rsp_usuario;
    uint64_t fyd_rsp_kernel;      /* topo da pilha de kernel do processo */
    uint32_t fyd_num_regioes;
    FydRegiaoUsuario fyd_regioes[FYD_PROC_MAX_REGIOES];
    char     fyd_nome[32];
} FydProcesso;

/* O ponteiro [ptr, ptr+tam) esta inteiro dentro de uma regiao do processo
 * com a permissao pedida (PF_R para leitura do kernel, PF_W para escrita)?
 * E a barreira que impede syscall de virar leitura/escrita no kernel. */
int fyd_ptr_usuario_valido(const FydProcesso *fyd_proc, uint64_t fyd_ptr,
                           uint64_t fyd_tam, uint32_t fyd_permissao);

/* Monta a pilha inicial no buffer [base, base+tam) e devolve o rsp inicial
 * (endereco virtual correspondente a fyd_topo_vaddr). Convencao documentada
 * em USERLAND.md: argc, argv[], NULL, envp NULL, auxv AT_ENTRY/AT_PAGESZ/
 * AT_NULL, com o nome do programa como argv[0]. Retorna 0 se nao couber. */
uint64_t fyd_montar_pilha_inicial(uint8_t *fyd_base, uint64_t fyd_tam,
                                  uint64_t fyd_topo_vaddr,
                                  const char *fyd_nome,
                                  uint64_t fyd_entrada);

/* --------------------------------------------------------------------------
 * Despacho de syscalls — nucleo puro, testavel no host com operacoes falsas.
 * O kernel liga as operacoes reais (serial/terminal, timer, FAT32).
 * ------------------------------------------------------------------------ */
typedef struct {
    /* Escreve no terminal (fd 1/2). Retorna bytes escritos ou erro. */
    int64_t (*fyd_escrever_terminal)(void *fyd_ctx, const uint8_t *fyd_buf,
                                     uint64_t fyd_tam);
    uint64_t (*fyd_ticks)(void *fyd_ctx);
    /* Arquivos: fd ja no espaco do usuario (>= 3). */
    int64_t (*fyd_abrir)(void *fyd_ctx, const char *fyd_caminho,
                         uint64_t fyd_flags);
    int64_t (*fyd_ler_arquivo)(void *fyd_ctx, int64_t fyd_fd,
                               uint8_t *fyd_buf, uint64_t fyd_tam);
    int64_t (*fyd_fechar)(void *fyd_ctx, int64_t fyd_fd);
    /* Le um byte do endereco virtual do usuario (ja validado por regiao).
     * No host, le do buffer de teste; no kernel, dereferencia direto —
     * o CR3 do processo continua ativo durante a syscall. */
    uint8_t (*fyd_ler_byte_usuario)(void *fyd_ctx, uint64_t fyd_vaddr);
    void (*fyd_escrever_byte_usuario)(void *fyd_ctx, uint64_t fyd_vaddr,
                                      uint8_t fyd_valor);
    void *fyd_ctx;
} FydSyscallOps;

/* Executa uma syscall. Para FYD_SYS_SAIR marca o processo como terminado,
 * guarda o codigo e retorna FYD_SYS_SAIR (o chamador nao volta ao usuario). */
int64_t fyd_syscall_despachar(FydProcesso *fyd_proc, const FydSyscallOps *fyd_ops,
                              uint64_t fyd_numero, uint64_t fyd_a1,
                              uint64_t fyd_a2, uint64_t fyd_a3);

/* --------------------------------------------------------------------------
 * API do kernel (implementada so fora do host; ver USERLAND.md p/ integrar)
 * ------------------------------------------------------------------------ */
#ifndef FYD_USERLAND_HOST
/* Prepara o modulo: reserva no PMM a regiao do kernel (0..26 MiB — o PMM
 * hoje so reserva 2 MiB e entregaria paginas dentro do BSS!), instala a
 * entrada de syscall propria no LSTAR. Chamar uma vez, depois de
 * gdt_init/idt_init/pmm_inicializar/configurar_syscall_64. */
int fyd_userland_inicializar(void);

/* Saida do terminal do usuario: por padrao serial COM1 (visivel no log do
 * QEMU). O desktop pode registrar aqui o terminal grafico. */
typedef void (*FydSaidaTerminal)(const char *fyd_texto, uint64_t fyd_tam);
void fyd_userland_definir_saida(FydSaidaTerminal fyd_saida);

/* Carrega e executa um ELF em memoria em ring 3, de forma sincrona, ate o
 * processo chamar sair(). Retorna FYD_OK e o codigo em *fyd_codigo_saida,
 * ou erro negativo sem ter entrado em ring 3. */
int fyd_userland_executar_elf(const uint8_t *fyd_buf, uint64_t fyd_tam,
                              const char *fyd_nome, int32_t *fyd_codigo_saida);

/* Idem, lendo o arquivo do FAT32 (limite FYD_ELF_MAX_BYTES). */
int fyd_userland_executar_arquivo(const char *fyd_caminho,
                                  int32_t *fyd_codigo_saida);

/* Processo em execucao agora (ou NULL). Para auditoria/fydelisbot. */
const FydProcesso *fyd_userland_processo_atual(void);
#endif /* !FYD_USERLAND_HOST */

#endif /* FYD_USERLAND_H */
