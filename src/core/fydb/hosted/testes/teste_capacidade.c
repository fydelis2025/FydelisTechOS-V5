/* teste_capacidade.c — carga, índice, queda, backup, blob e senha.
 * Autor: Adiel Santos Fontes · Muse coautor. */
#include "../src/fyd_capacidade.h"
#include "../src/fyd_senha.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/stat.h>

static int fyd_falhas = 0;
static void fyd_checar(const char *fyd_nome, int fyd_ok) {
    printf("  %s  %s\n", fyd_ok ? "ok  " : "FALHA", fyd_nome);
    if (!fyd_ok) fyd_falhas++;
}

typedef struct { long fyd_total; char fyd_ultimo[256]; } FydCtx;
static int fyd_visitar(uint64_t fyd_id, const char *fyd_payload, size_t fyd_tam, void *fyd_ctx) {
    (void)fyd_id; (void)fyd_tam;
    FydCtx *fyd_c = (FydCtx *)fyd_ctx;
    fyd_c->fyd_total++;
    snprintf(fyd_c->fyd_ultimo, sizeof fyd_c->fyd_ultimo, "%s", fyd_payload);
    return 0;
}

static double fyd_agora(void) {
    struct timespec fyd_ts;
    clock_gettime(CLOCK_MONOTONIC, &fyd_ts);
    return fyd_ts.tv_sec + fyd_ts.tv_nsec / 1e9;
}

