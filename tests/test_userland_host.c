/* ============================================================================
 * FydelisTechOS — teste hospedado do userland (parser ELF + syscalls)
 * Autor: Adiel Santos Fontes (fyd_). Muse — coautor/bancada.
 *
 * Compilar e rodar (da raiz do projeto):
 *   sh src/user/elf_exemplo/build.sh
 *   gcc -O1 -g -Wall -Wextra -DFYD_USERLAND_HOST -I include \
 *       tests/test_userland_host.c src/core/userland/fyd_userland.c \
 *       -o /tmp/test_userland_host
 *   /tmp/test_userland_host src/user/elf_exemplo/hello.elf
 * ========================================================================== */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "core/fyd_userland.h"

static int fyd_total, fyd_falhas;
#define VERIFICA(cond, nome) do { \
    fyd_total++; \
    if (cond) printf("  ok   %s\n", nome); \
    else { printf("  FALHA %s (linha %d)\n", nome, __LINE__); fyd_falhas++; } \
} while (0)

/* ------------------------------------------------- ELF sintetico em memoria */
static void poe_u16(uint8_t *p, uint16_t v) { memcpy(p, &v, 2); }
static void poe_u32(uint8_t *p, uint32_t v) { memcpy(p, &v, 4); }
static void poe_u64(uint8_t *p, uint64_t v) { memcpy(p, &v, 8); }
static uint64_t pega_u64(const uint8_t *p) { uint64_t v; memcpy(&v, p, 8); return v; }

/* Monta: cabecalho + 2 phdr (LOAD RX, LOAD RW com BSS) + codigo/dados.
 * tipo ET_EXEC usa vaddr_base; ET_DYN usa 0. Retorna tamanho. */
static uint64_t monta_elf(uint8_t *buf, uint16_t tipo, uint64_t vaddr_base,
                          int com_interp) {
    memset(buf, 0, 8192);
    buf[0] = 0x7F; buf[1] = 'E'; buf[2] = 'L'; buf[3] = 'F';
    buf[4] = 2; buf[5] = 1; buf[6] = 1;
    poe_u16(buf + 16, tipo);
    poe_u16(buf + 18, 0x3E);
    poe_u32(buf + 20, 1);
    poe_u64(buf + 24, vaddr_base + 0x1000);       /* entrada */
    poe_u64(buf + 32, 64);                        /* phoff */
    poe_u16(buf + 52, 64);
    poe_u16(buf + 54, 56);
    poe_u16(buf + 56, com_interp ? 3 : 2);
    uint8_t *ph = buf + 64;
    /* LOAD RX: offset 0x1000, vaddr +0x1000, filesz 16, memsz 16 */
    poe_u32(ph + 0, 1); poe_u32(ph + 4, 5);
    poe_u64(ph + 8, 0x1000); poe_u64(ph + 16, vaddr_base + 0x1000);
    poe_u64(ph + 32, 16); poe_u64(ph + 40, 16); poe_u64(ph + 48, 0x1000);
    /* LOAD RW: offset 0x2000, vaddr +0x2000, filesz 8, memsz 64 (BSS) */
    ph += 56;
    poe_u32(ph + 0, 1); poe_u32(ph + 4, 6);
    poe_u64(ph + 8, 0x2000); poe_u64(ph + 16, vaddr_base + 0x2000);
    poe_u64(ph + 32, 8); poe_u64(ph + 40, 64); poe_u64(ph + 48, 0x1000);
    if (com_interp) {
        ph += 56;
        poe_u32(ph + 0, 3); poe_u32(ph + 4, 4);
        poe_u64(ph + 8, 0x300); poe_u64(ph + 16, vaddr_base + 0x300);
        poe_u64(ph + 32, 8); poe_u64(ph + 40, 8); poe_u64(ph + 48, 1);
    }
    memset(buf + 0x1000, 0x90, 16);               /* "codigo" */
    memcpy(buf + 0x2000, "FYD_DATA", 8);
    return 0x2008;
}

