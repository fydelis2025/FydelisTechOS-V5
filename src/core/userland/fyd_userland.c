/* ============================================================================
 * FydelisTechOS — Userland: ELF64 + processo ring 3 + syscalls
 * Autor e criador: Adiel Santos Fontes (fyd_). Gemini — mentor.
 * Muse — coautor/bancada. Ver USERLAND.md para o contrato completo.
 *
 * Parte 1 (pura): parser/validador ELF, carregador em memoria, pilha
 *   inicial, validacao de ponteiro e despacho de syscalls. Roda igual no
 *   host (tests/test_userland_host.c) e no kernel freestanding.
 * Parte 2 (kernel, fora de FYD_USERLAND_HOST): tabelas de pagina por
 *   processo, entrada ring 3 via iretq, entrada SYSCALL propria.
 * ========================================================================== */
#include "core/fyd_userland.h"

/* ---------------------------------------------------------------- helpers */
static uint16_t fyd_ler_u16(const uint8_t *fyd_p) {
    return (uint16_t)(fyd_p[0] | ((uint16_t)fyd_p[1] << 8));
}
static uint32_t fyd_ler_u32(const uint8_t *fyd_p) {
    return (uint32_t)fyd_p[0] | ((uint32_t)fyd_p[1] << 8) |
           ((uint32_t)fyd_p[2] << 16) | ((uint32_t)fyd_p[3] << 24);
}
static uint64_t fyd_ler_u64(const uint8_t *fyd_p) {
    uint64_t fyd_v = 0;
    for (int fyd_i = 7; fyd_i >= 0; fyd_i--)
        fyd_v = (fyd_v << 8) | fyd_p[fyd_i];
    return fyd_v;
}
static void fyd_escrever_u64(uint8_t *fyd_p, uint64_t fyd_v) {
    for (int fyd_i = 0; fyd_i < 8; fyd_i++) {
        fyd_p[fyd_i] = (uint8_t)(fyd_v & 0xFF);
        fyd_v >>= 8;
    }
}
static void fyd_zerar(void *fyd_dest, uint64_t fyd_tam) {
    uint8_t *fyd_d = (uint8_t *)fyd_dest;
    for (uint64_t fyd_i = 0; fyd_i < fyd_tam; fyd_i++) fyd_d[fyd_i] = 0;
}
static void fyd_copiar(void *fyd_dest, const void *fyd_orig, uint64_t fyd_tam) {
    uint8_t *fyd_d = (uint8_t *)fyd_dest;
    const uint8_t *fyd_o = (const uint8_t *)fyd_orig;
    for (uint64_t fyd_i = 0; fyd_i < fyd_tam; fyd_i++) fyd_d[fyd_i] = fyd_o[fyd_i];
}
static uint64_t fyd_texto_tam(const char *fyd_s, uint64_t fyd_max) {
    uint64_t fyd_n = 0;
    if (!fyd_s) return 0;
    while (fyd_n < fyd_max && fyd_s[fyd_n]) fyd_n++;
    return fyd_n;
}
/* [inicio, inicio+tam) dentro de [0, limite) sem overflow? */
static int fyd_intervalo_ok(uint64_t fyd_inicio, uint64_t fyd_tam,
                            uint64_t fyd_limite) {
    return fyd_inicio <= fyd_limite && fyd_tam <= fyd_limite - fyd_inicio;
}

/* ------------------------------------------------------------ ELF: analise */
/* Converte vaddr (com base) em offset de arquivo usando os PT_LOAD. */
static int fyd_vaddr_para_offset(const FydElfInfo *fyd_info, uint64_t fyd_vaddr,
                                 uint64_t fyd_tam, uint64_t *fyd_offset) {
    for (uint32_t fyd_i = 0; fyd_i < fyd_info->fyd_num_segmentos; fyd_i++) {
        const FydElf64Phdr *fyd_s = &fyd_info->fyd_segmentos[fyd_i];
        if (fyd_vaddr >= fyd_s->fyd_vaddr &&
            fyd_intervalo_ok(fyd_vaddr - fyd_s->fyd_vaddr, fyd_tam,
                             fyd_s->fyd_filesz)) {
            *fyd_offset = fyd_s->fyd_offset + (fyd_vaddr - fyd_s->fyd_vaddr);
            return 1;
        }
    }
    return 0;
}