int main(void) {
    char fyd_dir[] = "/tmp/fydb-capacidade-teste-XXXXXX";
    if (!mkdtemp(fyd_dir)) { perror("mkdtemp"); return 1; }
    char fyd_caminho[512];
    snprintf(fyd_caminho, sizeof fyd_caminho, "%s/clientes.fydb", fyd_dir);
    printf("== FYDB Fase 3: capacidade ==\n");

    FydTabelaCap *fyd_t = NULL;
    char fyd_erro[256] = "";
    fyd_checar("abrir tabela capacidade 1 milhao",
               fyd_cap_abrir(fyd_caminho, 1000000, NULL, NULL, &fyd_t,
                             fyd_erro, sizeof fyd_erro) == FYD_CAP_OK);
    if (!fyd_t) { printf("%s\n", fyd_erro); return 1; }
    FydCapInfo fyd_info;
    fyd_cap_info(fyd_t, &fyd_info);
    fyd_checar("arquivo nasce pequeno, sem pre-alocar GB", fyd_info.fyd_arquivo_bytes <= 256);

    /* registro pequeno nao desperdica 512 bytes */
    uint64_t fyd_id = 0;
    fyd_cap_inserir(fyd_t, "1|Adiel|Salvador", &fyd_id);
    fyd_cap_info(fyd_t, &fyd_info);
    fyd_checar("registro pequeno ocupa pouco", fyd_info.fyd_arquivo_bytes < 256);

    /* registro maior que 512 bytes: texto longo/JSON */
    char *fyd_longo = (char *)malloc(20000);
    strcpy(fyd_longo, "2|");
    for (int fyd_i = 0; fyd_i < 400; fyd_i++) strcat(fyd_longo, "{\"cidade\":\"Salvador\"}");
    strcat(fyd_longo, "|Salvador");
    uint64_t fyd_id_longo = 0;
    fyd_checar("registro maior que 512 bytes entra",
               fyd_cap_inserir(fyd_t, fyd_longo, &fyd_id_longo) == FYD_CAP_OK);
    char *fyd_lido = NULL;
    fyd_checar("registro longo volta igual",
               fyd_cap_ler(fyd_t, fyd_id_longo, &fyd_lido) == FYD_CAP_OK &&
               fyd_lido && strcmp(fyd_lido, fyd_longo) == 0);
    free(fyd_lido);
    free(fyd_longo);

    /* carga real em lote: 100 mil registros */
    double fyd_inicio = fyd_agora();
    fyd_checar("lote inicia", fyd_cap_lote_iniciar(fyd_t) == FYD_CAP_OK);
    int fyd_ok_carga = 1;
    for (int fyd_i = 0; fyd_i < 100000; fyd_i++) {
        char fyd_payload[128];
        snprintf(fyd_payload, sizeof fyd_payload, "%d|cliente-%d|cidade-%d",
                 fyd_i + 100, fyd_i, fyd_i % 50);
        uint64_t fyd_novo = 0;
        if (fyd_cap_inserir(fyd_t, fyd_payload, &fyd_novo) != FYD_CAP_OK) { fyd_ok_carga = 0; break; }
    }
    fyd_checar("100 mil registros inseridos", fyd_ok_carga);
    fyd_checar("lote confirma", fyd_cap_lote_confirmar(fyd_t) == FYD_CAP_OK);
    double fyd_tempo_carga = fyd_agora() - fyd_inicio;
    fyd_cap_info(fyd_t, &fyd_info);
    printf("  carga: %llu registros, arquivo %.2f MB, %.2f s\n",
           (unsigned long long)fyd_info.fyd_registros,
           fyd_info.fyd_arquivo_bytes / 1048576.0, fyd_tempo_carga);
    fyd_checar("contagem da carga confere", fyd_info.fyd_registros == 100002);

    /* indice por campo frequente contra varredura */
    FydCtx fyd_ctx = {0, ""};
    double fyd_t0 = fyd_agora();
    fyd_cap_buscar_campo(fyd_t, 2, "cidade-7", fyd_visitar, &fyd_ctx);
    double fyd_tempo_indice_frio = fyd_agora() - fyd_t0;
    fyd_cap_info(fyd_t, &fyd_info);
    printf("  indice frio: %ld achados, examinados=%llu, %.3f s\n",
           fyd_ctx.fyd_total, (unsigned long long)fyd_info.fyd_examinados, fyd_tempo_indice_frio);
    fyd_checar("indice acha os da cidade-7", fyd_ctx.fyd_total == 2000);
    fyd_checar("indice examina so os que casam", fyd_info.fyd_examinados == 2000);

    FydCtx fyd_ctx2 = {0, ""};
    fyd_cap_buscar_campo(fyd_t, 1, "cliente-99999", fyd_visitar, &fyd_ctx2);
    fyd_ctx2.fyd_total = 0;
    fyd_t0 = fyd_agora();
    for (int fyd_i = 0; fyd_i < 100; fyd_i++) {
        fyd_ctx2.fyd_total = 0;
        fyd_cap_buscar_campo(fyd_t, 1, "cliente-99999", fyd_visitar, &fyd_ctx2);
    }
    double fyd_tempo_indice = (fyd_agora() - fyd_t0) / 100;
    FydCtx fyd_ctx3 = {0, ""};
    fyd_t0 = fyd_agora();
    fyd_cap_iterar(fyd_t, fyd_visitar, &fyd_ctx3);
    double fyd_tempo_linear = fyd_agora() - fyd_t0;
    printf("  busca cliente-99999: indice %.6f s, varredura %.4f s\n",
           fyd_tempo_indice, fyd_tempo_linear);
    fyd_checar("indice acha cliente unico", fyd_ctx2.fyd_total == 1);

    /* remover e atualizar mantem indice */
    fyd_checar("remover registro", fyd_cap_remover(fyd_t, 0) == FYD_CAP_OK);
    FydCtx fyd_ctx4 = {0, ""};
    fyd_cap_buscar_campo(fyd_t, 2, "Salvador", fyd_visitar, &fyd_ctx4);
    fyd_checar("removido sai do indice", fyd_ctx4.fyd_total == 1);

    /* blob separado com CRC */
    unsigned char fyd_blob_dados[5000];
    for (int fyd_i = 0; fyd_i < 5000; fyd_i++) fyd_blob_dados[fyd_i] = (unsigned char)(fyd_i % 251);
    char fyd_token[128] = "";
    fyd_checar("blob grava", fyd_cap_blob_gravar(fyd_t, 1, 1, fyd_blob_dados,
                                                 sizeof fyd_blob_dados,
                                                 fyd_token, sizeof fyd_token) == FYD_CAP_OK);
    unsigned char *fyd_blob_lido = NULL;
    size_t fyd_blob_tam = 0;
    uint32_t fyd_blob_crc = 0;
    fyd_checar("blob volta igual com CRC",
               fyd_cap_blob_ler(fyd_t, fyd_token, &fyd_blob_lido, &fyd_blob_tam,
                                &fyd_blob_crc) == FYD_CAP_OK &&
               fyd_blob_tam == sizeof fyd_blob_dados &&
               memcmp(fyd_blob_lido, fyd_blob_dados, fyd_blob_tam) == 0 &&
               fyd_blob_crc == fyd_cap_crc32(fyd_blob_dados, sizeof fyd_blob_dados));
    free(fyd_blob_lido);

    /* backup verificado e restauracao */
    char fyd_prefixo[512];
    snprintf(fyd_prefixo, sizeof fyd_prefixo, "%s/backup-clientes", fyd_dir);
    fyd_checar("backup cria", fyd_cap_backup(fyd_t, fyd_prefixo, fyd_erro, sizeof fyd_erro) == FYD_CAP_OK);
    uint64_t fyd_id_extra = 0;
    fyd_cap_inserir(fyd_t, "999999|depois-do-backup|Salvador", &fyd_id_extra);
    fyd_checar("restaurar volta ao backup",
               fyd_cap_restaurar(fyd_t, fyd_prefixo, fyd_erro, sizeof fyd_erro) == FYD_CAP_OK);
    FydCtx fyd_ctx5 = {0, ""};
    fyd_cap_buscar_campo(fyd_t, 1, "depois-do-backup", fyd_visitar, &fyd_ctx5);
    fyd_checar("registro pos-backup sumiu na restauracao", fyd_ctx5.fyd_total == 0);
    fyd_cap_info(fyd_t, &fyd_info);
    fyd_checar("contagem restaurada confere", fyd_info.fyd_registros == 100001);

    /* indice corrompido nao perde dado */
    fyd_cap_fechar(fyd_t);
    char fyd_idx[600];
    snprintf(fyd_idx, sizeof fyd_idx, "%s.idx", fyd_caminho);
    FILE *fyd_f = fopen(fyd_idx, "wb");
    if (fyd_f) { fputs("lixo-lixo-lixo", fyd_f); fclose(fyd_f); }
    fyd_t = NULL;
    fyd_checar("reabre com indice corrompido",
               fyd_cap_abrir(fyd_caminho, 1000000, NULL, NULL, &fyd_t,
                             fyd_erro, sizeof fyd_erro) == FYD_CAP_OK);
    FydCtx fyd_ctx6 = {0, ""};
    fyd_cap_buscar_campo(fyd_t, 1, "cliente-12345", fyd_visitar, &fyd_ctx6);
    fyd_checar("dado continua la apos indice corrompido", fyd_ctx6.fyd_total == 1);
    fyd_checar("reconstruir indice", fyd_cap_reconstruir_indice(fyd_t) == FYD_CAP_OK);
    fyd_cap_fechar(fyd_t);

    /* queda no meio da escrita: journal + cauda incompleta */
    fyd_f = fopen(fyd_caminho, "ab");
    unsigned char fyd_lixo[20] = {'F','Y','R','4',1,0};
    size_t fyd_escrito = fwrite(fyd_lixo, 1, sizeof fyd_lixo, fyd_f);
    (void)fyd_escrito;
    fclose(fyd_f);
    char fyd_journal[600];
    snprintf(fyd_journal, sizeof fyd_journal, "%s.journal", fyd_caminho);
    fyd_f = fopen(fyd_journal, "wb");
    unsigned char fyd_jbuf[32];
    memset(fyd_jbuf, 0, sizeof fyd_jbuf);
    memcpy(fyd_jbuf, "FYJ4", 4);
    fclose(fyd_f);
    fyd_t = NULL;
    fyd_checar("reabre apos queda simulada",
               fyd_cap_abrir(fyd_caminho, 1000000, NULL, NULL, &fyd_t,
                             fyd_erro, sizeof fyd_erro) == FYD_CAP_OK);
    fyd_cap_info(fyd_t, &fyd_info);
    fyd_checar("cauda incompleta nao corrompe", fyd_info.fyd_registros == 100001);
    uint64_t fyd_id_pos = 0;
    fyd_checar("grava depois da recuperacao",
               fyd_cap_inserir(fyd_t, "888888|pos-queda|Salvador", &fyd_id_pos) == FYD_CAP_OK);
    fyd_cap_fechar(fyd_t);

    /* senha: hash forte, confere certo e errado */
    char fyd_hash[FYD_SENHA_TAM_GUARDADA];
    fyd_checar("hash de senha gera", fyd_senha_gerar("senha-de-teste", fyd_hash, sizeof fyd_hash) == 0);
    fyd_checar("hash nao contem a senha", strstr(fyd_hash, "senha-de-teste") == NULL);
    fyd_checar("senha certa confere", fyd_senha_conferir("senha-de-teste", fyd_hash) == 1);
    fyd_checar("senha errada nao confere", fyd_senha_conferir("outra-senha", fyd_hash) == 0);

    printf("\n%s\n", fyd_falhas ? "capacidade: FALHAS" : "capacidade: tudo ok");
    return fyd_falhas ? 1 : 0;
}