/* ET_DYN com PT_DYNAMIC + 1 relocacao RELATIVE apontando p/ o segmento RW. */
static uint64_t monta_elf_dyn_reloc(uint8_t *buf) {
    uint64_t tam = monta_elf(buf, FYD_ET_DYN, 0, 0);
    poe_u16(buf + 56, 3);
    uint8_t *ph = buf + 64 + 2 * 56;
    poe_u32(ph + 0, 2); poe_u32(ph + 4, 6);       /* PT_DYNAMIC */
    poe_u64(ph + 8, 0x2100); poe_u64(ph + 16, 0x2100);
    poe_u64(ph + 32, 64); poe_u64(ph + 40, 64); poe_u64(ph + 48, 8);
    /* estende o LOAD RW para cobrir dynamic (0x2100) e rela (0x2200) */
    uint8_t *rw = buf + 64 + 56;
    poe_u64(rw + 32, 0x300); poe_u64(rw + 40, 0x300);
    uint8_t *dyn = buf + 0x2100;
    poe_u64(dyn + 0, 7);   poe_u64(dyn + 8, 0x2200);   /* DT_RELA */
    poe_u64(dyn + 16, 8);  poe_u64(dyn + 24, 24);      /* DT_RELASZ */
    poe_u64(dyn + 32, 9);  poe_u64(dyn + 40, 24);      /* DT_RELAENT */
    poe_u64(dyn + 48, 0);  poe_u64(dyn + 56, 0);       /* DT_NULL */
    uint8_t *rela = buf + 0x2200;
    poe_u64(rela + 0, 0x2000);                          /* alvo */
    poe_u64(rela + 8, 8);                               /* RELATIVE */
    poe_u64(rela + 16, 0x2000);                         /* addend */
    (void)tam;
    return 0x2300;
}

/* ------------------------------------------------------- ops falsas */
typedef struct {
    uint8_t *mem; uint64_t base;          /* memoria do "usuario" */
    char terminal[512]; uint64_t terminal_tam;
    const char *arquivo;                  /* conteudo do arquivo falso */
    uint64_t arquivo_pos;
    char caminho_aberto[128];
} CtxFalso;
static int64_t op_terminal(void *ctx, const uint8_t *buf, uint64_t tam) {
    CtxFalso *c = ctx;
    memcpy(c->terminal + c->terminal_tam, buf, tam);
    c->terminal_tam += tam; c->terminal[c->terminal_tam] = 0;
    return (int64_t)tam;
}
static uint64_t op_ticks(void *ctx) { (void)ctx; return 123456; }
static int64_t op_abrir(void *ctx, const char *caminho, uint64_t flags) {
    CtxFalso *c = ctx; (void)flags;
    snprintf(c->caminho_aberto, sizeof(c->caminho_aberto), "%s", caminho);
    c->arquivo_pos = 0;
    return strcmp(caminho, "/fyd/dados/teste.txt") == 0 ? 3 : FYD_ERR_NAO_ACHOU;
}
static int64_t op_ler(void *ctx, int64_t fd, uint8_t *buf, uint64_t tam) {
    CtxFalso *c = ctx;
    if (fd != 3) return FYD_ERR_INVALIDO;
    uint64_t disp = strlen(c->arquivo) - c->arquivo_pos;
    if (tam > disp) tam = disp;
    memcpy(buf, c->arquivo + c->arquivo_pos, tam);
    c->arquivo_pos += tam;
    return (int64_t)tam;
}
static int64_t op_fechar(void *ctx, int64_t fd) {
    (void)ctx; return fd == 3 ? 0 : FYD_ERR_INVALIDO;
}
static uint8_t op_ler_byte(void *ctx, uint64_t vaddr) {
    CtxFalso *c = ctx; return c->mem[vaddr - c->base];
}
static void op_escrever_byte(void *ctx, uint64_t vaddr, uint8_t v) {
    CtxFalso *c = ctx; c->mem[vaddr - c->base] = v;
}