int fyd_elf_analisar(const uint8_t *fyd_buf, uint64_t fyd_tam,
                     uint64_t fyd_base_desejada, FydElfInfo *fyd_info) {
    if (!fyd_buf || !fyd_info || fyd_tam < 64) return FYD_ERR_NAO_EXEC;
    fyd_zerar(fyd_info, sizeof(*fyd_info));

    /* e_ident: magic, ELFCLASS64, little-endian, versao atual, SysV. */
    if (fyd_buf[0] != 0x7F || fyd_buf[1] != 'E' || fyd_buf[2] != 'L' ||
        fyd_buf[3] != 'F')
        return FYD_ERR_NAO_EXEC;
    if (fyd_buf[4] != 2 /* 64-bit */ || fyd_buf[5] != 1 /* LE */ ||
        fyd_buf[6] != 1 /* EV_CURRENT */)
        return FYD_ERR_NAO_EXEC;

    uint16_t fyd_tipo = fyd_ler_u16(fyd_buf + 16);
    uint16_t fyd_maquina = fyd_ler_u16(fyd_buf + 18);
    uint64_t fyd_entrada = fyd_ler_u64(fyd_buf + 24);
    uint64_t fyd_phoff = fyd_ler_u64(fyd_buf + 32);
    uint16_t fyd_phentsize = fyd_ler_u16(fyd_buf + 54);
    uint16_t fyd_phnum = fyd_ler_u16(fyd_buf + 56);

    if (fyd_tipo != FYD_ET_EXEC && fyd_tipo != FYD_ET_DYN)
        return FYD_ERR_NAO_EXEC;
    if (fyd_maquina != 0x3E /* EM_X86_64 */) return FYD_ERR_NAO_EXEC;
    if (fyd_phentsize != 56 || fyd_phnum == 0 || fyd_phnum > 64)
        return FYD_ERR_NAO_EXEC;
    if (!fyd_intervalo_ok(fyd_phoff, (uint64_t)fyd_phnum * 56, fyd_tam))
        return FYD_ERR_NAO_EXEC;

    uint64_t fyd_base = (fyd_tipo == FYD_ET_DYN) ? fyd_base_desejada : 0;
    if (fyd_tipo == FYD_ET_DYN &&
        (fyd_base < FYD_USUARIO_BASE || (fyd_base & (FYD_PAGINA - 1))))
        return FYD_ERR_NAO_EXEC;   /* PIE sempre acima do kernel, alinhado */

    fyd_info->fyd_tipo = fyd_tipo;
    fyd_info->fyd_base = fyd_base;
    fyd_info->fyd_vaddr_min = ~0ULL;
    uint64_t fyd_total_mem = 0;
    int fyd_entrada_executavel = 0;

    for (uint32_t fyd_i = 0; fyd_i < fyd_phnum; fyd_i++) {
        const uint8_t *fyd_p = fyd_buf + fyd_phoff + (uint64_t)fyd_i * 56;
        uint32_t fyd_ptipo = fyd_ler_u32(fyd_p + 0);
        uint32_t fyd_pflags = fyd_ler_u32(fyd_p + 4);
        uint64_t fyd_offset = fyd_ler_u64(fyd_p + 8);
        uint64_t fyd_vaddr = fyd_ler_u64(fyd_p + 16);
        uint64_t fyd_filesz = fyd_ler_u64(fyd_p + 32);
        uint64_t fyd_memsz = fyd_ler_u64(fyd_p + 40);
        uint64_t fyd_align = fyd_ler_u64(fyd_p + 48);

        if (fyd_ptipo == FYD_PT_INTERP)
            return FYD_ERR_NAO_EXEC;  /* precisa de ld.so: fase da libc */
        if (fyd_ptipo == FYD_PT_DYNAMIC) {
            if (!fyd_intervalo_ok(fyd_offset, fyd_filesz, fyd_tam) ||
                (fyd_filesz % 16) != 0)
                return FYD_ERR_NAO_EXEC;
            fyd_info->fyd_dinamico_vaddr = fyd_base + fyd_vaddr;
            fyd_info->fyd_dinamico_tamanho = fyd_filesz;
            continue;
        }
        if (fyd_ptipo != FYD_PT_LOAD) continue;   /* NOTE/GNU_* ignorados */
        if (fyd_info->fyd_num_segmentos >= FYD_ELF_MAX_SEGMENTOS)
            return FYD_ERR_NAO_EXEC;
        if (fyd_memsz == 0) continue;
        if (fyd_filesz > fyd_memsz) return FYD_ERR_NAO_EXEC;
        if (!fyd_intervalo_ok(fyd_offset, fyd_filesz, fyd_tam))
            return FYD_ERR_NAO_EXEC;
        if (fyd_align > 1) {
            if (fyd_align & (fyd_align - 1)) return FYD_ERR_NAO_EXEC;
            if ((fyd_vaddr % fyd_align) != (fyd_offset % fyd_align))
                return FYD_ERR_NAO_EXEC;
        }
        uint64_t fyd_vaddr_final = fyd_base + fyd_vaddr;
        if (fyd_vaddr_final < fyd_base) return FYD_ERR_NAO_EXEC; /* overflow */
        /* Nunca por cima do kernel identidade (0..4 GiB) nem fora do
         * canonico baixo. ET_EXEC classico em 0x400000 cai aqui. */
        if (fyd_vaddr_final < FYD_USUARIO_BASE ||
            !fyd_intervalo_ok(fyd_vaddr_final, fyd_memsz, FYD_USUARIO_LIMITE))
            return FYD_ERR_NAO_EXEC;
        fyd_total_mem += fyd_memsz;
        if (fyd_total_mem > FYD_PROCESSO_MAX_MEM) return FYD_ERR_SEM_MEM;

        FydElf64Phdr *fyd_s =
            &fyd_info->fyd_segmentos[fyd_info->fyd_num_segmentos++];
        fyd_s->fyd_tipo = fyd_ptipo;
        fyd_s->fyd_flags = fyd_pflags;
        fyd_s->fyd_offset = fyd_offset;
        fyd_s->fyd_vaddr = fyd_vaddr_final;
        fyd_s->fyd_paddr = fyd_ler_u64(fyd_p + 24);
        fyd_s->fyd_filesz = fyd_filesz;
        fyd_s->fyd_memsz = fyd_memsz;
        fyd_s->fyd_align = fyd_align;

        if (fyd_vaddr_final < fyd_info->fyd_vaddr_min)
            fyd_info->fyd_vaddr_min = fyd_vaddr_final;
        if (fyd_vaddr_final + fyd_memsz > fyd_info->fyd_vaddr_max)
            fyd_info->fyd_vaddr_max = fyd_vaddr_final + fyd_memsz;
        uint64_t fyd_entrada_final = fyd_base + fyd_entrada;
        if ((fyd_pflags & FYD_PF_X) && fyd_entrada_final >= fyd_vaddr_final &&
            fyd_entrada_final < fyd_vaddr_final + fyd_memsz)
            fyd_entrada_executavel = 1;
    }
    if (fyd_info->fyd_num_segmentos == 0 || !fyd_entrada_executavel)
        return FYD_ERR_NAO_EXEC;
    fyd_info->fyd_entrada = fyd_base + fyd_entrada;

    /* PT_DYNAMIC: so aceitamos o que sabemos resolver — relocacoes
     * RELATIVE (PIE freestanding). DT_NEEDED/GLOB_DAT/JUMP_SLOT pedem
     * biblioteca dinamica: recusar e honesto, fingir nao e. */
    if (fyd_info->fyd_dinamico_vaddr) {
        uint64_t fyd_dyn_off;
        if (!fyd_vaddr_para_offset(fyd_info, fyd_info->fyd_dinamico_vaddr,
                                   fyd_info->fyd_dinamico_tamanho,
                                   &fyd_dyn_off))
            return FYD_ERR_NAO_EXEC;
        uint64_t fyd_rela = 0, fyd_relasz = 0, fyd_relaent = 24;
        for (uint64_t fyd_o = 0; fyd_o + 16 <= fyd_info->fyd_dinamico_tamanho;
             fyd_o += 16) {
            int64_t fyd_tag = (int64_t)fyd_ler_u64(fyd_buf + fyd_dyn_off + fyd_o);
            uint64_t fyd_val = fyd_ler_u64(fyd_buf + fyd_dyn_off + fyd_o + 8);
            if (fyd_tag == FYD_DT_NULL) break;
            if (fyd_tag == 1 /* DT_NEEDED */) return FYD_ERR_NAO_EXEC;
            if (fyd_tag == FYD_DT_RELA) fyd_rela = fyd_val;
            if (fyd_tag == FYD_DT_RELASZ) fyd_relasz = fyd_val;
            if (fyd_tag == FYD_DT_RELAENT) fyd_relaent = fyd_val;
        }
        if (fyd_relasz) {
            if (fyd_relaent != 24 || (fyd_relasz % 24) != 0)
                return FYD_ERR_NAO_EXEC;
            uint64_t fyd_rela_off;
            if (!fyd_vaddr_para_offset(fyd_info, fyd_base + fyd_rela,
                                       fyd_relasz, &fyd_rela_off))
                return FYD_ERR_NAO_EXEC;
            for (uint64_t fyd_o = 0; fyd_o < fyd_relasz; fyd_o += 24) {
                uint64_t fyd_info_reloc =
                    fyd_ler_u64(fyd_buf + fyd_rela_off + fyd_o + 8);
                if ((fyd_info_reloc & 0xFFFFFFFFULL) != FYD_R_X86_64_RELATIVE)
                    return FYD_ERR_NAO_EXEC;
                fyd_info->fyd_num_relocacoes++;
            }
        }
    }
    return FYD_OK;
}

