/* FydelisTech Office leve (Writer/Calc/Slide) em C, sem Qt — fyd_.
 * Logica pura (sem GUI/FS) separada para teste hospedado; a tela e o
 * salvar/abrir reais (fs_* do FAT32) ficam em fyd_office.c.
 * Quando o zip do Office C++/Qt do Adiel chegar, o mapa de conversao
 * esta em OFFICE.md (raiz do projeto). */
#ifndef FYD_OFFICE_H
#define FYD_OFFICE_H

#include <stdint.h>

/* ---------- Writer: documento de texto puro ---------- */
#define FYD_WRITER_MAX 8192
typedef struct {
    char fyd_buf[FYD_WRITER_MAX];
    int  fyd_len;
    int  fyd_cursor; /* deslocamento 0..fyd_len */
} fyd_writer_t;

void fyd_writer_limpar(fyd_writer_t *fyd_w);
int  fyd_writer_inserir(fyd_writer_t *fyd_w, char fyd_c); /* 1 ok, 0 cheio */
int  fyd_writer_apagar(fyd_writer_t *fyd_w);              /* backspace */
void fyd_writer_mover(fyd_writer_t *fyd_w, int fyd_delta);
void fyd_writer_carregar(fyd_writer_t *fyd_w, const char *fyd_txt, int fyd_len);

/* ---------- Calc: grade com formula simples ---------- */
#define FYD_CALC_COLS 8
#define FYD_CALC_LINHAS 16
#define FYD_CALC_CELULA_MAX 32
typedef struct {
    char fyd_cel[FYD_CALC_LINHAS][FYD_CALC_COLS][FYD_CALC_CELULA_MAX];
    int  fyd_lin, fyd_col; /* celula selecionada */
} fyd_calc_t;

void fyd_calc_limpar(fyd_calc_t *fyd_c);
int  fyd_calc_definir(fyd_calc_t *fyd_c, int fyd_lin, int fyd_col, const char *fyd_txt);
/* Valor numerico em milesimos (12,5 -> 12500), sem ponto flutuante
 * (kernel compila -mno-sse). Retorna 1 ok; 0 = texto/erro/ciclo/div0. */
int  fyd_calc_valor(const fyd_calc_t *fyd_c, int fyd_lin, int fyd_col, int64_t *fyd_saida);
/* Texto de exibicao da celula (numero formatado, texto ou #ERRO). */
void fyd_calc_exibir(const fyd_calc_t *fyd_c, int fyd_lin, int fyd_col,
                     char *fyd_dst, int fyd_tam);
void fyd_calc_mover(fyd_calc_t *fyd_c, int fyd_dlin, int fyd_dcol);
/* Serializa em CSV com ';' (padrao planilha BR); retorna bytes ou -1. */
int  fyd_calc_serializar(const fyd_calc_t *fyd_c, char *fyd_dst, int fyd_tam);
int  fyd_calc_carregar(fyd_calc_t *fyd_c, const char *fyd_txt, int fyd_len);

/* ---------- Slide: apresentacao titulo+texto ---------- */
#define FYD_SLIDE_MAX 16
#define FYD_SLIDE_TITULO_MAX 64
#define FYD_SLIDE_TEXTO_MAX 256
typedef struct {
    char fyd_titulo[FYD_SLIDE_TITULO_MAX];
    char fyd_texto[FYD_SLIDE_TEXTO_MAX];
} fyd_slide_pagina_t;
typedef struct {
    fyd_slide_pagina_t fyd_paginas[FYD_SLIDE_MAX];
    int fyd_total;
    int fyd_atual;
} fyd_slide_t;

void fyd_slide_limpar(fyd_slide_t *fyd_s); /* 1 slide inicial */
int  fyd_slide_novo(fyd_slide_t *fyd_s);   /* 1 ok, 0 cheio; vira o atual */
int  fyd_slide_avancar(fyd_slide_t *fyd_s);
int  fyd_slide_voltar(fyd_slide_t *fyd_s);
/* Edita campo do slide atual: fyd_campo 0=titulo 1=texto.
 * fyd_c imprimivel acrescenta; '\b' apaga; '\n' so no texto. */
int  fyd_slide_editar(fyd_slide_t *fyd_s, int fyd_campo, char fyd_c);
/* Formato texto: "# titulo\ntexto\n---\n" por slide. */
int  fyd_slide_serializar(const fyd_slide_t *fyd_s, char *fyd_dst, int fyd_tam);
int  fyd_slide_carregar(fyd_slide_t *fyd_s, const char *fyd_txt, int fyd_len);

/* ---------- Salvar/abrir dos apps (FS real; status honesto) ---------- */
/* 1 = gravado e conferido pelo retorno do fs_; 0 = erro (nada fingido). */
int fyd_writer_salvar(void);  int fyd_writer_abrir(void);
int fyd_calc_salvar(void);    int fyd_calc_abrir(void);
int fyd_slide_salvar(void);   int fyd_slide_abrir(void);

#endif