int main(int argc, char **argv) {
    static uint8_t buf[16384];
    FydElfInfo info;

    printf("== parser ELF ==\n");
    uint64_t tam = monta_elf(buf, FYD_ET_EXEC, FYD_USUARIO_BASE, 0);
    VERIFICA(fyd_elf_analisar(buf, tam, 0, &info) == FYD_OK,
             "ET_EXEC acima de 4 GiB aceito");
    VERIFICA(info.fyd_entrada == FYD_USUARIO_BASE + 0x1000 &&
             info.fyd_num_segmentos == 2, "entrada e segmentos certos");

    tam = monta_elf(buf, FYD_ET_EXEC, 0x400000, 0);
    VERIFICA(fyd_elf_analisar(buf, tam, 0, &info) == FYD_ERR_NAO_EXEC,
             "ET_EXEC classico em 0x400000 recusado (colide com kernel)");

    tam = monta_elf(buf, FYD_ET_DYN, 0, 1);
    VERIFICA(fyd_elf_analisar(buf, tam, FYD_USUARIO_BASE, &info) ==
             FYD_ERR_NAO_EXEC, "PT_INTERP recusado (sem ld.so ainda)");

    tam = monta_elf(buf, FYD_ET_EXEC, FYD_USUARIO_BASE, 0);
    buf[1] = 'X';
    VERIFICA(fyd_elf_analisar(buf, tam, 0, &info) == FYD_ERR_NAO_EXEC,
             "magic errado recusado");
    buf[1] = 'E';
    VERIFICA(fyd_elf_analisar(buf, 100, 0, &info) == FYD_ERR_NAO_EXEC,
             "arquivo truncado recusado");
    poe_u64(buf + 24, FYD_USUARIO_BASE + 0x2000);   /* entrada no RW */
    VERIFICA(fyd_elf_analisar(buf, tam, 0, &info) == FYD_ERR_NAO_EXEC,
             "entrada fora de segmento executavel recusada");

    printf("== carregador em memoria + relocacao ==\n");
    tam = monta_elf_dyn_reloc(buf);
    VERIFICA(fyd_elf_analisar(buf, tam, FYD_USUARIO_BASE, &info) == FYD_OK,
             "ET_DYN com RELATIVE aceito");
    VERIFICA(info.fyd_num_relocacoes == 1 &&
             info.fyd_entrada == FYD_USUARIO_BASE + 0x1000,
             "base aplicada na entrada, 1 relocacao");
    static uint8_t dest[0x4000];
    memset(dest, 0xAA, sizeof(dest));
    VERIFICA(fyd_elf_carregar_memoria(buf, tam, &info, dest,
                                      FYD_USUARIO_BASE, sizeof(dest)) == FYD_OK,
             "carga em memoria ok");
    VERIFICA(dest[0x1000] == 0x90 && memcmp(dest + 0x2000, "FYD_DATA", 8) != 0,
             "codigo copiado; alvo da relocacao sobrescrito");
    VERIFICA(pega_u64(dest + 0x2000) == FYD_USUARIO_BASE + 0x2000,
             "RELATIVE = base + addend");
    /* BSS: segmento RW do teste simples */
    tam = monta_elf(buf, FYD_ET_EXEC, FYD_USUARIO_BASE, 0);
    fyd_elf_analisar(buf, tam, 0, &info);
    memset(dest, 0xAA, sizeof(dest));
    fyd_elf_carregar_memoria(buf, tam, &info, dest, FYD_USUARIO_BASE,
                             sizeof(dest));
    VERIFICA(memcmp(dest + 0x2000, "FYD_DATA", 8) == 0 &&
             dest[0x2008] == 0 && dest[0x203F] == 0,
             "dados copiados e BSS zerado");

    printf("== pilha inicial ==\n");
    static uint8_t pilha[4096];
    uint64_t rsp = fyd_montar_pilha_inicial(pilha, sizeof(pilha),
                                            FYD_PILHA_TOPO, "hello",
                                            FYD_USUARIO_BASE + 0x1000);
    uint64_t off = rsp - (FYD_PILHA_TOPO - sizeof(pilha));
    VERIFICA(rsp != 0 && (rsp % 16) == 0, "rsp alinhado em 16");
    VERIFICA(pega_u64(pilha + off) == 1, "argc = 1");
    uint64_t argv0 = pega_u64(pilha + off + 8);
    VERIFICA(strcmp((char *)pilha + (argv0 - (FYD_PILHA_TOPO - sizeof(pilha))),
                    "hello") == 0, "argv[0] = nome");
    VERIFICA(pega_u64(pilha + off + 32) == 9 &&
             pega_u64(pilha + off + 40) == FYD_USUARIO_BASE + 0x1000,
             "auxv AT_ENTRY certo");

    printf("== syscalls simuladas ==\n");
    static uint8_t mem_usuario[0x4000];
    memset(mem_usuario, 0, sizeof(mem_usuario));
    memcpy(mem_usuario + 0x2000, "oi do usuario\n", 14);
    memcpy(mem_usuario + 0x2100, "/fyd/dados/teste.txt", 21);
    FydProcesso proc; memset(&proc, 0, sizeof(proc));
    proc.fyd_pid = 7; proc.fyd_estado = FYD_PROC_EXECUTANDO;
    proc.fyd_num_regioes = 2;
    proc.fyd_regioes[0].fyd_inicio = FYD_USUARIO_BASE + 0x1000;
    proc.fyd_regioes[0].fyd_fim = FYD_USUARIO_BASE + 0x2000;
    proc.fyd_regioes[0].fyd_flags = FYD_PF_R | FYD_PF_X;
    proc.fyd_regioes[1].fyd_inicio = FYD_USUARIO_BASE + 0x2000;
    proc.fyd_regioes[1].fyd_fim = FYD_USUARIO_BASE + 0x4000;
    proc.fyd_regioes[1].fyd_flags = FYD_PF_R | FYD_PF_W;
    CtxFalso ctx; memset(&ctx, 0, sizeof(ctx));
    ctx.mem = mem_usuario; ctx.base = FYD_USUARIO_BASE;
    ctx.arquivo = "conteudo do arquivo";
    FydSyscallOps ops = { op_terminal, op_ticks, op_abrir, op_ler,
                          op_fechar, op_ler_byte, op_escrever_byte, &ctx };

    int64_t r = fyd_syscall_despachar(&proc, &ops, FYD_SYS_ESCREVER, 1,
                                      FYD_USUARIO_BASE + 0x2000, 14);
    VERIFICA(r == 14 && strcmp(ctx.terminal, "oi do usuario\n") == 0,
             "escrever(1) chega ao terminal");
    r = fyd_syscall_despachar(&proc, &ops, FYD_SYS_ESCREVER, 1, 0x1000, 14);
    VERIFICA(r == FYD_ERR_SEM_PERM,
             "escrever com ponteiro do kernel recusado");
    r = fyd_syscall_despachar(&proc, &ops, FYD_SYS_ESCREVER, 1,
                              FYD_USUARIO_BASE + 0x3FF0, 0x100);
    VERIFICA(r == FYD_ERR_SEM_PERM,
             "escrever cruzando o fim da regiao recusado");
    VERIFICA(fyd_syscall_despachar(&proc, &ops, FYD_SYS_GETPID, 0, 0, 0) == 7,
             "getpid");
    VERIFICA(fyd_syscall_despachar(&proc, &ops, FYD_SYS_TICKS, 0, 0, 0) == 123456,
             "ticks");
    r = fyd_syscall_despachar(&proc, &ops, FYD_SYS_ABRIR,
                              FYD_USUARIO_BASE + 0x2100, 0, 0);
    VERIFICA(r == 3 && strcmp(ctx.caminho_aberto, "/fyd/dados/teste.txt") == 0,
             "abrir devolve fd 3 com caminho copiado");
    r = fyd_syscall_despachar(&proc, &ops, FYD_SYS_LER, 3,
                              FYD_USUARIO_BASE + 0x2200, 8);
    VERIFICA(r == 8 && memcmp(mem_usuario + 0x2200, "conteudo", 8) == 0,
             "ler arquivo para a memoria do usuario");
    r = fyd_syscall_despachar(&proc, &ops, FYD_SYS_LER, 3,
                              FYD_USUARIO_BASE + 0x1000, 8);
    VERIFICA(r == FYD_ERR_SEM_PERM,
             "ler para regiao somente-leitura recusado");
    VERIFICA(fyd_syscall_despachar(&proc, &ops, FYD_SYS_FECHAR, 3, 0, 0) == 0,
             "fechar");
    VERIFICA(fyd_syscall_despachar(&proc, &ops, 0x7F, 0, 0, 0) ==
             FYD_ERR_INVALIDO, "syscall desconhecida = erro");
    r = fyd_syscall_despachar(&proc, &ops, FYD_SYS_SAIR, 42, 0, 0);
    VERIFICA(r == FYD_SYS_SAIR && proc.fyd_estado == FYD_PROC_TERMINADO &&
             proc.fyd_codigo_saida == 42, "sair marca terminado com codigo");

    if (argc > 1) {
        printf("== hello.elf real (%s) ==\n", argv[1]);
        FILE *f = fopen(argv[1], "rb");
        VERIFICA(f != NULL, "arquivo abre");
        if (f) {
            static uint8_t elf[1 << 20];
            uint64_t n = fread(elf, 1, sizeof(elf), f);
            fclose(f);
            VERIFICA(fyd_elf_analisar(elf, n, FYD_USUARIO_BASE, &info) == FYD_OK,
                     "hello.elf aceito pelo carregador");
            VERIFICA(info.fyd_tipo == FYD_ET_DYN && info.fyd_num_relocacoes >= 1,
                     "hello e PIE com relocacao RELATIVE");
            uint64_t span = info.fyd_vaddr_max - FYD_USUARIO_BASE;
            uint8_t *d = malloc(span);
            memset(d, 0xAA, span);
            VERIFICA(fyd_elf_carregar_memoria(elf, n, &info, d,
                                              FYD_USUARIO_BASE, span) == FYD_OK,
                     "hello carregado em memoria");
            /* a relocacao do ponteiro da mensagem aponta para dentro */
            int reloc_ok = 0;
            for (uint64_t i = 0; i + 8 <= span; i += 8) {
                uint64_t v = pega_u64(d + i);
                if (v > FYD_USUARIO_BASE && v < info.fyd_vaddr_max &&
                    memcmp(d + (v - FYD_USUARIO_BASE), "Ola do userland", 15) == 0)
                    reloc_ok = 1;
            }
            VERIFICA(reloc_ok, "ponteiro da mensagem relocado p/ o texto");
            free(d);
        }
    }

    printf("\n%d verificacoes, %d falhas\n", fyd_total, fyd_falhas);
    return fyd_falhas ? 1 : 0;
}