/* --------------------------------------------------------- ELF: carregador */
/* Aplica as relocacoes chamando fyd_escrever(vaddr_final, valor). */
typedef void (*FydEscreverU64)(void *fyd_ctx, uint64_t fyd_vaddr,
                               uint64_t fyd_valor);
static int fyd_elf_aplicar_relocacoes(const uint8_t *fyd_buf,
                                      const FydElfInfo *fyd_info,
                                      FydEscreverU64 fyd_escrever,
                                      void *fyd_ctx) {
    if (!fyd_info->fyd_dinamico_vaddr || fyd_info->fyd_num_relocacoes == 0)
        return FYD_OK;
    uint64_t fyd_dyn_off;
    if (!fyd_vaddr_para_offset(fyd_info, fyd_info->fyd_dinamico_vaddr,
                               fyd_info->fyd_dinamico_tamanho, &fyd_dyn_off))
        return FYD_ERR_NAO_EXEC;
    uint64_t fyd_rela = 0, fyd_relasz = 0;
    for (uint64_t fyd_o = 0; fyd_o + 16 <= fyd_info->fyd_dinamico_tamanho;
         fyd_o += 16) {
        int64_t fyd_tag = (int64_t)fyd_ler_u64(fyd_buf + fyd_dyn_off + fyd_o);
        uint64_t fyd_val = fyd_ler_u64(fyd_buf + fyd_dyn_off + fyd_o + 8);
        if (fyd_tag == FYD_DT_NULL) break;
        if (fyd_tag == FYD_DT_RELA) fyd_rela = fyd_val;
        if (fyd_tag == FYD_DT_RELASZ) fyd_relasz = fyd_val;
    }
    uint64_t fyd_rela_off;
    if (!fyd_vaddr_para_offset(fyd_info, fyd_info->fyd_base + fyd_rela,
                               fyd_relasz, &fyd_rela_off))
        return FYD_ERR_NAO_EXEC;
    for (uint64_t fyd_o = 0; fyd_o + 24 <= fyd_relasz; fyd_o += 24) {
        uint64_t fyd_alvo = fyd_ler_u64(fyd_buf + fyd_rela_off + fyd_o);
        int64_t fyd_addend =
            (int64_t)fyd_ler_u64(fyd_buf + fyd_rela_off + fyd_o + 16);
        fyd_escrever(fyd_ctx, fyd_info->fyd_base + fyd_alvo,
                     fyd_info->fyd_base + (uint64_t)fyd_addend);
    }
    return FYD_OK;
}

typedef struct { uint8_t *fyd_dest; uint64_t fyd_dest_vaddr; } FydCtxMemoria;
static void fyd_escrever_memoria(void *fyd_ctx, uint64_t fyd_vaddr,
                                 uint64_t fyd_valor) {
    FydCtxMemoria *fyd_c = (FydCtxMemoria *)fyd_ctx;
    fyd_escrever_u64(fyd_c->fyd_dest + (fyd_vaddr - fyd_c->fyd_dest_vaddr),
                     fyd_valor);
}

int fyd_elf_carregar_memoria(const uint8_t *fyd_buf, uint64_t fyd_tam,
                             const FydElfInfo *fyd_info, uint8_t *fyd_dest,
                             uint64_t fyd_dest_vaddr, uint64_t fyd_dest_tam) {
    if (!fyd_buf || !fyd_info || !fyd_dest) return FYD_ERR_INVALIDO;
    (void)fyd_tam;
    for (uint32_t fyd_i = 0; fyd_i < fyd_info->fyd_num_segmentos; fyd_i++) {
        const FydElf64Phdr *fyd_s = &fyd_info->fyd_segmentos[fyd_i];
        if (fyd_s->fyd_vaddr < fyd_dest_vaddr ||
            !fyd_intervalo_ok(fyd_s->fyd_vaddr - fyd_dest_vaddr,
                              fyd_s->fyd_memsz, fyd_dest_tam))
            return FYD_ERR_SEM_MEM;
        uint8_t *fyd_d = fyd_dest + (fyd_s->fyd_vaddr - fyd_dest_vaddr);
        fyd_copiar(fyd_d, fyd_buf + fyd_s->fyd_offset, fyd_s->fyd_filesz);
        fyd_zerar(fyd_d + fyd_s->fyd_filesz,
                  fyd_s->fyd_memsz - fyd_s->fyd_filesz);   /* BSS */
    }
    FydCtxMemoria fyd_ctx;
    fyd_ctx.fyd_dest = fyd_dest;
    fyd_ctx.fyd_dest_vaddr = fyd_dest_vaddr;
    return fyd_elf_aplicar_relocacoes(fyd_buf, fyd_info, fyd_escrever_memoria,
                                      &fyd_ctx);
}

/* ------------------------------------------------------- processo: regioes */
int fyd_ptr_usuario_valido(const FydProcesso *fyd_proc, uint64_t fyd_ptr,
                           uint64_t fyd_tam, uint32_t fyd_permissao) {
    if (!fyd_proc || fyd_tam == 0) return 0;
    if (fyd_ptr < FYD_USUARIO_BASE) return 0;   /* kernel nunca e usuario */
    for (uint32_t fyd_i = 0; fyd_i < fyd_proc->fyd_num_regioes; fyd_i++) {
        const FydRegiaoUsuario *fyd_r = &fyd_proc->fyd_regioes[fyd_i];
        if ((fyd_r->fyd_flags & fyd_permissao) != fyd_permissao) continue;
        if (fyd_ptr >= fyd_r->fyd_inicio &&
            fyd_intervalo_ok(fyd_ptr - fyd_r->fyd_inicio, fyd_tam,
                             fyd_r->fyd_fim - fyd_r->fyd_inicio))
            return 1;
    }
    return 0;
}

/* --------------------------------------------------------- pilha inicial */
uint64_t fyd_montar_pilha_inicial(uint8_t *fyd_base, uint64_t fyd_tam,
                                  uint64_t fyd_topo_vaddr,
                                  const char *fyd_nome, uint64_t fyd_entrada) {
    if (!fyd_base || fyd_tam < 256) return 0;
    uint64_t fyd_nome_tam = fyd_texto_tam(fyd_nome, 63);
    /* 10 palavras: argc, argv[0], NULL, envp NULL, AT_ENTRY, entrada,
     * AT_PAGESZ, 4096, AT_NULL, 0. Nome logo acima, rsp alinhado em 16. */
    uint64_t fyd_palavras = 10 * 8;
    uint64_t fyd_necessario = fyd_palavras + fyd_nome_tam + 1 + 16;
    if (fyd_necessario > fyd_tam) return 0;
    fyd_zerar(fyd_base, fyd_tam);

    uint64_t fyd_nome_off = fyd_tam - (fyd_nome_tam + 1);
    if (fyd_nome_tam) fyd_copiar(fyd_base + fyd_nome_off, fyd_nome, fyd_nome_tam);
    uint64_t fyd_nome_vaddr = fyd_topo_vaddr - fyd_tam + fyd_nome_off;

    uint64_t fyd_rsp_off = (fyd_nome_off - fyd_palavras) & ~15ULL;
    uint8_t *fyd_p = fyd_base + fyd_rsp_off;
    fyd_escrever_u64(fyd_p + 0, 1);                 /* argc */
    fyd_escrever_u64(fyd_p + 8, fyd_nome_vaddr);    /* argv[0] */
    fyd_escrever_u64(fyd_p + 16, 0);                /* argv fim */
    fyd_escrever_u64(fyd_p + 24, 0);                /* envp fim */
    fyd_escrever_u64(fyd_p + 32, 9);                /* AT_ENTRY */
    fyd_escrever_u64(fyd_p + 40, fyd_entrada);
    fyd_escrever_u64(fyd_p + 48, 6);                /* AT_PAGESZ */
    fyd_escrever_u64(fyd_p + 56, FYD_PAGINA);
    fyd_escrever_u64(fyd_p + 64, 0);                /* AT_NULL */
    fyd_escrever_u64(fyd_p + 72, 0);
    return fyd_topo_vaddr - fyd_tam + fyd_rsp_off;
}

