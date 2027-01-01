#ifndef FYD_USUARIOS_H
#define FYD_USUARIOS_H
#include <stdint.h>
#include <stddef.h>
#define USUARIO_NOME_MAX 32
#define USUARIO_SAL_TAM 16
#define USUARIO_HASH_TAM 32
#define USUARIO_FLAG_ADMIN 0x1u
#define USUARIO_FLAG_TROCAR_SENHA 0x2u
#define USUARIO_FLAG_LEGADO_SHA256 0x4u
typedef struct __attribute__((packed)) {
    uint32_t uid; uint32_t gid; uint8_t ativo;
    uint8_t tentativas; uint8_t bloqueado; uint8_t versao;
    char nome[USUARIO_NOME_MAX]; uint8_t sal[USUARIO_SAL_TAM];
    uint8_t hash_senha[USUARIO_HASH_TAM]; uint32_t flags;
} UsuarioRegistro;
_Static_assert(sizeof(UsuarioRegistro)==96,"UsuarioRegistro deve ter 96 bytes");
int usuarios_abrir_banco(int fd,uint32_t max_usuarios);
int usuario_criar(int fd,uint32_t uid,uint32_t gid,const char*nome,const char*senha,uint32_t flags);
int usuario_ler_por_nome(int fd,const char*nome,UsuarioRegistro*out);
int usuario_ler_por_uid(int fd,uint32_t uid,UsuarioRegistro*out);
int usuario_autenticar(int fd,const char*nome,const char*senha,UsuarioRegistro*out);
int usuario_alterar_senha(int fd,const char*nome,const char*nova_senha);
int usuario_definir_ativo(int fd,uint32_t uid,uint8_t ativo);
int usuario_remover(int fd,uint32_t uid);
int usuario_atualizar_registro(int fd,const UsuarioRegistro*reg);
int usuario_importar_legado(int fd,uint32_t uid,uint32_t gid,const char*nome,const uint8_t hash_sha256[32],uint32_t flags);
#endif
