/* Teste hospedado do Office leve (logica pura + salvar/abrir com FS falso).
 * Rodar da raiz do projeto:
 *   gcc -Wall -Wextra -o /tmp/test_office_host tests/test_office_host.c \
 *       src/user/apps/office/fyd_office.c && /tmp/test_office_host */
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include "../src/user/apps/office/fyd_office.h"

/* --- stubs de GUI (nao desenham nada) --- */
void gui_retangulo(int x, int y, int w, int h, uint32_t c) { (void)x;(void)y;(void)w;(void)h;(void)c; }
void gui_borda(int x, int y, int w, int h, uint32_t c) { (void)x;(void)y;(void)w;(void)h;(void)c; }
void gui_texto(int x, int y, const char *s, uint32_t c) { (void)x;(void)y;(void)s;(void)c; }
void gui_texto_titulo(int x, int y, const char *s, uint32_t c) { (void)x;(void)y;(void)s;(void)c; }
void gui_texto_fixo(int x, int y, const char *s, uint32_t c, int p) { (void)x;(void)y;(void)s;(void)c;(void)p; }
void gui_texto_limite(int x, int y, const char *s, uint32_t c, int l) { (void)x;(void)y;(void)s;(void)c;(void)l; }
int gui_texto_largura(const char *s) { return (int)strlen(s) * 8; }

/* --- FS falso em memoria, com falha forcavel --- */
static char fyd_fake_buf[16384];
static int fyd_fake_len = -1; /* -1 = arquivo nao existe */
static int fyd_fake_falhar = 0;
int fs_existe(const char *caminho) { (void)caminho; return fyd_fake_len >= 0; }
int64_t fs_gravar_arquivo(const char *caminho, const void *buf, uint64_t len) {
    (void)caminho;
    if (fyd_fake_falhar) return -1;
    memcpy(fyd_fake_buf, buf, len);
    fyd_fake_len = (int)len;
    return (int64_t)len;
}
int64_t fs_ler_arquivo(const char *caminho, void *buf, uint64_t max) {
    (void)caminho;
    if (fyd_fake_len < 0) return -1;
    uint64_t n = (uint64_t)fyd_fake_len < max ? (uint64_t)fyd_fake_len : max;
    memcpy(buf, fyd_fake_buf, n);
    return (int64_t)n;
}

static int fyd_falhas = 0, fyd_total = 0;
#define FYD_OK(cond, nome) do { fyd_total++; \
    if (!(cond)) { fyd_falhas++; printf("FALHOU: %s\n", nome); } \
    else printf("ok: %s\n", nome); } while (0)

