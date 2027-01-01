/* ============================================================================
 *  usuarios.c — Gestão Completa de Usuários no FYDB (FydelisTechOS)
 *  Integra:
 *    - fydb.asm     (armazenamento persistente em disco .fydb)
 *    - fycrypto.asm (derivação de chave PBKDF2-SHA256 + comparação constante)
 *    - fydperm.asm  (controle de permissões de acesso)
 *
 *  Compilação (freestanding / sem libc):
 *    gcc -ffreestanding -fno-stack-protector -mno-red-zone -O2 -c usuarios.c -o usuarios.o
 * ============================================================================ */

#include <stdint.h>
#include <stddef.h>
#include "security/fyd_usuarios.h"

#define USUARIO_PBKDF2_ITER 60000ULL
#define USUARIOS_MAX_REG 4096
#define FYDB_OK 0
#define FYDB_ERRO_IO -1
#define FYDB_NAO_ENCONTRADO -2
#define FYDB_CHEIO -3
#define FYDB_ERRO_PARAM -4
#define FYDB_ERRO_PERM -5
#define USR_OK 0
#define USR_ERRO_IO -1
#define USR_NAO_ENCONTRADO -2
#define USR_CHEIO -3
#define USR_PARAM_INVALIDO -4
#define USR_SEM_PERMISSAO -5
#define USR_JA_EXISTE -6
#define USR_SENHA_INVALIDA -7

/* ── Declarações das funções externas em Assembly ───────────────────────── */
/* fydb.asm */
extern int fydb_init(int fd, size_t tam_registro, uint32_t max_registros);
extern int fydb_ler(int fd, uint32_t indice, void *buffer);
extern int fydb_escrever(int fd, uint32_t indice, const void *registro);
extern int fydb_inserir(int fd, const void *registro);
extern int fydb_remover(int fd, uint32_t indice);
extern int fydb_buscar(int fd, const void *chave, size_t offset_campo, size_t tam_campo);
extern int fydb_contar(int fd);
extern int fydb_capacidade(int fd);
extern int fydb_proteger(int fd);
extern int fydb_sincronizar(int fd);
extern int fydb_definir_credenciais(uint32_t uid, uint32_t gid);

/* fycrypto.asm */
extern void pbkdf2_sha256(uint8_t *dk, const void *senha, size_t tam_senha,
                          const void *sal, size_t tam_sal, uint64_t iteracoes,
                          size_t dk_len);
extern void crypto_limpa_memoria(void *ptr, size_t tam);
extern int  crypto_compara_constante_tempo(const void *a, const void *b, size_t tam);

/* fydperm.asm */
extern int fydperm_inicializar(uint32_t uid_sistema, uint32_t gid_sistema);

/* ── Helpers freestanding (sem dependência de libc) ─────────────────────── */
static size_t str_len_segura(const char *s, size_t max_len) {
    size_t n = 0;
    if (!s) return 0;
    while (n < max_len && s[n] != '\0') {
        n++;
    }
    return n;
}

static void mem_zerar(void *dst, size_t tam) {
    uint8_t *p = (uint8_t *)dst;
    for (size_t i = 0; i < tam; i++) {
        p[i] = 0;
    }
}

static void mem_copiar(void *dst, const void *src, size_t tam) {
    uint8_t *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;
    for (size_t i = 0; i < tam; i++) {
        d[i] = s[i];
    }
}

/* Verifica via CPUID (EAX=1, ECX bit 30) se a CPU suporta RDRAND (evita #UD no QEMU) */
static int cpu_suporta_rdrand(void) {
    uint32_t eax = 1, ebx = 0, ecx = 0, edx = 0;
    __asm__ volatile (
        "cpuid"
        : "+a"(eax), "=b"(ebx), "=c"(ecx), "=d"(edx)
    );
    return (ecx & (1U << 30)) != 0;
}

