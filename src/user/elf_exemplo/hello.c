/* ============================================================================
 * FydelisTechOS — primeiro aplicativo ELF de usuario (ring 3)
 * Autor e criador: Adiel Santos Fontes (fyd_). Gemini — mentor.
 * Muse — coautor/bancada.
 *
 * Sem libc: fala direto com o kernel pelas syscalls de USERLAND.md
 * (instrucao SYSCALL, numeros FYD_SYS_*). E um PIE (ET_DYN): o carregador
 * o coloca em 0x100000000, acima do kernel, com CR3 proprio.
 *
 * Com -DFYD_HOST_LINUX os numeros viram os do Linux (write=1, getpid=39,
 * exit=60) so para provar a logica do app rodando no hospedeiro; o binario
 * do FydelisTechOS e o sem essa definicao.
 * ========================================================================== */
#include <stdint.h>

#ifdef FYD_HOST_LINUX
#define FYD_SYS_ESCREVER 1
#define FYD_SYS_TICKS    96   /* gettimeofday nao; so nao usado no host */
#define FYD_SYS_SAIR     60
#define FYD_SYS_GETPID   39
#else
#define FYD_SYS_ESCREVER 0x20
#define FYD_SYS_TICKS    0x23
#define FYD_SYS_SAIR     0x30
#define FYD_SYS_GETPID   0x33
#endif

static int64_t fyd_syscall3(uint64_t fyd_num, uint64_t fyd_a1,
                            uint64_t fyd_a2, uint64_t fyd_a3) {
    int64_t fyd_ret;
    __asm__ volatile("syscall"
                     : "=a"(fyd_ret)
                     : "a"(fyd_num), "D"(fyd_a1), "S"(fyd_a2), "d"(fyd_a3)
                     : "rcx", "r11", "memory");
    return fyd_ret;
}

static uint64_t fyd_tam(const char *fyd_s) {
    uint64_t fyd_n = 0;
    while (fyd_s[fyd_n]) fyd_n++;
    return fyd_n;
}
static void fyd_imprimir(const char *fyd_s) {
    fyd_syscall3(FYD_SYS_ESCREVER, 1, (uint64_t)(uintptr_t)fyd_s,
                 fyd_tam(fyd_s));
}
static void fyd_imprimir_numero(uint64_t fyd_v) {
    char fyd_buf[24];
    int fyd_i = (int)sizeof(fyd_buf) - 1;
    fyd_buf[fyd_i] = 0;
    if (fyd_v == 0) fyd_buf[--fyd_i] = '0';
    while (fyd_v) {
        fyd_buf[--fyd_i] = (char)('0' + (fyd_v % 10));
        fyd_v /= 10;
    }
    fyd_imprimir(fyd_buf + fyd_i);
}

/* Ponteiro para texto: num PIE isto gera relocacao R_X86_64_RELATIVE,
 * que o carregador do kernel aplica — prova de que a relocacao funciona. */
static const char *volatile fyd_mensagem =
    "Ola do userland do FydelisTechOS! Rodando em ring 3, fora do kernel.\n";

void _start(void) {
    /* argc/argv estao na pilha (ver USERLAND.md); este exemplo nao os le. */
    fyd_imprimir(fyd_mensagem);
    fyd_imprimir("pid = ");
    fyd_imprimir_numero((uint64_t)fyd_syscall3(FYD_SYS_GETPID, 0, 0, 0));
    fyd_imprimir("\n");
#ifndef FYD_HOST_LINUX
    fyd_imprimir("ticks = ");
    fyd_imprimir_numero((uint64_t)fyd_syscall3(FYD_SYS_TICKS, 0, 0, 0));
    fyd_imprimir("\n");
#endif
    fyd_syscall3(FYD_SYS_SAIR, 42, 0, 0);
    for (;;) { }   /* sair() nunca retorna; se voltar, nao cair no vazio */
}
