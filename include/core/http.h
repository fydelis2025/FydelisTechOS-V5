/* Cliente HTTP do FydelisTechOS (fyd_): DNS + TCP + HTTP/1.1.
   HTTPS/TLS 1.3 real (fyd_tls.c): certificado validado, erro claro.
   Autor: Adiel Santos Fontes. */
#ifndef FYD_HTTP_H
#define FYD_HTTP_H

int http_get(const char *url);   /* 0 disparou, -1 erro imediato */
int http_estado(void);           /* 0 parado 1 conectando 2 baixando 3 ok -1 erro */
const char *http_corpo(void);
int http_corpo_len(void);
int http_codigo(void);           /* status HTTP (200, 404...) ou 0 */
const char *http_erro_msg(void);
void http_reset(void);
void http_tick(void);
int http_geracao(void); /* muda a cada http_get: dono da requisicao */

#endif