/* Gerador de sal de 128 bits com verificação segura de RDRAND + fallback RDTSC/contador */
static void gerar_sal_128(uint8_t sal[USUARIO_SAL_TAM]) {
    static uint64_t contador_entropia = 0x517CC1B727220A95ULL;
    uint64_t r1 = 0, r2 = 0;
    int sucesso = 0;

    if (cpu_suporta_rdrand()) {
        uint8_t ok1 = 0, ok2 = 0;
        __asm__ volatile ("rdrand %0; setc %1" : "=r"(r1), "=qm"(ok1));
        __asm__ volatile ("rdrand %0; setc %1" : "=r"(r2), "=qm"(ok2));
        if (ok1 && ok2) {
            sucesso = 1;
        }
    }

    if (!sucesso) {
        uint32_t lo = 0, hi = 0;
        __asm__ volatile ("rdtsc" : "=a"(lo), "=d"(hi));
        uint64_t tsc = ((uint64_t)hi << 32) | lo;

        contador_entropia += 0x9E3779B97F4A7C15ULL;
        r1 = tsc ^ contador_entropia;
        r1 ^= (r1 >> 30);
        r1 *= 0xBF58476D1CE4E5B9ULL;
        r1 ^= (r1 >> 27);

        contador_entropia += 0x9E3779B97F4A7C15ULL;
        r2 = (tsc << 13) ^ contador_entropia;
        r2 ^= (r2 >> 31);
        r2 *= 0x94D049BB133111EBULL;
        r2 ^= (r2 >> 32);
    }

    mem_copiar(sal, &r1, 8);
    mem_copiar(sal + 8, &r2, 8);
}

/* ── Inicializa o banco de usuários em disco ────────────────────────────── */
int usuarios_abrir_banco(int fd, uint32_t max_usuarios) {
    if (max_usuarios == 0) {
        max_usuarios = USUARIOS_MAX_REG;
    }
    return fydb_init(fd, sizeof(UsuarioRegistro), max_usuarios);
}

/* ── Cria e persiste um novo usuário no disco (.fydb) ───────────────────── */
int usuario_criar(int fd,
                  uint32_t uid,
                  uint32_t gid,
                  const char *nome,
                  const char *senha,
                  uint32_t flags) {
    if (!nome || !senha) {
        return USR_PARAM_INVALIDO;
    }

    size_t tam_nome = str_len_segura(nome, USUARIO_NOME_MAX);
    size_t tam_senha = str_len_segura(senha, 128);

    if (tam_nome == 0 || tam_nome >= USUARIO_NOME_MAX || tam_senha == 0) {
        return USR_PARAM_INVALIDO;
    }

    char nome_pad[USUARIO_NOME_MAX];
    mem_zerar(nome_pad, USUARIO_NOME_MAX);
    mem_copiar(nome_pad, nome, tam_nome);

    /* Verifica duplicidade de nome */
    int idx_existente = fydb_buscar(fd,
                                    nome_pad,
                                    offsetof(UsuarioRegistro, nome),
                                    USUARIO_NOME_MAX);
    if (idx_existente >= 0) {
        return USR_JA_EXISTE;
    }
    if (idx_existente != FYDB_NAO_ENCONTRADO) {
        return idx_existente;
    }

    /* Verifica duplicidade de UID */
    int idx_uid = fydb_buscar(fd,
                              &uid,
                              offsetof(UsuarioRegistro, uid),
                              sizeof(uint32_t));
    if (idx_uid >= 0) {
        return USR_JA_EXISTE;
    }
    if (idx_uid != FYDB_NAO_ENCONTRADO) {
        return idx_uid;
    }

    UsuarioRegistro reg;
    mem_zerar(&reg, sizeof(UsuarioRegistro));
    reg.uid   = uid;
    reg.gid   = gid;
    reg.ativo = 1; reg.versao = 2;
    reg.flags = flags;
    mem_copiar(reg.nome, nome_pad, USUARIO_NOME_MAX);

    gerar_sal_128(reg.sal);
    pbkdf2_sha256(reg.hash_senha,
                  senha,
                  tam_senha,
                  reg.sal,
                  USUARIO_SAL_TAM,
                  USUARIO_PBKDF2_ITER,
                  USUARIO_HASH_TAM);

    int res = fydb_inserir(fd, &reg);
    crypto_limpa_memoria(&reg, sizeof(UsuarioRegistro));

    if (res < 0) {
        return res;
    }

    return USR_OK;
}

