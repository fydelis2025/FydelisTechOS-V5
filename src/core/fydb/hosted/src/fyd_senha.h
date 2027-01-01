/* fyd_senha.h — senha de login do FydelisTechOS guardada no FYDB.
 * Autor: Adiel Santos Fontes · Muse coautor.
 * Senha nunca em texto puro: PBKDF2-HMAC-SHA256 com salt aleatório de
 * 16 bytes e 210 mil iterações. Formato guardado:
 *   pbkdf2-sha256$210000$<salt hex>$<hash hex>
 * Hash não vai para log, auditoria nem tela (só máscara). */
#ifndef FYD_SENHA_H
#define FYD_SENHA_H
#include <stddef.h>

#define FYD_SENHA_ITERACOES 210000
#define FYD_SENHA_TAM_GUARDADA 160

/* Gera o texto guardado a partir da senha. 0 ok, -1 erro. */
int fyd_senha_gerar(const char *fyd_senha, char *fyd_saida, size_t fyd_tam);
/* 1 confere, 0 não confere, -1 formato inválido. Comparação em tempo
 * constante sobre o hash derivado. */
int fyd_senha_conferir(const char *fyd_senha, const char *fyd_guardada);
int fyd_senha_formato_hash(const char *fyd_texto);

#endif
