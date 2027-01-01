/* Lixeira do FydelisTechOS (fyd_). Autor: Adiel Santos Fontes. */
#include "core/fyd_lixeira.h"
#include "core/fyd_json.h"
#include "security/fyd_audit.h"
#include <stdint.h>

extern uint64_t fs_existe(const char *);
extern uint64_t fs_criar_pasta(const char *);
extern uint64_t fs_copiar(const char *, const char *);
extern uint64_t fs_remover(const char *);
extern int64_t fs_ler_arquivo(const char *, void *, uint64_t);
extern uint64_t salvar_arquivo(const char *, const void *, uint64_t);
extern long fs_listar_dir(const char *, char *, size_t);

#define FYD_LIX_DIR "/fyd/lixeira"
#define FYD_LIX_INDICE "/fyd/lixeira/indice.json"
#define FYD_LIX_MAX 32

static size_t ln(const char *s) { size_t n = 0; while (s && s[n]) n++; return n; }
static void cp(char *d, const char *s, size_t m) {
    size_t i = 0; while (s && s[i] && i + 1 < m) { d[i] = s[i]; i++; }
    if (m) d[i] = 0;
}
static int eq(const char *a, const char *b) {
    size_t i = 0; while (a[i] && b[i]) { if (a[i] != b[i]) return 0; i++; }
    return a[i] == b[i];
}
static int comeca(const char *s, const char *p) {
    size_t i = 0; while (p[i]) { if (s[i] != p[i]) return 0; i++; } return 1;
}
static void msg_set(char *msg, size_t tam, const char *txt) {
    if (msg && tam) cp(msg, txt, tam);
}
static int protegido(const char *caminho) {
    /* Sistema nao vai para a lixeira: login/fydb/auditoria/config. */
    static const char *vetados[] = {
        "/fyd/seguranca", "/fyd/config", "/fyd/dados", "/fyd/lixeira",
        "/fyd/configuracao", 0
    };
    for (int i = 0; vetados[i]; i++)
        if (comeca(caminho, vetados[i])) return 1;
    if (eq(caminho, "/fyd") || eq(caminho, "/")) return 1;
    return 0;
}
static void garantir_pasta(void) {
    if (!fs_existe("/fyd")) fs_criar_pasta("/fyd");
    if (!fs_existe(FYD_LIX_DIR)) fs_criar_pasta(FYD_LIX_DIR);
}
static int ler_indice(FydLixeiraItem *itens, int max_itens) {
    garantir_pasta();
    static char buf[8192];
    int64_t n = fs_ler_arquivo(FYD_LIX_INDICE, buf, sizeof(buf) - 1);
    if (n <= 0) return 0;
    buf[n] = 0;
    int total = 0;
    char *linha = buf;
    while (*linha && total < max_itens) {
        char *fim = linha;
        while (*fim && *fim != '\n') fim++;
        char guarda = *fim; *fim = 0;
        if (linha[0] == '{') {
            FydLixeiraItem *it = &itens[total];
            it->nome[0] = 0; it->origem[0] = 0;
            if (fyd_json_obter_texto(linha, ln(linha), "nome",
                                     it->nome, sizeof(it->nome), 0) == 0 &&
                fyd_json_obter_texto(linha, ln(linha), "origem",
                                     it->origem, sizeof(it->origem), 0) == 0 &&
                it->nome[0])
                total++;
        }
        if (!guarda) break;
        linha = fim + 1;
    }
    return total;
}
static int gravar_indice(FydLixeiraItem *itens, int total) {
    static char buf[8192];
    size_t p = 0;
    for (int i = 0; i < total; i++) {
        char nome_e[192], origem_e[512];
        if (fyd_json_escapar(itens[i].nome, nome_e, sizeof(nome_e)) < 0) return -1;
        if (fyd_json_escapar(itens[i].origem, origem_e, sizeof(origem_e)) < 0) return -1;
        const char *partes[5] = { "{\"nome\":\"", nome_e,
                                  "\",\"origem\":\"", origem_e, "\"}\n" };
        for (int k = 0; k < 5; k++) {
            size_t m = ln(partes[k]);
            if (p + m >= sizeof(buf)) return -1;
            for (size_t q = 0; q < m; q++) buf[p++] = partes[k][q];
        }
    }
    garantir_pasta();
    return salvar_arquivo(FYD_LIX_INDICE, buf, p) ? 0 : -1;
}
static void caminho_guardado(const char *nome, char *saida, size_t tam) {
    cp(saida, FYD_LIX_DIR "/", tam);
    size_t p = ln(saida);
    cp(saida + p, nome, tam - p);
}
int fyd_lixeira_enviar(const char *caminho, char *msg, size_t tam_msg) {
    if (!caminho || !caminho[0]) { msg_set(msg, tam_msg, "Nada selecionado"); return -1; }
    if (protegido(caminho)) {
        msg_set(msg, tam_msg, "Arquivo do sistema protegido: nao vai p/ lixeira");
        return -2;
    }
    if (!fs_existe(caminho)) { msg_set(msg, tam_msg, "Arquivo nao encontrado"); return -3; }
    /* pasta nao copia: so arquivo (honesto, sem apagar a pasta) */
    { static char probe[64];
      if (fs_listar_dir(caminho, probe, sizeof(probe)) >= 0) {
          msg_set(msg, tam_msg, "Pasta nao vai p/ lixeira nesta versao (so arquivo)");
          return -4;
      } }
    garantir_pasta();
    const char *base = caminho;
    for (size_t i = 0; caminho[i]; i++) if (caminho[i] == '/') base = caminho + i + 1;
    char nome[64]; cp(nome, base, sizeof(nome));
    char destino[192]; caminho_guardado(nome, destino, sizeof(destino));
    for (int tentativa = 1; fs_existe(destino) && tentativa < 100; tentativa++) {
        /* nome1, nome2... antes da extensao quando couber no 8.3 */
        char novo[64]; cp(novo, base, sizeof(novo));
        size_t m = ln(novo);
        if (m + 2 < sizeof(novo)) {
            novo[m] = (char)('0' + (tentativa % 10));
            novo[m + 1] = 0;
        }
        cp(nome, novo, sizeof(nome));
        caminho_guardado(nome, destino, sizeof(destino));
    }
    if (fs_existe(destino)) { msg_set(msg, tam_msg, "Lixeira cheia de nomes iguais"); return -5; }
    if (!fs_copiar(caminho, destino)) {
        msg_set(msg, tam_msg, "Falha ao copiar para a lixeira (nada apagado)");
        return -6;
    }
    FydLixeiraItem itens[FYD_LIX_MAX];
    int total = ler_indice(itens, FYD_LIX_MAX);
    if (total >= FYD_LIX_MAX) {
        fs_remover(destino);
        msg_set(msg, tam_msg, "Lixeira cheia (32 itens): esvazie ou restaure");
        return -7;
    }
    cp(itens[total].nome, nome, sizeof(itens[total].nome));
    cp(itens[total].origem, caminho, sizeof(itens[total].origem));
    if (gravar_indice(itens, total + 1) != 0) {
        fs_remover(destino);
        msg_set(msg, tam_msg, "Falha ao registrar na lixeira (nada apagado)");
        return -8;
    }
    if (!fs_remover(caminho)) {
        msg_set(msg, tam_msg, "Copiado p/ lixeira, mas origem nao saiu");
        return -9;
    }
    audit_registrar(AUDIT_ARQUIVO_EXCLUIDO, AUDIT_INFO, caminho,
                    "enviado para a lixeira (restauravel)");
    msg_set(msg, tam_msg, "Enviado para a lixeira (da para restaurar)");
    return 0;
}
int fyd_lixeira_listar(FydLixeiraItem *itens, int max_itens) {
    if (!itens || max_itens <= 0) return 0;
    return ler_indice(itens, max_itens < FYD_LIX_MAX ? max_itens : FYD_LIX_MAX);
}
int fyd_lixeira_restaurar(int indice, char *msg, size_t tam_msg) {
    FydLixeiraItem itens[FYD_LIX_MAX];
    int total = ler_indice(itens, FYD_LIX_MAX);
    if (indice < 0 || indice >= total) { msg_set(msg, tam_msg, "Selecione um item"); return -1; }
    char guardado[192];
    caminho_guardado(itens[indice].nome, guardado, sizeof(guardado));
    if (fs_existe(itens[indice].origem)) {
        msg_set(msg, tam_msg, "Ja existe arquivo no lugar de origem");
        return -2;
    }
    if (!fs_copiar(guardado, itens[indice].origem)) {
        msg_set(msg, tam_msg, "Falha ao restaurar (item continua na lixeira)");
        return -3;
    }
    fs_remover(guardado);
    char origem[160]; cp(origem, itens[indice].origem, sizeof(origem));
    for (int i = indice; i + 1 < total; i++) itens[i] = itens[i + 1];
    gravar_indice(itens, total - 1);
    audit_registrar(AUDIT_ARQUIVO_CRIADO, AUDIT_INFO, origem,
                    "restaurado da lixeira");
    msg_set(msg, tam_msg, "Restaurado para o lugar de origem");
    return 0;
}
int fyd_lixeira_esvaziar(char *msg, size_t tam_msg) {
    /* Quem chama ja confirmou na tela: aqui apaga definitivo. */
    FydLixeiraItem itens[FYD_LIX_MAX];
    int total = ler_indice(itens, FYD_LIX_MAX);
    for (int i = 0; i < total; i++) {
        char guardado[192];
        caminho_guardado(itens[i].nome, guardado, sizeof(guardado));
        fs_remover(guardado);
    }
    gravar_indice(itens, 0);
    audit_registrar(AUDIT_ARQUIVO_EXCLUIDO, AUDIT_AVISO, FYD_LIX_DIR,
                    "lixeira esvaziada apos confirmacao do dono");
    msg_set(msg, tam_msg, total ? "Lixeira esvaziada (definitivo)" : "Lixeira ja vazia");
    return 0;
}
