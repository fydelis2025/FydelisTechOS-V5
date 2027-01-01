#define _POSIX_C_SOURCE 200809L
#include "neuralese.h"
#include <libgen.h>
#include <limits.h>
#ifndef PATH_MAX
#define PATH_MAX 4096
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define FYD_TAM_MAX_ARQUIVO (1024 * 1024)

static char *fyd_carregar_arquivo(const char *fyd_caminho) {
    FILE *fyd_f = fopen(fyd_caminho, "rb");
    if (!fyd_f) return NULL;
    if (fseek(fyd_f, 0, SEEK_END) != 0) { fclose(fyd_f); return NULL; }
    long fyd_tam = ftell(fyd_f);
    if (fyd_tam < 0 || fyd_tam > FYD_TAM_MAX_ARQUIVO) { fclose(fyd_f); return NULL; }
    if (fseek(fyd_f, 0, SEEK_SET) != 0) { fclose(fyd_f); return NULL; }
    char *fyd_buf = (char *)malloc((size_t)fyd_tam + 1);
    if (!fyd_buf) { fclose(fyd_f); return NULL; }
    size_t fyd_lidos = fread(fyd_buf, 1, (size_t)fyd_tam, fyd_f);
    fclose(fyd_f);
    if (fyd_lidos != (size_t)fyd_tam || memchr(fyd_buf, '\0', fyd_lidos)) {
        free(fyd_buf);
        return NULL;
    }
    fyd_buf[fyd_lidos] = '\0';
    return fyd_buf;
}

static void fyd_mostrar_ajuda(const char *fyd_prog) {
    printf("Neuralese %s - linguagem nativa brasileira em vetores para IAs (.nrl)\n", FYD_NEURALESE_VERSAO);
    printf("Autoria: Adiel Santos Fontes\n");
    printf("Uso: %s run <arquivo.nrl> [--trace] [--mock] [--trace-html[=trace.html]]\n", fyd_prog);
    printf("     %s --version\n", fyd_prog);
    printf("Exemplo: %s run hello.nrl --trace --mock\n", fyd_prog);
}

int main(int argc, char **argv) {
    if (argc == 2 && (strcmp(argv[1], "--version") == 0 || strcmp(argv[1], "-V") == 0)) {
        printf("Neuralese %s\n", FYD_NEURALESE_VERSAO);
        return 0;
    }
    if (argc < 3 || strcmp(argv[1], "run") != 0) {
        fyd_mostrar_ajuda(argv[0]);
        return argc == 2 && strcmp(argv[1], "--help") == 0 ? 0 : 1;
    }

    bool fyd_trace = false, fyd_mock = false;
    char fyd_trace_html[1024] = "";
    for (int fyd_i = 3; fyd_i < argc; fyd_i++) {
        if (strcmp(argv[fyd_i], "--trace") == 0) fyd_trace = true;
        else if (strcmp(argv[fyd_i], "--mock") == 0) fyd_mock = true;
        else if (strcmp(argv[fyd_i], "--trace-html") == 0) {
            fyd_trace = true;
            snprintf(fyd_trace_html, sizeof(fyd_trace_html), "trace.html");
        } else if (strncmp(argv[fyd_i], "--trace-html=", 13) == 0 && argv[fyd_i][13]) {
            fyd_trace = true;
            snprintf(fyd_trace_html, sizeof(fyd_trace_html), "%s", argv[fyd_i] + 13);
        } else {
            fprintf(stderr, "Erro: opcao desconhecida '%s'. Sugestao: use --trace, --mock, --trace-html ou --help.\n", argv[fyd_i]);
            return 1;
        }
    }

    char *fyd_src = fyd_carregar_arquivo(argv[2]);
    if (!fyd_src) {
        fprintf(stderr, "Erro ao abrir '%s'. Sugestao: confira o caminho; o arquivo deve ser texto .nrl de ate 1 MiB.\n", argv[2]);
        return 1;
    }

    NrlRuntime fyd_rt;
    nrl_runtime_init(&fyd_rt);
    snprintf(fyd_rt.fyd_arquivo, sizeof(fyd_rt.fyd_arquivo), "%s", argv[2]);
    char fyd_canonico[PATH_MAX];
    if (realpath(argv[2], fyd_canonico)) {
        snprintf(fyd_rt.fyd_pasta_projeto, sizeof(fyd_rt.fyd_pasta_projeto), "%.1023s", fyd_canonico);
        char *fyd_barra = strrchr(fyd_rt.fyd_pasta_projeto, '/');
        if (fyd_barra) *fyd_barra = '\0';
        if (!fyd_rt.fyd_pasta_projeto[0]) snprintf(fyd_rt.fyd_pasta_projeto, sizeof(fyd_rt.fyd_pasta_projeto), "/");
    } else {
        snprintf(fyd_rt.fyd_pasta_projeto, sizeof(fyd_rt.fyd_pasta_projeto), ".");
    }
    snprintf(fyd_rt.fyd_trace_html, sizeof(fyd_rt.fyd_trace_html), "%s", fyd_trace_html);

    char fyd_err[768];
    if (!nrl_parse_file_source(&fyd_rt, fyd_src, fyd_err, sizeof(fyd_err))) {
        fprintf(stderr, "Erro de sintaxe: %s\n", fyd_err);
        free(fyd_src);
        return 1;
    }
    fyd_rt.trace_mode = fyd_trace;
    fyd_rt.mock_mode = fyd_mock;
    int fyd_rc = nrl_run(&fyd_rt);
    free(fyd_src);
    return fyd_rc;
}
