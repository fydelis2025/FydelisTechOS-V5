/* fydb.h — API pública do núcleo FYDB (Assembly x86_64)
 * Autor: Adiel Santos Fontes; Fase 1 sólida com Muse coautor.
 * Registros de tamanho fixo (1..512 bytes), slots contíguos.
 * ATENÇÃO Fase 1: buffers globais no Assembly = UM banco por processo
 * e sem reentrância. Quem chama de várias threads usa trava externa
 * (o fydb_server faz isso). */
#ifndef FYDB_H
#define FYDB_H
#include <stdint.h>
#include <stddef.h>

/* O núcleo Assembly usa a convenção System V (rdi, rsi, rdx, rcx).
 * No Windows x64 a convenção é outra (rcx, rdx, r8, r9); com MinGW/GCC
 * o atributo sysv_abi faz o C chamar o Assembly — e o Assembly chamar
 * as funcoes fs e fydperm — na convencao certa, sem tocar no nucleo. */
#ifdef _WIN32
#define FYD_ABI __attribute__((sysv_abi))
#else
#define FYD_ABI
#endif

#define FYDB_OK             0
#define FYDB_ERRO_IO        (-1)
#define FYDB_NAO_ENCONTRADO (-2)
#define FYDB_CHEIO          (-3)
#define FYDB_ERRO_PARAM     (-4)
#define FYDB_ERRO_PERM      (-5)

FYD_ABI int fydb_definir_credenciais(uint32_t fyd_uid, uint32_t fyd_gid);
FYD_ABI int fydb_init(int fyd_fd, uint64_t fyd_tam_registro, uint64_t fyd_max_registros);
FYD_ABI int fydb_ler(int fyd_fd, int64_t fyd_indice, void *fyd_buffer);
FYD_ABI int fydb_escrever(int fyd_fd, int64_t fyd_indice, const void *fyd_registro);
FYD_ABI int fydb_inserir(int fyd_fd, const void *fyd_registro); /* índice >=0 ou erro */
FYD_ABI int fydb_remover(int fyd_fd, int64_t fyd_indice);
FYD_ABI int fydb_buscar(int fyd_fd, const void *fyd_chave, uint64_t fyd_offset_campo,
                uint64_t fyd_tam_campo); /* índice >=0 ou erro */
FYD_ABI int fydb_contar(int fyd_fd);
FYD_ABI int fydb_capacidade(int fyd_fd);
FYD_ABI int fydb_proteger(int fyd_fd);
FYD_ABI int fydb_sincronizar(int fyd_fd);

/* Camada de arquivos que o Assembly importa (fs_posix.c) */
FYD_ABI long fs_lseek(int fyd_fd, long fyd_offset, int fyd_origem);
FYD_ABI long fs_ler(int fyd_fd, void *fyd_buf, size_t fyd_tam);
FYD_ABI long fs_escrever(int fyd_fd, const void *fyd_buf, size_t fyd_tam);
FYD_ABI long fs_fechar(int fyd_fd);
FYD_ABI long fs_fsync(int fyd_fd);

/* FydPerm (stub fiel em fydperm.c; estrutura de 16 bytes no cabeçalho) */
typedef struct {
    uint32_t fyd_modo;   /* estilo POSIX, ex.: 0600 octal = 0x180 */
    uint32_t fyd_uid;
    uint32_t fyd_gid;
    uint32_t fyd_flags;  /* bit0 = bloqueado */
} FydPerm;
FYD_ABI int fydperm_verificar(uint32_t fyd_uid, uint32_t fyd_gid, void *fyd_perm, uint32_t fyd_acesso);
FYD_ABI int fydperm_definir(void *fyd_perm, uint32_t fyd_modo, uint32_t fyd_uid, uint32_t fyd_gid);
FYD_ABI int fydperm_bloquear_fydb(void *fyd_perm);

#endif
