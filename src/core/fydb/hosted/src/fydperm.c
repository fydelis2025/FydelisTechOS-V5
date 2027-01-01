/* fydperm.c — stub fiel do FydPerm para teste no Linux/Windows.
 * No FydelisTechOS quem implementa é o fydperm.asm do Adiel; aqui a
 * mesma assinatura e a mesma estrutura de 16 bytes, com regra POSIX:
 * modo 0600 = dono lê/escreve; grupo/outros conforme bits; uid 0 (sistema)
 * passa, exceto banco bloqueado (só o sistema destrava numa fase futura).
 * Bits de acesso (iguais ao Assembly): exec=1, escrita=2, leitura=4,
 * repetidos para dono/grupo/outros como no POSIX (rwx por classe). */
#include "fydb.h"
#include <string.h>

#define FYD_PERM_BLOQUEADO 0x1u

FYD_ABI int fydperm_definir(void *fyd_perm_ptr, uint32_t fyd_modo, uint32_t fyd_uid, uint32_t fyd_gid) {
    if (!fyd_perm_ptr) return -1;
    FydPerm *fyd_p = (FydPerm *)fyd_perm_ptr;
    fyd_p->fyd_modo = fyd_modo;
    fyd_p->fyd_uid = fyd_uid;
    fyd_p->fyd_gid = fyd_gid;
    fyd_p->fyd_flags = 0;
    return 0;
}

FYD_ABI int fydperm_bloquear_fydb(void *fyd_perm_ptr) {
    if (!fyd_perm_ptr) return -1;
    FydPerm *fyd_p = (FydPerm *)fyd_perm_ptr;
    fyd_p->fyd_flags |= FYD_PERM_BLOQUEADO;
    fyd_p->fyd_modo = 0;
    return 0;
}

FYD_ABI int fydperm_verificar(uint32_t fyd_uid, uint32_t fyd_gid, void *fyd_perm_ptr, uint32_t fyd_acesso) {
    if (!fyd_perm_ptr) return -1;
    FydPerm *fyd_p = (FydPerm *)fyd_perm_ptr;
    if (fyd_uid == 0) return 0; /* sistema/root */
    if (fyd_p->fyd_flags & FYD_PERM_BLOQUEADO) return -1;
    uint32_t fyd_bits;
    if (fyd_uid == fyd_p->fyd_uid)      fyd_bits = (fyd_p->fyd_modo >> 6) & 0x7;
    else if (fyd_gid == fyd_p->fyd_gid) fyd_bits = (fyd_p->fyd_modo >> 3) & 0x7;
    else                                fyd_bits = fyd_p->fyd_modo & 0x7;
    /* acesso usa os mesmos bits (leitura=4, escrita=2, exec=1) */
    return ((fyd_bits & fyd_acesso) == fyd_acesso) ? 0 : -1;
}