/* ── Lê um usuário do disco pelo nome de login ──────────────────────────── */
int usuario_ler_por_nome(int fd, const char *nome, UsuarioRegistro *out_usuario) {
    if (!nome || !out_usuario) {
        return USR_PARAM_INVALIDO;
    }

    size_t tam_nome = str_len_segura(nome, USUARIO_NOME_MAX);
    if (tam_nome == 0 || tam_nome >= USUARIO_NOME_MAX) {
        return USR_PARAM_INVALIDO;
    }

    char nome_pad[USUARIO_NOME_MAX];
    mem_zerar(nome_pad, USUARIO_NOME_MAX);
    mem_copiar(nome_pad, nome, tam_nome);

    int indice = fydb_buscar(fd,
                             nome_pad,
                             offsetof(UsuarioRegistro, nome),
                             USUARIO_NOME_MAX);
    if (indice < 0) {
        return indice;
    }

    int rc = fydb_ler(fd, (uint32_t)indice, out_usuario);
    if (rc != FYDB_OK) {
        return rc;
    }

    return USR_OK;
}

/* ── Lê um usuário do disco pelo UID ────────────────────────────────────── */
int usuario_ler_por_uid(int fd, uint32_t uid, UsuarioRegistro *out_usuario) {
    if (!out_usuario) {
        return USR_PARAM_INVALIDO;
    }

    int indice = fydb_buscar(fd,
                             &uid,
                             offsetof(UsuarioRegistro, uid),
                             sizeof(uint32_t));
    if (indice < 0) {
        return indice;
    }

    return fydb_ler(fd, (uint32_t)indice, out_usuario);
}

/* ── Autentica um usuário lendo do disco e validando hash em tempo constante */
int usuario_autenticar(int fd,
                       const char *nome,
                       const char *senha,
                       UsuarioRegistro *out_usuario) {
    if (!nome || !senha) {
        return USR_PARAM_INVALIDO;
    }

    UsuarioRegistro reg;
    int rc = usuario_ler_por_nome(fd, nome, &reg);
    if (rc != USR_OK) {
        return rc;
    }

    if (!reg.ativo) {
        crypto_limpa_memoria(&reg, sizeof(UsuarioRegistro));
        return USR_SEM_PERMISSAO;
    }

    uint8_t hash_calculado[USUARIO_HASH_TAM];
    size_t tam_senha = str_len_segura(senha, 128);

    pbkdf2_sha256(hash_calculado,
                  senha,
                  tam_senha,
                  reg.sal,
                  USUARIO_SAL_TAM,
                  USUARIO_PBKDF2_ITER,
                  USUARIO_HASH_TAM);

    int valido = crypto_compara_constante_tempo(hash_calculado,
                                                reg.hash_senha,
                                                USUARIO_HASH_TAM);

    crypto_limpa_memoria(hash_calculado, USUARIO_HASH_TAM);

    if (!valido) {
        crypto_limpa_memoria(&reg, sizeof(UsuarioRegistro));
        return USR_SENHA_INVALIDA;
    }

    if (out_usuario) {
        mem_copiar(out_usuario, &reg, sizeof(UsuarioRegistro));
    }

    crypto_limpa_memoria(&reg, sizeof(UsuarioRegistro));
    return USR_OK;
}