/* ------------------------------------------------------ despacho syscall */
#define FYD_SYSCALL_MAX_TRANSFERENCIA (1024u * 1024u)
#define FYD_SYSCALL_BLOCO 4096u

int64_t fyd_syscall_despachar(FydProcesso *fyd_proc,
                              const FydSyscallOps *fyd_ops,
                              uint64_t fyd_numero, uint64_t fyd_a1,
                              uint64_t fyd_a2, uint64_t fyd_a3) {
    if (!fyd_proc || !fyd_ops) return FYD_ERR_INVALIDO;
    static uint8_t fyd_bloco[FYD_SYSCALL_BLOCO];  /* 1 processo por vez */

    switch (fyd_numero) {
    case FYD_SYS_ESCREVER: {
        if (fyd_a3 > FYD_SYSCALL_MAX_TRANSFERENCIA) return FYD_ERR_INVALIDO;
        if (!fyd_ptr_usuario_valido(fyd_proc, fyd_a2, fyd_a3 ? fyd_a3 : 1,
                                    FYD_PF_R))
            return FYD_ERR_SEM_PERM;
        if (fyd_a1 != 1 && fyd_a1 != 2) return FYD_ERR_NAO_IMPL;
        uint64_t fyd_feito = 0;
        while (fyd_feito < fyd_a3) {
            uint64_t fyd_n = fyd_a3 - fyd_feito;
            if (fyd_n > FYD_SYSCALL_BLOCO) fyd_n = FYD_SYSCALL_BLOCO;
            for (uint64_t fyd_i = 0; fyd_i < fyd_n; fyd_i++)
                fyd_bloco[fyd_i] =
                    fyd_ops->fyd_ler_byte_usuario(fyd_ops->fyd_ctx,
                                                  fyd_a2 + fyd_feito + fyd_i);
            int64_t fyd_r = fyd_ops->fyd_escrever_terminal(
                fyd_ops->fyd_ctx, fyd_bloco, fyd_n);
            if (fyd_r < 0) return fyd_r;
            fyd_feito += fyd_n;
        }
        return (int64_t)fyd_feito;
    }
    case FYD_SYS_LER: {
        if (fyd_a3 > FYD_SYSCALL_MAX_TRANSFERENCIA) return FYD_ERR_INVALIDO;
        if (fyd_a1 < 3) return FYD_ERR_NAO_IMPL;  /* teclado: fase seguinte */
        if (fyd_a3 == 0) return 0;
        if (!fyd_ptr_usuario_valido(fyd_proc, fyd_a2, fyd_a3, FYD_PF_W))
            return FYD_ERR_SEM_PERM;
        uint64_t fyd_pedido = fyd_a3 > FYD_SYSCALL_BLOCO
                                  ? FYD_SYSCALL_BLOCO : fyd_a3;
        int64_t fyd_r = fyd_ops->fyd_ler_arquivo(fyd_ops->fyd_ctx,
                                                 (int64_t)fyd_a1, fyd_bloco,
                                                 fyd_pedido);
        if (fyd_r < 0) return fyd_r;
        for (int64_t fyd_i = 0; fyd_i < fyd_r; fyd_i++)
            fyd_ops->fyd_escrever_byte_usuario(fyd_ops->fyd_ctx,
                                               fyd_a2 + (uint64_t)fyd_i,
                                               fyd_bloco[fyd_i]);
        return fyd_r;
    }
    case FYD_SYS_TICKS:
        return (int64_t)fyd_ops->fyd_ticks(fyd_ops->fyd_ctx);
    case FYD_SYS_GETPID:
        return (int64_t)fyd_proc->fyd_pid;
    case FYD_SYS_ABRIR: {
        char fyd_caminho[128];
        uint64_t fyd_n = 0;
        for (;;) {
            if (fyd_n >= sizeof(fyd_caminho) - 1) return FYD_ERR_INVALIDO;
            if (!fyd_ptr_usuario_valido(fyd_proc, fyd_a1 + fyd_n, 1, FYD_PF_R))
                return FYD_ERR_SEM_PERM;
            uint8_t fyd_c =
                fyd_ops->fyd_ler_byte_usuario(fyd_ops->fyd_ctx, fyd_a1 + fyd_n);
            fyd_caminho[fyd_n++] = (char)fyd_c;
            if (fyd_c == 0) break;
        }
        if (fyd_n <= 1) return FYD_ERR_INVALIDO;   /* caminho vazio */
        return fyd_ops->fyd_abrir(fyd_ops->fyd_ctx, fyd_caminho, fyd_a2);
    }
    case FYD_SYS_FECHAR:
        if (fyd_a1 < 3) return FYD_ERR_INVALIDO;
        return fyd_ops->fyd_fechar(fyd_ops->fyd_ctx, (int64_t)fyd_a1);
    case FYD_SYS_SAIR:
        fyd_proc->fyd_estado = FYD_PROC_TERMINADO;
        fyd_proc->fyd_codigo_saida = (int32_t)fyd_a1;
        return FYD_SYS_SAIR;
    default:
        return FYD_ERR_INVALIDO;
    }
}

/* ==========================================================================
 * PARTE 2 — KERNEL (x86_64 freestanding)
 *
 * Realidade encontrada na investigacao (detalhe em USERLAND.md):
 *  - GDT ja tem User Code 0x20 / User Data 0x18 / TSS 0x28 com RSP0;
 *  - STAR ja esta certo para sysret (CS 0x20 / SS 0x18);
 *  - paging ativo e o de kernel.asm: identidade 0..4 GiB, paginas de
 *    2 MiB supervisor, tabelas fixas em 0x1800000. paging.asm/paging_mapear
 *    operam numa PML4 que nunca e carregada — nao usamos;
 *  - syscall_handler.asm atual empilha na pilha do USUARIO e volta com
 *    jmp rcx (sem sysret): inutilizavel a partir de ring 3. Instalamos
 *    entrada propria no LSTAR, sem editar aquele arquivo;
 *  - PMM so reserva os primeiros 2 MiB: sem a reserva abaixo, pmm_alocar
 *    entregaria a pagina 0x200000, dentro do BSS do kernel.
 * ========================================================================== */
