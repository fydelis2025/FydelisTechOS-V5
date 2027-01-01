/* JSON padrao + parser UVC (host). Autor: Adiel Santos Fontes (fyd_). */
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include "core/fyd_json.h"
#include "drivers/fyd_uvc.h"
#include "security/fyd_audit.h"
void audit_registrar(Audit_TipoEvento t, Audit_Nivel n,
                     const char *c, const char *m) {
    (void)t; (void)n; (void)c; (void)m;
}
static int falhas = 0;
static void ok(const char *nome, int cond) {
    printf("%s %s\n", cond ? "OK " : "FALHA ", nome);
    if (!cond) falhas++;
}
int main(void) {
    FydJsonErro e;
    const char *bom = "{\"fundo\":\"/fyd/fundo.png\",\"tema\":\"fydelis\","
                      "\"n\":42,\"lista\":[1,true,null,\"a\\u00e7\"]}";
    ok("json valido objeto", fyd_json_validar(bom, strlen(bom), &e) == 0);
    char txt[64];
    ok("json campo texto", fyd_json_obter_texto(
        bom, strlen(bom), "fundo", txt, sizeof(txt), &e) == 0 &&
        strcmp(txt, "/fyd/fundo.png") == 0);
    long num = 0;
    ok("json campo numero", fyd_json_obter_numero(
        bom, strlen(bom), "n", &num, &e) == 0 && num == 42);
    const char *ruim[] = {
        "{\"a\":[}]}", "{\"a\":+1}", "{\"a\":0123}", "{\"a\":1,}",
        "{\"a\":\"sem fechar}", "[1,2", "{\"a\" 1}", "true lixo",
        "{\"a\":\"\\ud800\"}", "{\"a\":1e}", "", "{\"a\":01}"
    };
    for (unsigned i = 0; i < sizeof(ruim) / sizeof(ruim[0]); i++) {
        char nome[48];
        snprintf(nome, sizeof(nome), "json invalido %u com posicao", i);
        ok(nome, fyd_json_validar(ruim[i], strlen(ruim[i]), &e) != 0 &&
                 e.linha >= 1 && e.coluna >= 1 && e.msg[0]);
    }
    const char *neuralese =
        "{\"linguagem\":\"Neuralese\",\"protocolo\":\"NRL1\","
        "\"alinhamento_vetorial\":0.9931,\"resultado\":\"ok\"}";
    ok("json neuralese valido",
       fyd_json_validar(neuralese, strlen(neuralese), &e) == 0);
    char esc[64];
    ok("json escapar", fyd_json_escapar("a\"b\n\x01", esc, sizeof(esc)) > 0 &&
       strcmp(esc, "a\\\"b\\n\\u0001") == 0);
    /* descritores UVC: formato MJPEG + quadro 640x480, YUY2 320x240 */
    uint8_t desc[] = {
        11, 0x24, 0x06, 1, 1, 0, 0, 0, 0, 0, 0,          /* VS_FORMAT_MJPEG */
        26, 0x24, 0x07, 1, 0, 0x80, 0x02, 0xE0, 0x01,    /* frame 640x480 */
        0,0,0,0, 0,0,0,0, 0,0,0,0, 0,0,0,0, 0,
        27, 0x24, 0x04, 2, 1, 'Y','U','Y','2',           /* FORMAT_UNCOMPRESSED */
        0,0,0,0,0,0,0,0,0,0,0,0, 16, 1, 0,0,0,0,
        26, 0x24, 0x05, 1, 0, 0x40, 0x01, 0xF0, 0x00,    /* frame 320x240 */
        0,0,0,0, 0,0,0,0, 0,0,0,0, 0,0,0,0, 0
    };
    char resumo[160];
    int formatos = fyd_uvc_parser_descritores(desc, sizeof(desc),
                                              resumo, sizeof(resumo));
    ok("uvc parser formatos", formatos == 2);
    ok("uvc parser resolucoes",
       strstr(resumo, "MJPEG 640x480") && strstr(resumo, "YUY2 320x240"));
    uint8_t quebrado[] = { 30, 0x24, 0x06, 1 };
    ok("uvc parser rejeita cortado",
       fyd_uvc_parser_descritores(quebrado, sizeof(quebrado),
                                  resumo, sizeof(resumo)) == -1);
    printf("RESULTADO json-uvc: %s\n", falhas ? "FALHA" : "OK");
    return falhas ? 1 : 0;
}