/* ── Altera a senha de um usuário existente com novo sal e regrava no disco ─ */
int usuario_alterar_senha(int fd, const char *nome, const char *nova_senha) {
    if (!nome || !nova_senha) {
        return USR_PARAM_INVALIDO;
    }

    size_t tam_nome = str_len_segura(nome, USUARIO_NOME_MAX);
    size_t tam_senha = str_len_segura(nova_senha, 128);

    if (tam_nome == 0 || tam_nome >= USUARIO_NOME_MAX || tam_senha == 0) {
        return USR_PARAM_INVALIDO;
    }

    char nome_pad[USUARIO_NOME_MAX];
    mem_zerar(nome_pad, USUARIO_NOME_MAX);
    mem_copiar(nome_pad, nome, tam_nome);

    int indice = fydb_buscar(fd,
                             nome_pad,
                             offsetof(UsuarioRegistro, nome),
                             USUARIO_NOME_MAX);
    if (indice < 0) {
        return indice;
    }

    UsuarioRegistro reg;
    int rc = fydb_ler(fd, (uint32_t)indice, &reg);
    if (rc != FYDB_OK) {
        return rc;
    }

    /* Gera novo sal e recalcula PBKDF2-SHA256 */
    gerar_sal_128(reg.sal);
    pbkdf2_sha256(reg.hash_senha,
                  nova_senha,
                  tam_senha,
                  reg.sal,
                  USUARIO_SAL_TAM,
                  USUARIO_PBKDF2_ITER,
                  USUARIO_HASH_TAM);

    rc = fydb_escrever(fd, (uint32_t)indice, &reg);
    crypto_limpa_memoria(&reg, sizeof(UsuarioRegistro));

    return (rc == FYDB_OK) ? USR_OK : rc;
}

/* ── Ativa ou desativa uma conta sem apagar o registro do disco ─────────── */
int usuario_definir_ativo(int fd, uint32_t uid, uint8_t ativo) {
    int indice = fydb_buscar(fd,
                             &uid,
                             offsetof(UsuarioRegistro, uid),
                             sizeof(uint32_t));
    if (indice < 0) {
        return indice;
    }

    UsuarioRegistro reg;
    int rc = fydb_ler(fd, (uint32_t)indice, &reg);
    if (rc != FYDB_OK) {
        return rc;
    }

    reg.ativo = ativo ? 1 : 0;
    rc = fydb_escrever(fd, (uint32_t)indice, &reg);
    crypto_limpa_memoria(&reg, sizeof(UsuarioRegistro));

    return (rc == FYDB_OK) ? USR_OK : rc;
}

/* ── Remove definitivamente o usuário e libera o slot no .fydb ──────────── */
int usuario_remover(int fd, uint32_t uid) {
    int indice = fydb_buscar(fd,
                             &uid,
                             offsetof(UsuarioRegistro, uid),
                             sizeof(uint32_t));
    if (indice < 0) {
        return indice;
    }

    int rc = fydb_remover(fd, (uint32_t)indice);
    return (rc == FYDB_OK) ? USR_OK : rc;
}

int usuario_atualizar_registro(int fd,const UsuarioRegistro*reg){
 if(!reg)return USR_PARAM_INVALIDO;char nome_pad[USUARIO_NOME_MAX];mem_zerar(nome_pad,sizeof(nome_pad));mem_copiar(nome_pad,reg->nome,USUARIO_NOME_MAX);
 int idx=fydb_buscar(fd,nome_pad,offsetof(UsuarioRegistro,nome),USUARIO_NOME_MAX);if(idx<0)return idx;
 return fydb_escrever(fd,(uint32_t)idx,reg);
}
int usuario_importar_legado(int fd,uint32_t uid,uint32_t gid,const char*nome,const uint8_t hash[32],uint32_t flags){
 if(!nome||!hash)return USR_PARAM_INVALIDO;size_t n=str_len_segura(nome,USUARIO_NOME_MAX);if(!n||n>=USUARIO_NOME_MAX)return USR_PARAM_INVALIDO;
 UsuarioRegistro reg;mem_zerar(&reg,sizeof(reg));reg.uid=uid;reg.gid=gid;reg.ativo=1;reg.versao=2;reg.flags=flags;
 mem_copiar(reg.nome,nome,n);mem_copiar(reg.hash_senha,hash,32);int r=fydb_inserir(fd,&reg);crypto_limpa_memoria(&reg,sizeof(reg));return r<0?r:USR_OK;
}