int main(void) {
    /* Writer: digitar, quebra, apagar, cursor no meio */
    fyd_writer_t w; fyd_writer_limpar(&w);
    const char *txt = "Ola\nFydelis";
    for (int i = 0; txt[i]; i++) fyd_writer_inserir(&w, txt[i]);
    FYD_OK(strcmp(w.fyd_buf, "Ola\nFydelis") == 0, "writer digita com quebra");
    fyd_writer_apagar(&w);
    FYD_OK(strcmp(w.fyd_buf, "Ola\nFydeli") == 0, "writer backspace");
    fyd_writer_mover(&w, -100);
    fyd_writer_inserir(&w, '>');
    FYD_OK(strcmp(w.fyd_buf, ">Ola\nFydeli") == 0, "writer insere no cursor");
    fyd_writer_carregar(&w, "a\r\nb", 4);
    FYD_OK(strcmp(w.fyd_buf, "a\n\nb") == 0 && w.fyd_cursor == w.fyd_len,
           "writer carrega normalizando CR");

    /* Calc: numeros, formula =A1+A2, precedencia, erro honesto */
    fyd_calc_t c; fyd_calc_limpar(&c);
    fyd_calc_definir(&c, 0, 0, "10");
    fyd_calc_definir(&c, 1, 0, "32,5");
    fyd_calc_definir(&c, 2, 0, "=A1+A2");
    int64_t v = 0;
    FYD_OK(fyd_calc_valor(&c, 2, 0, &v) && v == 42500, "calc =A1+A2 = 42,5");
    char exib[40]; fyd_calc_exibir(&c, 2, 0, exib, 40);
    FYD_OK(strcmp(exib, "42,5") == 0, "calc exibe 42,5");
    fyd_calc_definir(&c, 0, 1, "=2+3*4");
    FYD_OK(fyd_calc_valor(&c, 0, 1, &v) && v == 14000, "calc precedencia 2+3*4=14");
    fyd_calc_definir(&c, 0, 2, "=(A1+A2)/2");
    FYD_OK(fyd_calc_valor(&c, 0, 2, &v) && v == 21250, "calc parenteses e divisao");
    fyd_calc_definir(&c, 0, 3, "=1/0");
    fyd_calc_exibir(&c, 0, 3, exib, 40);
    FYD_OK(strcmp(exib, "#ERRO") == 0, "calc divisao por zero = #ERRO");
    fyd_calc_definir(&c, 0, 4, "=E1"); /* ciclo consigo mesma */
    fyd_calc_exibir(&c, 0, 4, exib, 40);
    FYD_OK(strcmp(exib, "#ERRO") == 0, "calc ciclo de referencia = #ERRO");
    fyd_calc_definir(&c, 0, 5, "texto");
    fyd_calc_definir(&c, 0, 6, "=F1+1");
    fyd_calc_exibir(&c, 0, 6, exib, 40);
    FYD_OK(strcmp(exib, "#ERRO") == 0, "calc referencia a texto = #ERRO");
    fyd_calc_definir(&c, 0, 7, "=H16+5"); /* vazia vale 0 */
    FYD_OK(fyd_calc_valor(&c, 0, 7, &v) && v == 5000, "calc celula vazia vale 0");
    fyd_calc_mover(&c, 99, 99);
    FYD_OK(c.fyd_lin == FYD_CALC_LINHAS - 1 && c.fyd_col == FYD_CALC_COLS - 1,
           "calc navegacao trava na borda");

    /* Calc: CSV ida e volta */
    char csv[8192];
    int n = fyd_calc_serializar(&c, csv, sizeof(csv));
    fyd_calc_t c2; FYD_OK(n > 0 && fyd_calc_carregar(&c2, csv, n), "calc serializa/carrega CSV");
    FYD_OK(fyd_calc_valor(&c2, 2, 0, &v) && v == 42500, "calc formula sobrevive ao CSV");

    /* Slide: novo, navegar, editar titulo/texto, formato ida e volta */
    fyd_slide_t s; fyd_slide_limpar(&s);
    FYD_OK(s.fyd_total == 1 && fyd_slide_avancar(&s) == 0, "slide comeca com 1, nao avanca");
    FYD_OK(fyd_slide_novo(&s) && s.fyd_atual == 1, "slide novo vira atual");
    FYD_OK(fyd_slide_voltar(&s) && s.fyd_atual == 0, "slide volta");
    FYD_OK(fyd_slide_avancar(&s) && s.fyd_atual == 1, "slide avanca");
    while (fyd_slide_editar(&s, 0, '\b')) { }
    const char *tit = "FydelisTechOS";
    for (int i = 0; tit[i]; i++) fyd_slide_editar(&s, 0, tit[i]);
    FYD_OK(strcmp(s.fyd_paginas[1].fyd_titulo, "FydelisTechOS") == 0, "slide edita titulo");
    FYD_OK(fyd_slide_editar(&s, 0, '\n') == 0, "slide titulo nao aceita quebra");
    fyd_slide_editar(&s, 1, 'O'); fyd_slide_editar(&s, 1, 'i');
    char ser[8192];
    n = fyd_slide_serializar(&s, ser, sizeof(ser));
    fyd_slide_t s2;
    FYD_OK(n > 0 && fyd_slide_carregar(&s2, ser, n) && s2.fyd_total == 2 &&
           strcmp(s2.fyd_paginas[1].fyd_titulo, "FydelisTechOS") == 0 &&
           strcmp(s2.fyd_paginas[1].fyd_texto, "Oi") == 0,
           "slide formato texto ida e volta");

    /* Salvar/abrir dos apps com FS falso: sucesso conferido e erro honesto */
    fyd_fake_len = -1; fyd_fake_falhar = 0;
    FYD_OK(fyd_writer_abrir() == 0, "writer abrir inexistente falha honesto");
    FYD_OK(fyd_writer_salvar() == 1 && fyd_fake_len >= 0, "writer salva conferido");
    fyd_fake_falhar = 1;
    FYD_OK(fyd_calc_salvar() == 0, "calc salvar com erro de disco NAO finge sucesso");
    fyd_fake_falhar = 0;
    FYD_OK(fyd_slide_salvar() == 1, "slide salva conferido");
    FYD_OK(fyd_slide_abrir() == 1, "slide reabre o que salvou");

    printf("\n%d/%d testes passaram\n", fyd_total - fyd_falhas, fyd_total);
    return fyd_falhas ? 1 : 0;
}