#ifndef FYD_USERLAND_HOST

extern uint64_t pmm_alocar(void);
extern void pmm_liberar(uint64_t fyd_endereco);
extern void pmm_marcar_ocupada(uint64_t fyd_endereco);
extern uint64_t timer_ler_ticks(void);
extern void tss_set_rsp0(uint64_t fyd_rsp0);
extern int fs_abrir(const char *fyd_caminho, int fyd_flags);
extern long fs_ler(int fyd_fd, void *fyd_buf, size_t fyd_tam);
extern long fs_fechar(int fyd_fd);
extern int64_t fs_ler_arquivo(const char *fyd_caminho, void *fyd_buf,
                              uint64_t fyd_max);

#define FYD_PTE_PRESENTE (1ULL << 0)
#define FYD_PTE_ESCRITA  (1ULL << 1)
#define FYD_PTE_USUARIO  (1ULL << 2)
#define FYD_MASCARA_ENDERECO 0x000FFFFFFFFFF000ULL
/* Kernel + BSS (~20,5 MiB) + tabelas (0x1800000) + pilha (0x1900000). */
#define FYD_KERNEL_RESERVA_FIM 0x1A00000ULL
#define FYD_MAX_QUADROS 8192   /* 16 MiB de processo + tabelas + pilha */

FydProcesso fyd_proc_atual; /* nao-static: assembly referencia */
static int fyd_inicializado;
static uint32_t fyd_proximo_pid = 1;
static FydSaidaTerminal fyd_saida_terminal;
static uint64_t fyd_quadros[FYD_MAX_QUADROS];
static uint32_t fyd_num_quadros;
static uint8_t fyd_pilha_kernel[16384] __attribute__((aligned(16)));
static uint8_t fyd_buffer_arquivo[FYD_ELF_MAX_BYTES];

/* Globais usados pelo assembly de entrada/saida (nomes fixos). */
uint64_t fyd_ul_rsp_usuario_salvo;
uint64_t fyd_ul_rsp_kernel_atual;
uint64_t fyd_ul_ctx_rsp;
uint64_t fyd_ul_ctx_cr3;

const FydProcesso *fyd_userland_processo_atual(void) {
    return fyd_proc_atual.fyd_estado == FYD_PROC_EXECUTANDO
               ? &fyd_proc_atual : (const FydProcesso *)0;
}
void fyd_userland_definir_saida(FydSaidaTerminal fyd_saida) {
    fyd_saida_terminal = fyd_saida;
}

/* ---------------------------------------------------------- quadros/PMM */
static uint64_t fyd_alocar_quadro(void) {
    if (fyd_num_quadros >= FYD_MAX_QUADROS) return 0;
    uint64_t fyd_q = pmm_alocar();
    if (!fyd_q) return 0;
    fyd_quadros[fyd_num_quadros++] = fyd_q;
    fyd_zerar((void *)(uintptr_t)fyd_q, FYD_PAGINA);  /* identidade ring 0 */
    return fyd_q;
}
static void fyd_liberar_quadros(void) {
    for (uint32_t fyd_i = 0; fyd_i < fyd_num_quadros; fyd_i++)
        pmm_liberar(fyd_quadros[fyd_i]);
    fyd_num_quadros = 0;
}

/* ------------------------------------------------- tabelas por processo */
static void fyd_serial_escrever(const char *fyd_texto, uint64_t fyd_tam);
static uint64_t fyd_ler_cr3(void) {
    uint64_t fyd_v;
    __asm__ volatile("mov %%cr3, %0" : "=r"(fyd_v));
    return fyd_v & FYD_MASCARA_ENDERECO;
}
/* Desce um nivel: devolve a tabela filha, criando se fyd_criar. */
static uint64_t *fyd_descer(uint64_t *fyd_tabela, uint32_t fyd_indice,
                            int fyd_criar) {
    uint64_t fyd_e = fyd_tabela[fyd_indice];
    if (fyd_e & FYD_PTE_PRESENTE) {
        if (fyd_e & (1ULL << 7)) return (uint64_t *)0;  /* pagina grande */
        return (uint64_t *)(uintptr_t)(fyd_e & FYD_MASCARA_ENDERECO);
    }
    if (!fyd_criar) return (uint64_t *)0;
    uint64_t fyd_q = fyd_alocar_quadro();
    if (!fyd_q) return (uint64_t *)0;
    fyd_tabela[fyd_indice] =
        fyd_q | FYD_PTE_PRESENTE | FYD_PTE_ESCRITA | FYD_PTE_USUARIO;
    return (uint64_t *)(uintptr_t)fyd_q;
}
static int fyd_mapear_pagina(FydProcesso *fyd_proc, uint64_t fyd_va,
                             uint64_t fyd_quadro, uint32_t fyd_flags_pf) {
    uint64_t *fyd_pml4 = (uint64_t *)(uintptr_t)fyd_proc->fyd_cr3;
    uint64_t *fyd_pdpt = fyd_descer(fyd_pml4, (fyd_va >> 39) & 0x1FF, 1);
    if (!fyd_pdpt) return FYD_ERR_SEM_MEM;
    uint64_t *fyd_pd = fyd_descer(fyd_pdpt, (fyd_va >> 30) & 0x1FF, 1);
    if (!fyd_pd) return FYD_ERR_SEM_MEM;
    uint64_t *fyd_pt = fyd_descer(fyd_pd, (fyd_va >> 21) & 0x1FF, 1);
    if (!fyd_pt) return FYD_ERR_SEM_MEM;
    uint64_t fyd_e = fyd_quadro | FYD_PTE_PRESENTE | FYD_PTE_USUARIO;
    if (fyd_flags_pf & FYD_PF_W) fyd_e |= FYD_PTE_ESCRITA;
    /* NX nao e ligado: EFER.NXE nao e habilitado hoje; W^X fica registrado
     * nas regioes, nao imposto pelo hardware ainda (USERLAND.md). */
    fyd_pt[(fyd_va >> 12) & 0x1FF] = fyd_e;
    return FYD_OK;
}
static uint64_t fyd_traduzir(FydProcesso *fyd_proc, uint64_t fyd_va) {
    uint64_t *fyd_t = (uint64_t *)(uintptr_t)fyd_proc->fyd_cr3;
    fyd_t = fyd_descer(fyd_t, (fyd_va >> 39) & 0x1FF, 0);
    if (!fyd_t) return 0;
    fyd_t = fyd_descer(fyd_t, (fyd_va >> 30) & 0x1FF, 0);
    if (!fyd_t) return 0;
    fyd_t = fyd_descer(fyd_t, (fyd_va >> 21) & 0x1FF, 0);
    if (!fyd_t) return 0;
    uint64_t fyd_e = fyd_t[(fyd_va >> 12) & 0x1FF];
    if (!(fyd_e & FYD_PTE_PRESENTE)) return 0;
    return (fyd_e & FYD_MASCARA_ENDERECO) + (fyd_va & (FYD_PAGINA - 1));
}
typedef struct { FydProcesso *fyd_proc; int fyd_erro; } FydCtxKernel;
static void fyd_escrever_kernel(void *fyd_ctx, uint64_t fyd_vaddr,
                                uint64_t fyd_valor) {
    FydCtxKernel *fyd_c = (FydCtxKernel *)fyd_ctx;
    for (int fyd_i = 0; fyd_i < 8; fyd_i++) {
        uint64_t fyd_fis = fyd_traduzir(fyd_c->fyd_proc, fyd_vaddr + fyd_i);
        if (!fyd_fis) { fyd_c->fyd_erro = FYD_ERR_NAO_EXEC; return; }
        *(uint8_t *)(uintptr_t)fyd_fis = (uint8_t)(fyd_valor >> (8 * fyd_i));
    }
}

