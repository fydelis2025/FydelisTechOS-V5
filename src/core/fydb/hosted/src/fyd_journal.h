/* fyd_journal.h — journal de arquivo inteiro (Fase 1).
 * Antes de cada mutação, copia o banco para <banco>.journal (via .tmp +
 * rename + fsync). Se cair energia no meio, na próxima abertura
 * fyd_journal_recuperar() restaura a cópia: a operação não confirmada
 * é desfeita inteira, nunca pela metade. Custo O(tamanho do banco) por
 * escrita — aceitável na Fase 1; journal por slot é a Fase 2. */
#ifndef FYD_JOURNAL_H
#define FYD_JOURNAL_H
int fyd_journal_recuperar(const char *fyd_caminho); /* 1 restaurou, 0 nada, -1 erro */
int fyd_journal_iniciar(const char *fyd_caminho);
int fyd_journal_concluir(const char *fyd_caminho);
#endif
