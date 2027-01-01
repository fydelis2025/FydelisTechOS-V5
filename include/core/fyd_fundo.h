/* Imagem de fundo do desktop (fyd_): previa BMP/PNG/JPG, aplicar,
   voltar ao padrao e persistir em JSON (/fyd/config/desktop.json).
   Arquivo que sumiu nao trava: volta ao padrao com aviso.
   Autor: Adiel Santos Fontes. */
#ifndef FYD_FUNDO_H
#define FYD_FUNDO_H

/* fonte: 0=arquivo /fyd/fundo.bmp|png|jpg (ou /fyd/imagem.*),
   1=amostra BMP, 2=amostra PNG, 3=amostra JPG. 0 ok. */
int fyd_fundo_previa(int fonte);
int fyd_fundo_aplicar(void);   /* aplica a previa e persiste */
int fyd_fundo_padrao(void);    /* volta ao fundo padrao e persiste */
int fyd_fundo_desenhar(int largura, int altura); /* 1 se fundo proprio */
void fyd_fundo_desenhar_previa(int x, int y, int w, int h);
const char *fyd_fundo_estado(void);

#endif