/* Cria a PML4 do processo: clona o PDPT do kernel (identidade supervisor
 * compartilhada — ring 3 nao acessa, ring 0 continua vendo a maquina
 * durante syscall/interrupcao) e deixa o resto vazio para o usuario. */
static int fyd_criar_espaco(FydProcesso *fyd_proc) {
    uint64_t fyd_pml4 = fyd_alocar_quadro();
    if (!fyd_pml4) return FYD_ERR_SEM_MEM;
    uint64_t fyd_pdpt_clone = fyd_alocar_quadro();
    if (!fyd_pdpt_clone) return FYD_ERR_SEM_MEM;
    uint64_t *fyd_pml4_kernel = (uint64_t *)(uintptr_t)fyd_ler_cr3();
    uint64_t fyd_pdpt_kernel =
        fyd_pml4_kernel[0] & FYD_MASCARA_ENDERECO;
    fyd_copiar((void *)(uintptr_t)fyd_pdpt_clone,
               (const void *)(uintptr_t)fyd_pdpt_kernel, FYD_PAGINA);
    uint64_t *fyd_pml4_u = (uint64_t *)(uintptr_t)fyd_pml4;
    /* Sem USER neste nivel: o caminho inteiro do kernel e supervisor. As
     * paginas de usuario (>= 4 GiB) entram pelo PDPT clonado com USER nos
     * niveis abaixo — mas PML4[0] sem USER bloquearia o usuario! Por isso
     * o USER vai aqui e a protecao do kernel fica nos PDs de 2 MiB
     * compartilhados, que nao tem USER. */
    fyd_pml4_u[0] = fyd_pdpt_clone | FYD_PTE_PRESENTE | FYD_PTE_ESCRITA |
                    FYD_PTE_USUARIO;
    fyd_proc->fyd_cr3 = fyd_pml4;
    return FYD_OK;
}

/* ------------------------------------------------------------- terminal */
static void fyd_serial_escrever(const char *fyd_texto, uint64_t fyd_tam) {
    for (uint64_t fyd_i = 0; fyd_i < fyd_tam; fyd_i++) {
        uint32_t fyd_espera = 100000;
        while (fyd_espera--) {
            uint8_t fyd_st;
            __asm__ volatile("inb %%dx, %0" : "=a"(fyd_st) : "d"((uint16_t)0x3FD));
            if (fyd_st & 0x20) break;      /* THR vazio */
        }
        __asm__ volatile("outb %0, %%dx" ::"a"((uint8_t)fyd_texto[fyd_i]),
                         "d"((uint16_t)0x3F8));
    }
}

/* ------------------------------------------------------ operacoes reais */
static int64_t fyd_op_escrever_terminal(void *fyd_ctx, const uint8_t *fyd_buf,
                                        uint64_t fyd_tam) {
    (void)fyd_ctx;
    if (fyd_saida_terminal)
        fyd_saida_terminal((const char *)fyd_buf, fyd_tam);
    else
        fyd_serial_escrever((const char *)fyd_buf, fyd_tam);
    return (int64_t)fyd_tam;
}
static uint64_t fyd_op_ticks(void *fyd_ctx) {
    (void)fyd_ctx;
    return timer_ler_ticks();
}
static int64_t fyd_op_abrir(void *fyd_ctx, const char *fyd_caminho,
                            uint64_t fyd_flags) {
    (void)fyd_ctx;
    int fyd_fd = fs_abrir(fyd_caminho,
                          (fyd_flags & FYD_ABRIR_CRIAR) ? 0x40 : 0);
    if (fyd_fd < 0) return FYD_ERR_NAO_ACHOU;
    return (int64_t)fyd_fd + 3;      /* 0/1/2 sao do terminal */
}
static int64_t fyd_op_ler_arquivo(void *fyd_ctx, int64_t fyd_fd,
                                  uint8_t *fyd_buf, uint64_t fyd_tam) {
    (void)fyd_ctx;
    long fyd_r = fs_ler((int)(fyd_fd - 3), fyd_buf, (size_t)fyd_tam);
    return fyd_r < 0 ? FYD_ERR_INVALIDO : (int64_t)fyd_r;
}
static int64_t fyd_op_fechar(void *fyd_ctx, int64_t fyd_fd) {
    (void)fyd_ctx;
    return fs_fechar((int)(fyd_fd - 3)) < 0 ? FYD_ERR_INVALIDO : FYD_OK;
}
/* Durante a syscall o CR3 do processo continua ativo e o ponteiro ja foi
 * validado por regiao: dereferenciar o vaddr do usuario e o caminho certo. */
static uint8_t fyd_op_ler_byte(void *fyd_ctx, uint64_t fyd_vaddr) {
    (void)fyd_ctx;
    return *(volatile uint8_t *)(uintptr_t)fyd_vaddr;
}
static void fyd_op_escrever_byte(void *fyd_ctx, uint64_t fyd_vaddr,
                                 uint8_t fyd_valor) {
    (void)fyd_ctx;
    *(volatile uint8_t *)(uintptr_t)fyd_vaddr = fyd_valor;
}
const FydSyscallOps fyd_ops_kernel /* nao-static: assembly referencia */ = {
    fyd_op_escrever_terminal, fyd_op_ticks, fyd_op_abrir,
    fyd_op_ler_arquivo, fyd_op_fechar, fyd_op_ler_byte,
    fyd_op_escrever_byte, (void *)0
};

/* ------------------------------------------- entrada SYSCALL / ring 3 */
/* fyd_syscall_entrada: SYSCALL nao troca de pilha nem salva nada alem de
 * rcx/r11 — trocamos para a pilha de kernel do processo, chamamos o
 * despachante C e voltamos com sysretq (CS/SS de usuario vem do STAR).
 * Se o processo chamou sair(), abandonamos esta pilha e restauramos o
 * contexto salvo pelo trampolim (CR3 do kernel, pilha e callee-saved). */
