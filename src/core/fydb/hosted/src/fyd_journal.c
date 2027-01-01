#include "fyd_journal.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <io.h>
#define FYD_FSYNC_ARQUIVO(f) fflush(f)
#else
#include <unistd.h>
#include <fcntl.h>
#include <libgen.h>
#define FYD_FSYNC_ARQUIVO(f) do { fflush(f); fsync(fileno(f)); } while (0)
#endif

static int fyd_copiar(const char *fyd_origem, const char *fyd_destino) {
    FILE *fyd_in = fopen(fyd_origem, "rb");
    if (!fyd_in) return -1;
    FILE *fyd_out = fopen(fyd_destino, "wb");
    if (!fyd_out) { fclose(fyd_in); return -1; }
    char fyd_buf[8192];
    size_t fyd_n;
    int fyd_ok = 1;
    while ((fyd_n = fread(fyd_buf, 1, sizeof fyd_buf, fyd_in)) > 0) {
        if (fwrite(fyd_buf, 1, fyd_n, fyd_out) != fyd_n) { fyd_ok = 0; break; }
    }
    if (ferror(fyd_in)) fyd_ok = 0;
    FYD_FSYNC_ARQUIVO(fyd_out);
    fclose(fyd_in);
    if (fclose(fyd_out) != 0) fyd_ok = 0;
    return fyd_ok ? 0 : -1;
}

static void fyd_fsync_diretorio(const char *fyd_caminho) {
#ifndef _WIN32
    char fyd_tmp[1024];
    snprintf(fyd_tmp, sizeof fyd_tmp, "%s", fyd_caminho);
    char *fyd_dir = dirname(fyd_tmp);
    int fyd_fd = open(fyd_dir, O_RDONLY);
    if (fyd_fd >= 0) { fsync(fyd_fd); close(fyd_fd); }
#else
    (void)fyd_caminho;
#endif
}

int fyd_journal_iniciar(const char *fyd_caminho) {
    char fyd_tmp[1024], fyd_journal[1024];
    snprintf(fyd_tmp, sizeof fyd_tmp, "%s.journal.tmp", fyd_caminho);
    snprintf(fyd_journal, sizeof fyd_journal, "%s.journal", fyd_caminho);
    if (fyd_copiar(fyd_caminho, fyd_tmp) != 0) return -1;
    remove(fyd_journal);
    if (rename(fyd_tmp, fyd_journal) != 0) return -1;
    fyd_fsync_diretorio(fyd_caminho);
    return 0;
}

int fyd_journal_concluir(const char *fyd_caminho) {
    char fyd_journal[1024];
    snprintf(fyd_journal, sizeof fyd_journal, "%s.journal", fyd_caminho);
    remove(fyd_journal);
    fyd_fsync_diretorio(fyd_caminho);
    return 0;
}

int fyd_journal_recuperar(const char *fyd_caminho) {
    char fyd_journal[1024];
    snprintf(fyd_journal, sizeof fyd_journal, "%s.journal", fyd_caminho);
    FILE *fyd_f = fopen(fyd_journal, "rb");
    if (!fyd_f) return 0; /* sem journal: nada a recuperar */
    fclose(fyd_f);
    if (fyd_copiar(fyd_journal, fyd_caminho) != 0) return -1;
    remove(fyd_journal);
    fyd_fsync_diretorio(fyd_caminho);
    return 1;
}