__asm__(
    ".text\n"
    ".globl fyd_syscall_entrada\n"
    "fyd_syscall_entrada:\n"
    "    mov %rsp, fyd_ul_rsp_usuario_salvo(%rip)\n"
    "    mov fyd_ul_rsp_kernel_atual(%rip), %rsp\n"
    "    cld\n"
    "    push %rcx\n"              /* RIP de retorno do usuario */
    "    push %r11\n"              /* RFLAGS do usuario */
    "    push %rbx\n"
    "    push %rbp\n"
    "    push %r12\n"
    "    push %r13\n"
    "    push %r14\n"
    "    push %r15\n"
    "    mov %rdx, %r9\n"          /* a3 */
    "    mov %rsi, %r8\n"          /* a2 */
    "    mov %rdi, %rcx\n"         /* a1 */
    "    mov %rax, %rdx\n"         /* numero */
    "    lea fyd_ops_kernel(%rip), %rsi\n"
    "    lea fyd_proc_atual(%rip), %rdi\n"
    "    call fyd_syscall_despachar\n"
    "    cmpl $3, fyd_proc_atual+4(%rip)\n"   /* estado == TERMINADO? */
    "    je fyd_ul_voltar\n"
    "    pop %r15\n"
    "    pop %r14\n"
    "    pop %r13\n"
    "    pop %r12\n"
    "    pop %rbp\n"
    "    pop %rbx\n"
    "    pop %r11\n"
    "    pop %rcx\n"
    "    mov fyd_ul_rsp_usuario_salvo(%rip), %rsp\n"
    "    sysretq\n"
    /* Trampolim: rdi=entrada, rsi=rsp usuario, rdx=cr3 do processo.
     * Retorna (via fyd_ul_voltar) com eax = codigo de saida. */
    ".globl fyd_ul_trampolim\n"
    "fyd_ul_trampolim:\n"
    "    push %rbx\n"
    "    push %rbp\n"
    "    push %r12\n"
    "    push %r13\n"
    "    push %r14\n"
    "    push %r15\n"
    "    mov %rsp, fyd_ul_ctx_rsp(%rip)\n"
    "    mov %cr3, %rax\n"
    "    mov %rax, fyd_ul_ctx_cr3(%rip)\n"
    "    mov %rdx, %cr3\n"
    "    push $0x1B\n"              /* SS usuario */
    "    push %rsi\n"              /* RSP usuario */
    "    push $0x202\n"            /* RFLAGS: IF=1 */
    "    push $0x23\n"             /* CS usuario */
    "    push %rdi\n"              /* RIP entrada */
    "    xor %rax, %rax\n"
    "    xor %rbx, %rbx\n"
    "    xor %rcx, %rcx\n"
    "    xor %rdx, %rdx\n"
    "    xor %rsi, %rsi\n"
    "    xor %rdi, %rdi\n"
    "    xor %rbp, %rbp\n"
    "    xor %r8, %r8\n"
    "    xor %r9, %r9\n"
    "    xor %r10, %r10\n"
    "    xor %r11, %r11\n"
    "    xor %r12, %r12\n"
    "    xor %r13, %r13\n"
    "    xor %r14, %r14\n"
    "    xor %r15, %r15\n"
    "    iretq\n"
    "fyd_ul_voltar:\n"
    "    mov fyd_proc_atual+8(%rip), %eax\n"  /* codigo de saida */
    "    mov fyd_ul_ctx_cr3(%rip), %rdx\n"
    "    mov %rdx, %cr3\n"
    "    mov fyd_ul_ctx_rsp(%rip), %rsp\n"
    "    pop %r15\n"
    "    pop %r14\n"
    "    pop %r13\n"
    "    pop %r12\n"
    "    pop %rbp\n"
    "    pop %rbx\n"
    "    ret\n");
extern int32_t fyd_ul_trampolim(uint64_t fyd_entrada, uint64_t fyd_rsp,
                                uint64_t fyd_cr3);
extern void fyd_syscall_entrada(void);

static void fyd_wrmsr(uint32_t fyd_msr, uint64_t fyd_valor) {
    __asm__ volatile("wrmsr" ::"c"(fyd_msr),
                     "a"((uint32_t)fyd_valor),
                     "d"((uint32_t)(fyd_valor >> 32)));
}
static uint64_t fyd_rdmsr(uint32_t fyd_msr) {
    uint32_t fyd_lo, fyd_hi;
    __asm__ volatile("rdmsr" : "=a"(fyd_lo), "=d"(fyd_hi) : "c"(fyd_msr));
    return ((uint64_t)fyd_hi << 32) | fyd_lo;
}

int fyd_userland_inicializar(void) {
    if (fyd_inicializado) return FYD_OK;
    /* 1) Proteger o kernel do proprio PMM (so reserva 2 MiB hoje). */
    for (uint64_t fyd_a = 0; fyd_a < FYD_KERNEL_RESERVA_FIM;
         fyd_a += FYD_PAGINA)
        pmm_marcar_ocupada(fyd_a);
    /* 2) SYSCALL: EFER.SCE + STAR (sysret -> CS 0x20/SS 0x18, os mesmos
     *    seletores de usuario da GDT) + LSTAR para a entrada nova +
     *    FMASK limpando IF na entrada. */
    fyd_wrmsr(0xC0000080, fyd_rdmsr(0xC0000080) | 1ULL);       /* EFER.SCE */
    fyd_wrmsr(0xC0000081, 0x0010000800000000ULL);              /* STAR */
    fyd_wrmsr(0xC0000082, (uint64_t)(uintptr_t)&fyd_syscall_entrada);
    fyd_wrmsr(0xC0000084, 0x200);                              /* FMASK IF */
    fyd_inicializado = 1;
    return FYD_OK;
}

/* ------------------------------------------------------------ executar */
int fyd_userland_executar_elf(const uint8_t *fyd_buf, uint64_t fyd_tam,
                              const char *fyd_nome,
                              int32_t *fyd_codigo_saida) {
    if (!fyd_buf || !fyd_tam) return FYD_ERR_INVALIDO;
    if (fyd_proc_atual.fyd_estado == FYD_PROC_EXECUTANDO)
        return FYD_ERR_NAO_IMPL;    /* sincrono: um de cada vez, por ora */
    int fyd_r = fyd_userland_inicializar();
    if (fyd_r != FYD_OK) return fyd_r;

    FydElfInfo fyd_info;
    fyd_r = fyd_elf_analisar(fyd_buf, fyd_tam, FYD_USUARIO_BASE, &fyd_info);
    if (fyd_r != FYD_OK) return fyd_r;

    fyd_zerar(&fyd_proc_atual, sizeof(fyd_proc_atual));
    fyd_proc_atual.fyd_pid = fyd_proximo_pid++;
    fyd_proc_atual.fyd_estado = FYD_PROC_PRONTO;
    fyd_proc_atual.fyd_entrada = fyd_info.fyd_entrada;
    uint64_t fyd_nome_tam = fyd_texto_tam(fyd_nome, 31);
    if (fyd_nome_tam)
        fyd_copiar(fyd_proc_atual.fyd_nome, fyd_nome, fyd_nome_tam);
    fyd_num_quadros = 0;

    fyd_r = fyd_criar_espaco(&fyd_proc_atual);
    if (fyd_r != FYD_OK) goto fyd_falha;

    /* Segmentos pagina a pagina: quadro novo, mapeado USER com as flags
     * do PT_LOAD, conteudo copiado pela identidade, resto zerado (BSS). */
    for (uint32_t fyd_i = 0; fyd_i < fyd_info.fyd_num_segmentos; fyd_i++) {
        const FydElf64Phdr *fyd_s = &fyd_info.fyd_segmentos[fyd_i];
        uint64_t fyd_ini = fyd_s->fyd_vaddr & ~(uint64_t)(FYD_PAGINA - 1);
        uint64_t fyd_fim = (fyd_s->fyd_vaddr + fyd_s->fyd_memsz +
                            FYD_PAGINA - 1) & ~(uint64_t)(FYD_PAGINA - 1);
        for (uint64_t fyd_va = fyd_ini; fyd_va < fyd_fim;
             fyd_va += FYD_PAGINA) {
            uint64_t fyd_q = fyd_alocar_quadro();
            if (!fyd_q) { fyd_r = FYD_ERR_SEM_MEM; goto fyd_falha; }
            fyd_r = fyd_mapear_pagina(&fyd_proc_atual, fyd_va, fyd_q,
                                      fyd_s->fyd_flags);
            if (fyd_r != FYD_OK) goto fyd_falha;
        }
        for (uint64_t fyd_o = 0; fyd_o < fyd_s->fyd_filesz; fyd_o++) {
            uint64_t fyd_fis =
                fyd_traduzir(&fyd_proc_atual, fyd_s->fyd_vaddr + fyd_o);
            *(uint8_t *)(uintptr_t)fyd_fis = fyd_buf[fyd_s->fyd_offset + fyd_o];
        }
        if (fyd_proc_atual.fyd_num_regioes < FYD_PROC_MAX_REGIOES) {
            FydRegiaoUsuario *fyd_reg =
                &fyd_proc_atual.fyd_regioes[fyd_proc_atual.fyd_num_regioes++];
            fyd_reg->fyd_inicio = fyd_s->fyd_vaddr;
            fyd_reg->fyd_fim = fyd_s->fyd_vaddr + fyd_s->fyd_memsz;
            fyd_reg->fyd_flags = fyd_s->fyd_flags;
        }
    }
    {
        FydCtxKernel fyd_ctx;
        fyd_ctx.fyd_proc = &fyd_proc_atual;
        fyd_ctx.fyd_erro = FYD_OK;
        fyd_r = fyd_elf_aplicar_relocacoes(fyd_buf, &fyd_info,
                                           fyd_escrever_kernel, &fyd_ctx);
        if (fyd_r == FYD_OK) fyd_r = fyd_ctx.fyd_erro;
        if (fyd_r != FYD_OK) goto fyd_falha;
    }

    /* Pilha de usuario: paginas RW abaixo de FYD_PILHA_TOPO. */
    for (uint64_t fyd_va = FYD_PILHA_TOPO - FYD_PILHA_TAMANHO;
         fyd_va < FYD_PILHA_TOPO; fyd_va += FYD_PAGINA) {
        uint64_t fyd_q = fyd_alocar_quadro();
        if (!fyd_q) { fyd_r = FYD_ERR_SEM_MEM; goto fyd_falha; }
        fyd_r = fyd_mapear_pagina(&fyd_proc_atual, fyd_va, fyd_q,
                                  FYD_PF_R | FYD_PF_W);
        if (fyd_r != FYD_OK) goto fyd_falha;
    }
    {
        static uint8_t fyd_pagina_pilha[FYD_PAGINA];
        uint64_t fyd_rsp = fyd_montar_pilha_inicial(
            fyd_pagina_pilha, FYD_PAGINA, FYD_PILHA_TOPO,
            fyd_proc_atual.fyd_nome[0] ? fyd_proc_atual.fyd_nome : "app",
            fyd_info.fyd_entrada);
        if (!fyd_rsp) { fyd_r = FYD_ERR_SEM_MEM; goto fyd_falha; }
        uint64_t fyd_fis = fyd_traduzir(&fyd_proc_atual,
                                        FYD_PILHA_TOPO - FYD_PAGINA);
        fyd_copiar((void *)(uintptr_t)fyd_fis, fyd_pagina_pilha, FYD_PAGINA);
        fyd_proc_atual.fyd_rsp_usuario = fyd_rsp;
        FydRegiaoUsuario *fyd_reg =
            &fyd_proc_atual.fyd_regioes[fyd_proc_atual.fyd_num_regioes++];
        fyd_reg->fyd_inicio = FYD_PILHA_TOPO - FYD_PILHA_TAMANHO;
        fyd_reg->fyd_fim = FYD_PILHA_TOPO;
        fyd_reg->fyd_flags = FYD_PF_R | FYD_PF_W;
    }

    fyd_proc_atual.fyd_rsp_kernel =
        (uint64_t)(uintptr_t)(fyd_pilha_kernel + sizeof(fyd_pilha_kernel));
    fyd_ul_rsp_kernel_atual = fyd_proc_atual.fyd_rsp_kernel;
    tss_set_rsp0(fyd_proc_atual.fyd_rsp_kernel);  /* IRQ/excecao em ring 3 */
    fyd_proc_atual.fyd_estado = FYD_PROC_EXECUTANDO;

    /* Entra em ring 3; so volta quando o processo chamar sair(). */
    int32_t fyd_codigo = fyd_ul_trampolim(fyd_proc_atual.fyd_entrada,
                                          fyd_proc_atual.fyd_rsp_usuario,
                                          fyd_proc_atual.fyd_cr3);
    if (fyd_codigo_saida) *fyd_codigo_saida = fyd_codigo;
    fyd_liberar_quadros();
    fyd_proc_atual.fyd_estado = FYD_PROC_LIVRE;
    fyd_proc_atual.fyd_cr3 = 0;
    return FYD_OK;

fyd_falha:
    fyd_liberar_quadros();
    fyd_proc_atual.fyd_estado = FYD_PROC_LIVRE;
    fyd_proc_atual.fyd_cr3 = 0;
    return fyd_r;
}

int fyd_userland_executar_arquivo(const char *fyd_caminho,
                                  int32_t *fyd_codigo_saida) {
    if (!fyd_caminho) return FYD_ERR_INVALIDO;
    int64_t fyd_lidos = fs_ler_arquivo(fyd_caminho, fyd_buffer_arquivo,
                                       FYD_ELF_MAX_BYTES);
    if (fyd_lidos <= 0) return FYD_ERR_NAO_ACHOU;
    if (fyd_lidos == (int64_t)FYD_ELF_MAX_BYTES)
        return FYD_ERR_SEM_MEM;   /* nao truncar em silencio */
    return fyd_userland_executar_elf(fyd_buffer_arquivo, (uint64_t)fyd_lidos,
                                     fyd_caminho, fyd_codigo_saida);
}

#endif /* !FYD_USERLAND_HOST */
